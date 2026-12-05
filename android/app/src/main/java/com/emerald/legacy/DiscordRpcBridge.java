package com.emerald.legacy;

import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Binder;
import android.os.Handler;
import android.os.IBinder;
import android.os.IInterface;
import android.os.Looper;
import android.os.Parcel;
import android.os.RemoteException;
import android.util.Log;
import java.util.ArrayList;
import java.util.List;

public final class DiscordRpcBridge {

    private static final String TAG = "EmeraldDiscordRpc";
    private static final String RPC_SERVICE_ACTION =
        "com.discord.socialsdk.rpc.IDiscordRpcService";
    private static final String DISCORD_PACKAGE = "com.discord";
    private static final String RPC_VERSION = "1";
    private static final int CLOSE_ABNORMAL = 1006;
    private static final int INVALID_CLIENT_ID = 4000;
    private static final int MAX_PENDING_FRAMES = 128;
    private static Context context;
    private static final Handler mainHandler = new Handler(
        Looper.getMainLooper()
    );

    private static IDiscordRpcService service;
    private static IDiscordRpcConnection connection;
    private static boolean bound;
    private static long pendingApplicationId;
    private static final List<String> pendingFrames = new ArrayList<>();
    private static final IDiscordRpcCallback.Stub CALLBACK =
        new IDiscordRpcCallback.Stub() {
            @Override
            public void onFrame(String frame) {
                notifyFrame(frame);
            }

            @Override
            public void onClose(int code, String reason) {
                notifyClose(code, reason);
            }
        };

    private static final IBinder.DeathRecipient DEATH_RECIPIENT = () ->
        mainHandler.post(() -> {
            service = null;
            connection = null;
            bound = false;
            notifyClose(CLOSE_ABNORMAL, "service disconnected");
        });

    private static final ServiceConnection SERVICE_CONNECTION =
        new ServiceConnection() {
            @Override
            public void onServiceConnected(ComponentName name, IBinder binder) {
                Log.d(
                    TAG,
                    "onServiceConnected: name=" + name + ", binder=" + binder
                );
                if (binder == null) {
                    Log.e(TAG, "onServiceConnected: null binder");
                    notifyClose(CLOSE_ABNORMAL, "handshake rejected");
                    return;
                }

                service = IDiscordRpcService.Stub.asInterface(binder);
                Log.d(TAG, "onServiceConnected: service=" + service);
                try {
                    connection = service.connect(
                        pendingApplicationId,
                        RPC_VERSION,
                        CALLBACK
                    );
                } catch (RemoteException | NullPointerException e) {
                    Log.e(
                        TAG,
                        "Failed to handshake with Discord RPC service",
                        e
                    );
                    notifyClose(CLOSE_ABNORMAL, "handshake failed");
                    return;
                }

                Log.d(TAG, "onServiceConnected: connection=" + connection);
                if (connection == null) {
                    Log.e(TAG, "onServiceConnected: null connection");
                    notifyClose(CLOSE_ABNORMAL, "handshake rejected");
                    return;
                }

                try {
                    connection.asBinder().linkToDeath(DEATH_RECIPIENT, 0);
                } catch (RemoteException ignored) {}
                nativeOnReady();
                flushPendingFrames();
            }

            @Override
            public void onServiceDisconnected(ComponentName name) {
                service = null;
                connection = null;
                bound = false;
                notifyClose(CLOSE_ABNORMAL, "service disconnected");
            }
        };

    private DiscordRpcBridge() {}

    public static void init(Context appContext) {
        Log.d(TAG, "init: appContext=" + appContext);
        if (appContext != null) {
            context = appContext.getApplicationContext();
            Log.d(TAG, "init: context set to " + context);
        }
    }

    public static void connect(long applicationId) {
        Log.d(
            TAG,
            "connect: applicationId=" + applicationId + ", context=" + context
        );
        mainHandler.post(() -> {
            if (context == null) {
                Log.e(TAG, "connect: bridge not initialized");
                notifyClose(
                    INVALID_CLIENT_ID,
                    "Discord RPC bridge not initialized"
                );
                return;
            }

            if (bound) {
                try {
                    context.unbindService(SERVICE_CONNECTION);
                } catch (IllegalArgumentException ignored) {}
            }

            service = null;
            connection = null;
            bound = false;
            pendingFrames.clear();
            pendingApplicationId = applicationId;
            Intent intent = resolveServiceIntent(context);
            if (intent == null) {
                Log.e(TAG, "connect: Discord client not installed");
                notifyClose(INVALID_CLIENT_ID, "Discord client not installed");
                return;
            }

            Log.d(TAG, "connect: binding to " + intent);
            try {
                bound = context.bindService(
                    intent,
                    SERVICE_CONNECTION,
                    Context.BIND_AUTO_CREATE
                );
            } catch (SecurityException e) {
                Log.e(TAG, "bindService denied", e);
                notifyClose(CLOSE_ABNORMAL, "bindService denied");
                return;
            }

            Log.d(TAG, "connect: bindService returned " + bound);
            if (!bound) {
                notifyClose(CLOSE_ABNORMAL, "bindService returned false");
            }
        });
    }

    public static boolean sendFrame(String frame) {
        Log.d(
            TAG,
            "sendFrame: len=" +
                (frame == null ? -1 : frame.length()) +
                ", connection=" +
                connection +
                ", context=" +
                context
        );
        if (frame == null || context == null) {
            return false;
        }

        mainHandler.post(() -> {
            if (connection != null) {
                Log.d(TAG, "sendFrame: sending to connection");
                sendFrameOnConnection(frame);
            } else if (pendingFrames.size() < MAX_PENDING_FRAMES) {
                Log.d(
                    TAG,
                    "sendFrame: queued (size=" +
                        (pendingFrames.size() + 1) +
                        ")"
                );
                pendingFrames.add(frame);
            } else {
                Log.w(TAG, "Discord RPC frame queue full, dropping");
            }
        });

        return true;
    }

    public static void disconnect() {
        mainHandler.post(() -> {
            if (connection != null) {
                try {
                    connection.disconnect();
                } catch (RemoteException e) {
                    Log.e(TAG, "disconnect failed", e);
                }
            }

            if (bound && context != null) {
                try {
                    context.unbindService(SERVICE_CONNECTION);
                } catch (IllegalArgumentException ignored) {}
            }

            service = null;
            connection = null;
            bound = false;
            pendingApplicationId = 0;
            pendingFrames.clear();
        });
    }

    private static native void nativeOnFrame(String frame);

    private static native void nativeOnReady();

    private static native void nativeOnClose(int code, String reason);

    private static void notifyFrame(String frame) {
        Log.d(TAG, "notifyFrame: len=" + (frame == null ? -1 : frame.length()));
        try {
            nativeOnFrame(frame == null ? "" : frame);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "Native Discord RPC frame callback unavailable", e);
        }
    }

    private static void notifyClose(int code, String reason) {
        Log.d(TAG, "notifyClose: code=" + code + ", reason=" + reason);
        try {
            nativeOnClose(code, reason == null ? "" : reason);
        } catch (UnsatisfiedLinkError e) {
            Log.w(TAG, "Native Discord RPC close callback unavailable", e);
        }
    }

    private static Intent resolveServiceIntent(Context appContext) {
        Intent intent = new Intent(RPC_SERVICE_ACTION);
        intent.setPackage(DISCORD_PACKAGE);
        android.content.pm.ResolveInfo info = appContext
            .getPackageManager()
            .resolveService(intent, 0);
        Log.d(
            TAG,
            "resolveServiceIntent: resolveInfo=" + info + ", intent=" + intent
        );
        if (info == null) {
            return null;
        }

        return intent;
    }

    private static void flushPendingFrames() {
        Log.d(TAG, "flushPendingFrames: count=" + pendingFrames.size());
        if (connection == null || pendingFrames.isEmpty()) {
            return;
        }

        List<String> frames = new ArrayList<>(pendingFrames);
        pendingFrames.clear();
        for (String frame : frames) {
            sendFrameOnConnection(frame);
        }
    }

    private static void sendFrameOnConnection(String frame) {
        Log.d(TAG, "sendFrameOnConnection: " + frame);
        try {
            connection.sendFrame(frame);
        } catch (RemoteException e) {
            Log.e(TAG, "sendFrame failed", e);
        }
    }

    private interface IDiscordRpcService extends IInterface {
        String DESCRIPTOR = "com.discord.socialsdk.rpc.IDiscordRpcService";
        int TRANSACTION_connect = 1;
        IDiscordRpcConnection connect(
            long applicationId,
            String version,
            IDiscordRpcCallback callback
        ) throws RemoteException;
        IBinder asBinder();

        abstract class Stub extends Binder implements IDiscordRpcService {

            Stub() {
                attachInterface(this, DESCRIPTOR);
            }

            static IDiscordRpcService asInterface(IBinder obj) {
                if (obj == null) {
                    return null;
                }

                IInterface local = obj.queryLocalInterface(DESCRIPTOR);
                if (local instanceof IDiscordRpcService) {
                    return (IDiscordRpcService) local;
                }

                return new Proxy(obj);
            }

            @Override
            public IBinder asBinder() {
                return this;
            }

            @Override
            public boolean onTransact(
                int code,
                Parcel data,
                Parcel reply,
                int flags
            ) throws RemoteException {
                if (code == IBinder.INTERFACE_TRANSACTION) {
                    reply.writeString(DESCRIPTOR);
                    return true;
                }

                if (code == TRANSACTION_connect) {
                    data.enforceInterface(DESCRIPTOR);
                    long applicationId = data.readLong();
                    String version = data.readString();
                    IDiscordRpcCallback callback =
                        IDiscordRpcCallback.Stub.asInterface(
                            data.readStrongBinder()
                        );
                    IDiscordRpcConnection result = connect(
                        applicationId,
                        version,
                        callback
                    );

                    reply.writeNoException();
                    reply.writeStrongBinder(
                        result == null ? null : result.asBinder()
                    );
                    return true;
                }

                return super.onTransact(code, data, reply, flags);
            }

            private static final class Proxy implements IDiscordRpcService {

                private final IBinder remote;

                Proxy(IBinder remote) {
                    this.remote = remote;
                }

                @Override
                public IBinder asBinder() {
                    return remote;
                }

                @Override
                public IDiscordRpcConnection connect(
                    long applicationId,
                    String version,
                    IDiscordRpcCallback callback
                ) throws RemoteException {
                    Parcel data = Parcel.obtain();
                    Parcel reply = Parcel.obtain();
                    try {
                        data.writeInterfaceToken(DESCRIPTOR);
                        data.writeLong(applicationId);
                        data.writeString(version);
                        data.writeStrongBinder(
                            callback == null ? null : callback.asBinder()
                        );
                        remote.transact(TRANSACTION_connect, data, reply, 0);
                        reply.readException();
                        IBinder binder = reply.readStrongBinder();
                        return binder == null
                            ? null
                            : IDiscordRpcConnection.Stub.asInterface(binder);
                    } finally {
                        data.recycle();
                        reply.recycle();
                    }
                }
            }
        }
    }

    private interface IDiscordRpcConnection extends IInterface {
        String DESCRIPTOR = "com.discord.socialsdk.rpc.IDiscordRpcConnection";
        int TRANSACTION_sendFrame = 1;
        int TRANSACTION_disconnect = 2;
        void sendFrame(String frame) throws RemoteException;
        void disconnect() throws RemoteException;
        IBinder asBinder();

        abstract class Stub extends Binder implements IDiscordRpcConnection {

            Stub() {
                attachInterface(this, DESCRIPTOR);
            }

            static IDiscordRpcConnection asInterface(IBinder obj) {
                if (obj == null) {
                    return null;
                }

                IInterface local = obj.queryLocalInterface(DESCRIPTOR);
                if (local instanceof IDiscordRpcConnection) {
                    return (IDiscordRpcConnection) local;
                }

                return new Proxy(obj);
            }

            @Override
            public IBinder asBinder() {
                return this;
            }

            @Override
            public boolean onTransact(
                int code,
                Parcel data,
                Parcel reply,
                int flags
            ) throws RemoteException {
                if (code == IBinder.INTERFACE_TRANSACTION) {
                    reply.writeString(DESCRIPTOR);
                    return true;
                }

                if (code == TRANSACTION_sendFrame) {
                    data.enforceInterface(DESCRIPTOR);
                    sendFrame(data.readString());
                    reply.writeNoException();
                    return true;
                }

                if (code == TRANSACTION_disconnect) {
                    data.enforceInterface(DESCRIPTOR);
                    disconnect();
                    reply.writeNoException();
                    return true;
                }

                return super.onTransact(code, data, reply, flags);
            }

            private static final class Proxy implements IDiscordRpcConnection {

                private final IBinder remote;

                Proxy(IBinder remote) {
                    this.remote = remote;
                }

                @Override
                public IBinder asBinder() {
                    return remote;
                }

                @Override
                public void sendFrame(String frame) throws RemoteException {
                    Parcel data = Parcel.obtain();
                    Parcel reply = Parcel.obtain();
                    try {
                        data.writeInterfaceToken(DESCRIPTOR);
                        data.writeString(frame);
                        remote.transact(TRANSACTION_sendFrame, data, reply, 0);
                        reply.readException();
                    } finally {
                        data.recycle();
                        reply.recycle();
                    }
                }

                @Override
                public void disconnect() throws RemoteException {
                    Parcel data = Parcel.obtain();
                    Parcel reply = Parcel.obtain();
                    try {
                        data.writeInterfaceToken(DESCRIPTOR);
                        remote.transact(TRANSACTION_disconnect, data, reply, 0);
                        reply.readException();
                    } finally {
                        data.recycle();
                        reply.recycle();
                    }
                }
            }
        }
    }

    private interface IDiscordRpcCallback extends IInterface {
        String DESCRIPTOR = "com.discord.socialsdk.rpc.IDiscordRpcCallback";
        int TRANSACTION_onFrame = 1;
        int TRANSACTION_onClose = 2;
        void onFrame(String frame) throws RemoteException;
        void onClose(int code, String reason) throws RemoteException;
        IBinder asBinder();

        abstract class Stub extends Binder implements IDiscordRpcCallback {

            Stub() {
                attachInterface(this, DESCRIPTOR);
            }

            static IDiscordRpcCallback asInterface(IBinder obj) {
                if (obj == null) {
                    return null;
                }

                IInterface local = obj.queryLocalInterface(DESCRIPTOR);
                if (local instanceof IDiscordRpcCallback) {
                    return (IDiscordRpcCallback) local;
                }

                return new Proxy(obj);
            }

            @Override
            public IBinder asBinder() {
                return this;
            }

            @Override
            public boolean onTransact(
                int code,
                Parcel data,
                Parcel reply,
                int flags
            ) throws RemoteException {
                if (code == IBinder.INTERFACE_TRANSACTION) {
                    reply.writeString(DESCRIPTOR);
                    return true;
                }

                if (code == TRANSACTION_onFrame) {
                    data.enforceInterface(DESCRIPTOR);
                    onFrame(data.readString());
                    reply.writeNoException();
                    return true;
                }

                if (code == TRANSACTION_onClose) {
                    data.enforceInterface(DESCRIPTOR);
                    int closeCode = data.readInt();
                    String reason = data.readString();
                    onClose(closeCode, reason);
                    reply.writeNoException();
                    return true;
                }

                return super.onTransact(code, data, reply, flags);
            }

            private static final class Proxy implements IDiscordRpcCallback {

                private final IBinder remote;

                Proxy(IBinder remote) {
                    this.remote = remote;
                }

                @Override
                public IBinder asBinder() {
                    return remote;
                }

                @Override
                public void onFrame(String frame) throws RemoteException {
                    Parcel data = Parcel.obtain();
                    Parcel reply = Parcel.obtain();
                    try {
                        data.writeInterfaceToken(DESCRIPTOR);
                        data.writeString(frame);
                        remote.transact(TRANSACTION_onFrame, data, reply, 0);
                        reply.readException();
                    } finally {
                        data.recycle();
                        reply.recycle();
                    }
                }

                @Override
                public void onClose(
                    int code,
                    String reason
                ) throws RemoteException {
                    Parcel data = Parcel.obtain();
                    Parcel reply = Parcel.obtain();
                    try {
                        data.writeInterfaceToken(DESCRIPTOR);
                        data.writeInt(code);
                        data.writeString(reason);
                        remote.transact(TRANSACTION_onClose, data, reply, 0);
                        reply.readException();
                    } finally {
                        data.recycle();
                        reply.recycle();
                    }
                }
            }
        }
    }
}

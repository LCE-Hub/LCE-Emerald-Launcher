-keep class dev.lcehub.emerald.** { *; }
-keepclassmembers class dev.lcehub.emerald.** { *; }
-dontwarn dev.lcehub.emerald.**
-keep class com.github.luben.zstd.** { *; }
-keepclassmembers class com.github.luben.zstd.** { *; }
-dontwarn com.github.luben.zstd.**
-keep class org.libsdl.app.** { *; }
-keepclassmembers class org.libsdl.app.** { *; }
-dontwarn org.libsdl.app.**
-keep class com.emerald.legacy.MainActivity {
  public <methods>;
  public <fields>;
}
-keepclasseswithmembers class com.emerald.legacy.MainActivity {
    native <methods>;
}
-keep class com.emerald.legacy.LauncherFiles {
  public <methods>;
  public <fields>;
}
-keep class com.emerald.legacy.DiscordRpcBridge** { *; }
-keepclasseswithmembers class com.emerald.legacy.DiscordRpcBridge {
    native <methods>;
}
-dontwarn com.android.org.conscrypt.SSLParametersImpl
-dontwarn org.apache.harmony.xnet.provider.jsse.SSLParametersImpl
-dontwarn org.bouncycastle.jsse.BCSSLParameters
-dontwarn org.bouncycastle.jsse.BCSSLSocket
-dontwarn org.bouncycastle.jsse.provider.BouncyCastleJsseProvider

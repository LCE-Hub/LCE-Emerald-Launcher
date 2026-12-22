package com.emerald.legacy
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.os.Environment
import android.provider.DocumentsContract
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import org.libsdl.app.SDLActivity
class MainActivity : SDLActivity() {
    companion object {
        private const val REQUEST_PICK_FOLDER = 9001
        private const val WINLATOR_PROVIDER = "dev.lcehub.emerald.core.WinlatorFilesProvider"
        private val DEEPLINK_SCHEMES = setOf(
            "emerald",
            "emeraldlauncher",
            "discord-1482504445152460871",
        )
        private val FILE_SCHEMES = setOf("file", "content")

        @Volatile
        private var pendingDeeplink: String? = null
        @Volatile
        private var nativeArgumentsRequested = false

        private fun isHandledUri(intent: Intent?): Boolean {
            val scheme = intent?.data?.scheme ?: return false
            return scheme in DEEPLINK_SCHEMES || scheme in FILE_SCHEMES
        }

        private fun deeplinkFrom(intent: Intent?): String? {
            val uri = intent?.data ?: return null
            return if (isHandledUri(intent)) uri.toString() else null
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        captureDeeplink(intent)
        super.onCreate(savedInstanceState)
        DiscordRpcBridge.init(applicationContext)
        WindowCompat.getInsetsController(window, window.decorView).apply {
            systemBarsBehavior =
                WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
            hide(WindowInsetsCompat.Type.statusBars() or WindowInsetsCompat.Type.navigationBars())
        }
    }

    override fun onNewIntent(intent: Intent) {
        super.onNewIntent(intent)
        val url = deeplinkFrom(intent) ?: return
        val scheme = intent.data?.scheme
        if (scheme in DEEPLINK_SCHEMES) {
            setIntent(Intent(intent).apply { data = null }) //neo: for some reason SDLActivity treats Intent URIs as files.. but LINKS AREN'T FILES
        }
        if (nativeArgumentsRequested) {
            nativeHandleDeeplink(url)
        } else {
            pendingDeeplink = url
        }
    }

    override fun getArguments(): Array<String> {
        nativeArgumentsRequested = true
        val url = pendingDeeplink
        pendingDeeplink = null
        return if (url.isNullOrEmpty()) emptyArray() else arrayOf(url)
    }

    private fun captureDeeplink(source: Intent?) {
        val url = deeplinkFrom(source) ?: return
        pendingDeeplink = url
        val scheme = source?.data?.scheme
        if (scheme in DEEPLINK_SCHEMES) {
            source?.let { setIntent(Intent(it).apply { data = null }) }
        }
    }

    external fun nativeHandleDeeplink(url: String)
    external fun nativeHandleFolderPick(path: String)
    fun launchFolderPicker() {
        runOnUiThread {
            try {
                val intent = Intent(Intent.ACTION_OPEN_DOCUMENT_TREE).apply {
                    addFlags(
                        Intent.FLAG_GRANT_READ_URI_PERMISSION or
                            Intent.FLAG_GRANT_WRITE_URI_PERMISSION or
                            Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION or
                            Intent.FLAG_GRANT_PREFIX_URI_PERMISSION
                    )
                }
                startActivityForResult(intent, REQUEST_PICK_FOLDER)
            } catch (_: Exception) {
            }
        }
    }

    override fun onActivityResult(requestCode: Int, resultCode: Int, data: Intent?) {
        if (requestCode == REQUEST_PICK_FOLDER) {
            val uri = data?.data
            if (resultCode == RESULT_OK && uri != null) {
                try {
                    contentResolver.takePersistableUriPermission(
                        uri,
                        Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                    )
                } catch (_: Exception) {
                }
                val path = resolveTreeUriToPath(uri)
                if (!path.isNullOrEmpty()) {
                    nativeHandleFolderPick(path)
                }
            }
            return
        }
        super.onActivityResult(requestCode, resultCode, data)
    }

    private fun resolveTreeUriToPath(uri: Uri): String? {
        val authority = uri.authority ?: return null
        if (authority == WINLATOR_PROVIDER) {
            val docId = try {
                DocumentsContract.getTreeDocumentId(uri)
            } catch (_: Exception) {
                try {
                    DocumentsContract.getDocumentId(uri)
                } catch (_: Exception) {
                    null
                }
            }
            if (!docId.isNullOrEmpty()) {
                return java.io.File(docId).absolutePath
            }
        }
        if (authority == "com.android.externalstorage.documents") {
            val treeId = try {
                DocumentsContract.getTreeDocumentId(uri)
            } catch (_: Exception) {
                return null
            }
            val parts = treeId.split(":", limit = 2)
            val volume = parts.getOrNull(0) ?: return null
            val relative = parts.getOrNull(1).orEmpty()
            if (volume.equals("primary", ignoreCase = true)) {
                val base = Environment.getExternalStorageDirectory().absolutePath
                return if (relative.isEmpty()) base else "$base/$relative"
            }
            val base = "/storage/$volume"
            return if (relative.isEmpty()) base else "$base/$relative"
        }
        return null
    }

    override fun getLibraries(): Array<String> {
        return arrayOf("SDL3", "SDL3_ttf", "main")
    }
}

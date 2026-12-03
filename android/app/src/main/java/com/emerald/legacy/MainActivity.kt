package com.emerald.legacy
import android.content.Intent
import android.os.Bundle
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import org.libsdl.app.SDLActivity
class MainActivity : SDLActivity() {
    companion object {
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
    override fun getLibraries(): Array<String> {
        return arrayOf("SDL3", "SDL3_ttf", "main")
    }
}

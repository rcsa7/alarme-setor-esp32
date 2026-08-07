package br.com.rober.alarmesetor

import android.annotation.SuppressLint
import android.graphics.Bitmap
import android.net.Uri
import android.os.Bundle
import android.view.LayoutInflater
import android.view.View
import android.webkit.HttpAuthHandler
import android.webkit.WebChromeClient
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.Button
import android.widget.EditText
import android.widget.ProgressBar
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AlertDialog
import androidx.appcompat.app.AppCompatActivity
import com.google.android.material.appbar.MaterialToolbar

class MainActivity : AppCompatActivity() {

    private lateinit var toolbar: MaterialToolbar
    private lateinit var webView: WebView
    private lateinit var progressBar: ProgressBar
    private lateinit var emptyState: TextView

    private val prefs by lazy {
        getSharedPreferences(PREFS_NAME, MODE_PRIVATE)
    }

    @SuppressLint("SetJavaScriptEnabled")
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)

        toolbar = findViewById(R.id.toolbar)
        webView = findViewById(R.id.webview)
        progressBar = findViewById(R.id.progress)
        emptyState = findViewById(R.id.empty_state)

        toolbar.setOnMenuItemClickListener { item ->
            when (item.itemId) {
                R.id.action_connection -> {
                    showConnectionDialog(force = false)
                    true
                }

                R.id.action_reload -> {
                    loadConfiguredPanel()
                    true
                }

                else -> false
            }
        }

        webView.settings.javaScriptEnabled = true
        webView.settings.domStorageEnabled = true
        webView.settings.allowFileAccess = false
        webView.settings.loadsImagesAutomatically = true
        webView.settings.setSupportZoom(false)

        webView.webChromeClient = object : WebChromeClient() {
            override fun onProgressChanged(view: WebView?, newProgress: Int) {
                progressBar.progress = newProgress
                progressBar.visibility = if (newProgress in 1..99) View.VISIBLE else View.GONE
            }
        }

        webView.webViewClient = object : WebViewClient() {
            override fun onPageStarted(view: WebView?, url: String?, favicon: Bitmap?) {
                emptyState.visibility = View.GONE
            }

            override fun onReceivedHttpAuthRequest(
                view: WebView?,
                handler: HttpAuthHandler,
                host: String?,
                realm: String?
            ) {
                val config = readConfig()
                handler.proceed(config.username, config.password)
            }

            override fun onReceivedError(
                view: WebView?,
                request: WebResourceRequest?,
                error: WebResourceError?
            ) {
                if (request?.isForMainFrame == true) {
                    showError("Nao foi possivel conectar ao ESP32. Verifique IP, Wi-Fi e credenciais.")
                }
            }
        }

        if (readConfig().host.isBlank()) {
            showConnectionDialog(force = true)
        } else {
            loadConfiguredPanel()
        }
    }

    override fun onBackPressed() {
        if (webView.canGoBack()) {
            webView.goBack()
        } else {
            super.onBackPressed()
        }
    }

    private fun loadConfiguredPanel() {
        val config = readConfig()
        if (config.host.isBlank()) {
            showConnectionDialog(force = true)
            return
        }

        val finalUrl = Uri.parse(normalizeHost(config.host)).buildUpon()
            .path("/")
            .clearQuery()
            .appendQueryParameter("user", config.username)
            .appendQueryParameter("pass", config.password)
            .build()
            .toString()

        webView.loadUrl(finalUrl)
    }

    private fun showError(message: String) {
        emptyState.visibility = View.VISIBLE
        emptyState.text = message
        Toast.makeText(this, message, Toast.LENGTH_LONG).show()
    }

    private fun showConnectionDialog(force: Boolean) {
        val dialogView = LayoutInflater.from(this).inflate(R.layout.dialog_connection, null)
        val hostInput = dialogView.findViewById<EditText>(R.id.host_input)
        val userInput = dialogView.findViewById<EditText>(R.id.user_input)
        val passInput = dialogView.findViewById<EditText>(R.id.pass_input)
        val openApButton = dialogView.findViewById<Button>(R.id.open_ap_button)

        val current = readConfig()
        hostInput.setText(current.host)
        userInput.setText(current.username)
        passInput.setText(current.password)

        openApButton.setOnClickListener {
            hostInput.setText(DEFAULT_AP_HOST)
        }

        val dialog = AlertDialog.Builder(this)
            .setTitle(R.string.connection_title)
            .setView(dialogView)
            .setCancelable(!force)
            .setPositiveButton(R.string.save, null)
            .setNegativeButton(if (force) R.string.exit_app else R.string.cancel, null)
            .create()

        dialog.setOnShowListener {
            dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener {
                val host = hostInput.text.toString().trim()
                val user = userInput.text.toString().trim().ifBlank { DEFAULT_USER }
                val pass = passInput.text.toString().trim().ifBlank { DEFAULT_PASS }

                if (host.isBlank()) {
                    hostInput.error = getString(R.string.host_required)
                    return@setOnClickListener
                }

                saveConfig(ConnectionConfig(host, user, pass))
                dialog.dismiss()
                loadConfiguredPanel()
            }
        }

        dialog.setOnDismissListener {
            if (force && readConfig().host.isBlank()) {
                finish()
            }
        }

        dialog.show()

        dialog.getButton(AlertDialog.BUTTON_NEGATIVE).setOnClickListener {
            dialog.dismiss()
            if (force) {
                finish()
            }
        }
    }

    private fun normalizeHost(rawHost: String): String {
        val trimmed = rawHost.trim().removeSuffix("/")
        return if (trimmed.startsWith("http://") || trimmed.startsWith("https://")) {
            trimmed
        } else {
            "http://$trimmed"
        }
    }

    private fun readConfig(): ConnectionConfig {
        return ConnectionConfig(
            host = prefs.getString(KEY_HOST, "") ?: "",
            username = prefs.getString(KEY_USER, DEFAULT_USER) ?: DEFAULT_USER,
            password = prefs.getString(KEY_PASS, DEFAULT_PASS) ?: DEFAULT_PASS
        )
    }

    private fun saveConfig(config: ConnectionConfig) {
        prefs.edit()
            .putString(KEY_HOST, config.host)
            .putString(KEY_USER, config.username)
            .putString(KEY_PASS, config.password)
            .apply()
    }

    data class ConnectionConfig(
        val host: String,
        val username: String,
        val password: String
    )

    companion object {
        private const val PREFS_NAME = "alarme_setor_app"
        private const val KEY_HOST = "host"
        private const val KEY_USER = "user"
        private const val KEY_PASS = "pass"
        private const val DEFAULT_USER = "admin"
        private const val DEFAULT_PASS = "admin"
        private const val DEFAULT_AP_HOST = "http://192.168.4.1"
    }
}
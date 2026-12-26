package com.ratman.standoffmenu

import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.provider.Settings
import android.widget.Button
import android.widget.TextView
import android.widget.Toast
import androidx.appcompat.app.AppCompatActivity
import java.io.File

class MainActivity : AppCompatActivity() {

    private lateinit var status: TextView

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        status = findViewById(R.id.status)

        findViewById<Button>(R.id.btnInstall).setOnClickListener { installModule() }

        findViewById<Button>(R.id.btnFloat).setOnClickListener {
            if (!Settings.canDrawOverlays(this)) {
                startActivity(Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION,
                    Uri.parse("package:$packageName")))
                Toast.makeText(this, "Overlay iznini ver", Toast.LENGTH_SHORT).show()
                return@setOnClickListener
            }
            startForegroundService(Intent(this, FloatingMenuService::class.java))
            status.text = "Panel acildi"
        }

        findViewById<Button>(R.id.btnStop).setOnClickListener {
            stopService(Intent(this, FloatingMenuService::class.java))
            status.text = "Durduruldu"
        }
    }

    private fun installModule() {
        status.text = "Kuruluyor..."
        Thread {
            try {
                val out = File(filesDir, "standoffesp.zip")
                assets.open("standoffesp.zip").use { input ->
                    out.outputStream().use { output -> input.copyTo(output) }
                }
                val ok = runSu("magisk --install-module ${out.absolutePath}")
                runOnUiThread {
                    status.text = if (ok) "Kurulum bitti! Yeniden baslat."
                    else "Hata: root veya Magisk bulunamadi"
                }
            } catch (e: Exception) {
                runOnUiThread { status.text = "Hata: ${e.message}" }
            }
        }.start()
    }

    private fun runSu(cmd: String): Boolean {
        return try {
            val p = Runtime.getRuntime().exec(arrayOf("su", "-c", cmd))
            p.waitFor() == 0
        } catch (e: Exception) {
            false
        }
    }
}

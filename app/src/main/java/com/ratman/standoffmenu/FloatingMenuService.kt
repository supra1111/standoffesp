package com.ratman.standoffmenu

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Intent
import android.content.pm.ServiceInfo
import android.graphics.Color
import android.graphics.PixelFormat
import android.net.LocalServerSocket
import android.os.Build
import android.os.IBinder
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.CheckBox
import android.widget.LinearLayout
import android.widget.TextView
import org.json.JSONObject
import kotlin.concurrent.thread

object EspState {
    @Volatile var status = "Durum: bekleniyor"
    @Volatile var esp = false
    @Volatile var box = true
    @Volatile var glow = true
    @Volatile var rainbow = true
    @Volatile var line = false
    @Volatile var hp = true
    @Volatile var name = true
    @Volatile var dist = true
    @Volatile var headDot = true
    @Volatile var weapon = false
    @Volatile var reload = false
    @Volatile var fov = false
}

class FloatingMenuService : Service() {

    private lateinit var wm: WindowManager
    private lateinit var root: LinearLayout
    private var server: LocalServerSocket? = null
    private var x = 120
    private var y = 200

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int = START_STICKY

    override fun onCreate() {
        super.onCreate()
        createChannel()

        val n = Notification.Builder(this, "esp")
            .setContentTitle("Standoff ESP")
            .setContentText("Panel aktif")
            .setSmallIcon(android.R.drawable.ic_menu_info_details)
            .build()

        if (Build.VERSION.SDK_INT >= 34)
            startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
        else
            startForeground(1, n)

        wm = getSystemService(WINDOW_SERVICE) as WindowManager
        buildOverlay()
        startSocketServer()
    }

    private fun buildOverlay() {
        root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setBackgroundColor(Color.parseColor("#DD0F0F0F"))
            setPadding(24, 24, 24, 24)
        }

        val header = TextView(this).apply {
            text = "ESP  <surukle>"
            setTextColor(Color.parseColor("#00FF88"))
            setTextSize(18f)
            setPadding(8, 8, 8, 8)
        }

        val box = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }

        val statusView = TextView(this).apply {
            text = EspState.status
            setTextColor(Color.parseColor("#FFD54F"))
            setTextSize(12f)
            setPadding(8, 4, 8, 12)
        }

        root.addView(header)
        root.addView(statusView)
        root.addView(box)

        val handler = android.os.Handler(android.os.Looper.getMainLooper())
        val updater = object : Runnable {
            override fun run() {
                statusView.text = EspState.status
                handler.postDelayed(this, 1000)
            }
        }
        handler.post(updater)

        fun toggle(label: String, get: () -> Boolean, set: (Boolean) -> Unit) {
            val cb = CheckBox(this)
            cb.text = label
            cb.setTextColor(Color.WHITE)
            cb.isChecked = get()
            cb.setOnCheckedChangeListener { _, v -> set(v) }
            box.addView(cb)
        }

        toggle("ESP Ac", { EspState.esp }, { EspState.esp = it })
        toggle("Kutu (Box)", { EspState.box }, { EspState.box = it })
        toggle("Glow", { EspState.glow }, { EspState.glow = it })
        toggle("Rainbow", { EspState.rainbow }, { EspState.rainbow = it })
        toggle("Cizgi", { EspState.line }, { EspState.line = it })
        toggle("Can Bari", { EspState.hp }, { EspState.hp = it })
        toggle("Isim", { EspState.name }, { EspState.name = it })
        toggle("Mesafe", { EspState.dist }, { EspState.dist = it })
        toggle("Kafa Noktasi", { EspState.headDot }, { EspState.headDot = it })
        toggle("Silah", { EspState.weapon }, { EspState.weapon = it })
        toggle("Reload", { EspState.reload }, { EspState.reload = it })
        toggle("FOV Cember", { EspState.fov }, { EspState.fov = it })

        val lp = WindowManager.LayoutParams(
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.WRAP_CONTENT,
            WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
            WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or
            WindowManager.LayoutParams.FLAG_LAYOUT_IN_SCREEN,
            PixelFormat.TRANSLUCENT
        ).apply {
            gravity = Gravity.TOP or Gravity.START
            x = this@FloatingMenuService.x
            y = this@FloatingMenuService.y
        }

        header.setOnTouchListener(object : View.OnTouchListener {
            private var dx = 0f
            private var dy = 0f
            override fun onTouch(v: View, e: MotionEvent): Boolean {
                when (e.action) {
                    MotionEvent.ACTION_DOWN -> {
                        dx = e.rawX - lp.x
                        dy = e.rawY - lp.y
                        return true
                    }
                    MotionEvent.ACTION_MOVE -> {
                        lp.x = (e.rawX - dx).toInt()
                        lp.y = (e.rawY - dy).toInt()
                        wm.updateViewLayout(root, lp)
                        return true
                    }
                }
                return false
            }
        })

        wm.addView(root, lp)
    }

    private fun startSocketServer() {
        thread(isDaemon = true) {
            try {
                server = LocalServerSocket("standoffesp")
                while (true) {
                    val c = server?.accept() ?: break
                    try {
                        val line = c.inputStream.bufferedReader().readLine()
                        if (!line.isNullOrBlank()) EspState.status = line
                    } catch (_: Exception) {
                    }
                    val json = JSONObject().apply {
                        put("esp", EspState.esp)
                        put("box", EspState.box)
                        put("glow", EspState.glow)
                        put("rainbow", EspState.rainbow)
                        put("line", EspState.line)
                        put("hp", EspState.hp)
                        put("name", EspState.name)
                        put("dist", EspState.dist)
                        put("headDot", EspState.headDot)
                        put("weapon", EspState.weapon)
                        put("reload", EspState.reload)
                        put("fov", EspState.fov)
                    }.toString()
                    c.outputStream.write((json + "\n").toByteArray())
                    c.outputStream.flush()
                    c.close()
                }
            } catch (_: Exception) {
            }
        }
    }

    private fun createChannel() {
        val nm = getSystemService(NOTIFICATION_SERVICE) as NotificationManager
        nm.createNotificationChannel(
            NotificationChannel("esp", "Standoff ESP", NotificationManager.IMPORTANCE_LOW)
        )
    }

    override fun onDestroy() {
        try { server?.close() } catch (_: Exception) {}
        if (::root.isInitialized) {
            try { wm.removeView(root) } catch (_: Exception) {}
        }
        super.onDestroy()
    }
}

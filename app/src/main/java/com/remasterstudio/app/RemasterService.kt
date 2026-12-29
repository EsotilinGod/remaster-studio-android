package com.remasterstudio.app

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.net.Uri
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import androidx.core.app.NotificationCompat
import java.util.concurrent.Executors

class RemasterService : Service() {

    companion object {
        const val CHANNEL_ID = "remaster_progress_channel"
        const val DONE_CHANNEL_ID = "remaster_done_channel"
        const val ACTION_PROGRESS = "com.remasterstudio.app.PROGRESS"
        const val EXTRA_URIS = "uris"
        const val EXTRA_STATUS = "status"
        const val EXTRA_PROGRESS = "progress"
        const val EXTRA_LOG = "log"
        const val EXTRA_DONE = "done"
    }

    private val executor = Executors.newSingleThreadExecutor()
    private var wakeLock: PowerManager.WakeLock? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        nm.createNotificationChannel(
            NotificationChannel(CHANNEL_ID, "Progreso de remasterización", NotificationManager.IMPORTANCE_LOW)
        )
        nm.createNotificationChannel(
            NotificationChannel(DONE_CHANNEL_ID, "Remasterización completada", NotificationManager.IMPORTANCE_HIGH)
        )
    }

    private fun buildProgressNotification(title: String, text: String, progress: Int): Notification {
        val openIntent = PendingIntent.getActivity(
            this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_download)
            .setContentTitle(title)
            .setContentText(text)
            .setOngoing(true)
            .setProgress(100, progress, false)
            .setContentIntent(openIntent)
            .build()
    }

    private fun sendDoneNotification(title: String, text: String) {
        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager
        val openIntent = PendingIntent.getActivity(
            this, 1, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT
        )
        val n = NotificationCompat.Builder(this, DONE_CHANNEL_ID)
            .setSmallIcon(android.R.drawable.stat_sys_download_done)
            .setContentTitle(title)
            .setContentText(text)
            .setAutoCancel(true)
            .setContentIntent(openIntent)
            .build()
        nm.notify(2001, n)
    }

    private fun emitUpdate(status: String, progress: Int, logLine: String, done: Boolean = false) {
        val i = Intent(ACTION_PROGRESS).apply {
            setPackage(packageName)
            putExtra(EXTRA_STATUS, status)
            putExtra(EXTRA_PROGRESS, progress)
            putExtra(EXTRA_LOG, logLine)
            putExtra(EXTRA_DONE, done)
        }
        sendBroadcast(i)
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val uriStrings = intent?.getStringArrayListExtra(EXTRA_URIS) ?: run {
            stopSelf()
            return START_NOT_STICKY
        }
        val uris = uriStrings.map { Uri.parse(it) }
        val params = RemasterParams(
            vocalBoostDb = intent.getFloatExtra("vocal", 0.8f),
            airAmount = intent.getFloatExtra("air", 1.0f),
            punchAmount = intent.getFloatExtra("punch", 1.0f),
            targetLufs = intent.getFloatExtra("lufs", -10.2f),
            doDeclip = intent.getBooleanExtra("declip", true),
            doDeclick = intent.getBooleanExtra("declick", true),
            exportStereo = intent.getBooleanExtra("stereo", true),
            export360 = intent.getBooleanExtra("binaural", true)
        )

        val notif = buildProgressNotification("Remaster Studio", "Iniciando procesamiento...", 0)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
            startForeground(1001, notif, ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC)
        } else {
            startForeground(1001, notif)
        }

        val pm = getSystemService(Context.POWER_SERVICE) as PowerManager
        wakeLock = pm.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "RemasterStudio::DspLock").apply {
            acquire(30 * 60 * 1000L)
        }

        val nm = getSystemService(Context.NOTIFICATION_SERVICE) as NotificationManager

        executor.execute {
            var okCount = 0
            for ((idx, uri) in uris.withIndex()) {
                val songTitle = AudioProcessor.getFileName(this, uri)
                val basePct = (idx * 100) / uris.size
                val status = "Canción ${idx + 1}/${uris.size}: $songTitle"
                nm.notify(1001, buildProgressNotification("Remasterizando (${idx + 1}/${uris.size})", songTitle, basePct))
                emitUpdate(status, basePct, "▶ $songTitle")
                try {
                    val saved = AudioProcessor.processSong(this, uri, params) { msg ->
                        val stepPct = ((idx * 100) + 50) / uris.size
                        nm.notify(1001, buildProgressNotification("Remasterizando (${idx + 1}/${uris.size})", msg, stepPct))
                        emitUpdate(status, stepPct, "  $msg")
                    }
                    okCount++
                    emitUpdate(status, ((idx + 1) * 100) / uris.size, "✅ Guardado en Música/RemasterStudio: ${saved.joinToString(", ")}")
                } catch (e: Exception) {
                    emitUpdate(status, ((idx + 1) * 100) / uris.size, "❌ Error en $songTitle: ${e.message}")
                }
            }

            emitUpdate("✅ Completado ($okCount/${uris.size})", 100, "🎉 Lote finalizado en Música/RemasterStudio/", done = true)
            sendDoneNotification("✅ Remasterización lista", "Se procesaron $okCount de ${uris.size} canciones en Música/RemasterStudio.")
            try {
                if (wakeLock?.isHeld == true) wakeLock?.release()
            } catch (_: Exception) {}
            stopForeground(STOP_FOREGROUND_REMOVE)
            stopSelf()
        }

        return START_NOT_STICKY
    }

    override fun onDestroy() {
        super.onDestroy()
        executor.shutdownNow()
    }
}

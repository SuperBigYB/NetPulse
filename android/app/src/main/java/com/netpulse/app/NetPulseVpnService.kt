package com.netpulse.app

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Intent
import android.net.VpnService
import android.os.Build
import android.os.ParcelFileDescriptor
import androidx.core.app.NotificationCompat
import java.io.FileInputStream
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.concurrent.thread

class NetPulseVpnService : VpnService() {

  private var tun: ParcelFileDescriptor? = null
  private val running = AtomicBoolean(false)
  private var reader: Thread? = null

  override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
    when (intent?.action) {
      ACTION_STOP -> {
        stopTunnel()
        stopSelf()
        return START_NOT_STICKY
      }
      ACTION_START -> {
        startForeground(NOTIFY_ID, buildNotification())
        startTunnel()
        return START_STICKY
      }
    }
    return START_NOT_STICKY
  }

  override fun onDestroy() {
    stopTunnel()
    super.onDestroy()
  }

  private fun startTunnel() {
    if (running.getAndSet(true)) {
      return
    }
    NativeEngine.nativeReset()
    val builder = Builder()
      .setSession("NetPulse")
      .addAddress("10.0.0.2", 32)
      .addRoute("0.0.0.0", 0)
      .addDnsServer("1.1.1.1")
    try {
      builder.addDisallowedApplication(packageName)
    } catch (_: Exception) {
      /* ignore on very old APIs */
    }
    val pfd = builder.establish() ?: run {
      running.set(false)
      stopSelf()
      return
    }
    tun = pfd
    reader = thread(name = "netpulse-tun") {
      val buf = ByteArray(65536)
      FileInputStream(pfd.fileDescriptor).use { fis ->
        while (running.get()) {
          val n = fis.read(buf)
          if (n <= 0) {
            break
          }
          val ts = System.nanoTime()
          NativeEngine.nativeFeedPacket(buf, n, ts)
        }
      }
    }
  }

  private fun stopTunnel() {
    running.set(false)
    try {
      tun?.close()
    } catch (_: Exception) {
    }
    tun = null
    try {
      reader?.join(3000)
    } catch (_: InterruptedException) {
    }
    reader = null
  }

  private fun buildNotification(): Notification {
    val nm = getSystemService(NOTIFICATION_SERVICE) as NotificationManager
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
      nm.createNotificationChannel(
        NotificationChannel(CHANNEL_ID, "NetPulse VPN", NotificationManager.IMPORTANCE_LOW),
      )
    }
    val pi = PendingIntent.getActivity(
      this,
      0,
      Intent(this, MainActivity::class.java),
      PendingIntent.FLAG_IMMUTABLE,
    )
    return NotificationCompat.Builder(this, CHANNEL_ID)
      .setContentTitle("NetPulse")
      .setContentText("VPN 采集已开启（演示：不转发流量，可能导致断网）")
      .setSmallIcon(android.R.drawable.ic_dialog_info)
      .setContentIntent(pi)
      .build()
  }

  companion object {
    const val ACTION_START = "com.netpulse.app.vpn.START"
    const val ACTION_STOP = "com.netpulse.app.vpn.STOP"
    private const val CHANNEL_ID = "netpulse_vpn"
    private const val NOTIFY_ID = 42
  }
}

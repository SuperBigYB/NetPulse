package com.netpulse.app

import android.content.Intent
import android.net.VpnService
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.core.content.ContextCompat
import kotlinx.coroutines.delay
import org.json.JSONObject

class MainActivity : ComponentActivity() {

  private val vpnPermission =
    registerForActivityResult(ActivityResultContracts.StartActivityForResult()) { result ->
      if (result.resultCode == RESULT_OK) {
        startVpn()
      }
    }

  override fun onCreate(savedInstanceState: Bundle?) {
    super.onCreate(savedInstanceState)
    setContent {
      MaterialTheme {
        Surface(modifier = Modifier.fillMaxSize()) {
          var jsonText by remember { mutableStateOf("{}") }
          LaunchedEffect(Unit) {
            while (true) {
              jsonText = try {
                NativeEngine.nativeStatsJson()
              } catch (e: Throwable) {
                "{\"error\":\"${e.message}\"}"
              }
              delay(1000L)
            }
          }
          val pretty = remember(jsonText) {
            try {
              JSONObject(jsonText).toString(2)
            } catch (_: Exception) {
              jsonText
            }
          }
          Column(
            modifier = Modifier.fillMaxSize().padding(24.dp),
            verticalArrangement = Arrangement.spacedBy(16.dp, Alignment.CenterVertically),
            horizontalAlignment = Alignment.CenterHorizontally,
          ) {
            Text("NetPulse Android（VpnService + JNI）", style = MaterialTheme.typography.titleLarge)
            Text(
              "说明：当前为演示隧道，不转发 IP 包，设备可能暂时无法上网。桌面端使用 Pcap++/nDPI；移动端 JNI 为 L3 粗分类，" +
                "可在 CMake 中接入 nDPI 动态库以满足 LGPL 分发要求。",
              style = MaterialTheme.typography.bodyMedium,
            )
            Button(onClick = { requestVpnAndStart() }) {
              Text("启动 VPN 采集")
            }
            Button(onClick = { stopVpn() }) {
              Text("停止")
            }
            Text(pretty, style = MaterialTheme.typography.bodySmall, modifier = Modifier.padding(top = 8.dp))
          }
        }
      }
    }
  }

  private fun requestVpnAndStart() {
    val intent = VpnService.prepare(this)
    if (intent != null) {
      vpnPermission.launch(intent)
    } else {
      startVpn()
    }
  }

  private fun startVpn() {
    val i = Intent(this, NetPulseVpnService::class.java).setAction(NetPulseVpnService.ACTION_START)
    ContextCompat.startForegroundService(this, i)
  }

  private fun stopVpn() {
    val i = Intent(this, NetPulseVpnService::class.java).setAction(NetPulseVpnService.ACTION_STOP)
    startService(i)
  }
}

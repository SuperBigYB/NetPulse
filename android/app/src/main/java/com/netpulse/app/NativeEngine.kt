package com.netpulse.app

object NativeEngine {
  init {
    System.loadLibrary("netpulse_jni")
  }

  @JvmStatic
  external fun nativeReset()

  @JvmStatic
  external fun nativeFeedPacket(data: ByteArray, len: Int, tsNs: Long)

  @JvmStatic
  external fun nativeStatsJson(): String
}

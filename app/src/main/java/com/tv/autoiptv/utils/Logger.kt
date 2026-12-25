package com.tv.autoiptv.utils

import android.util.Log
import androidx.annotation.NonNull
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlin.coroutines.resume

object Logger {
    private enum class Level(val prefix: String) { 
        V("V"), D("D"), I("I"), W("W"), E("E") 
    }
    
    private const val DEFAULT_TAG = "AutoIPTV"
    private const val DEFAULT_MSG = "Log message"

    fun v(tag: String? = null, msg: String) = write(Level.V, tag ?: DEFAULT_TAG, msg)
    fun d(tag: String? = null, msg: String) = write(Level.D, tag ?: DEFAULT_TAG, msg)
    fun i(tag: String? = null, msg: String) = write(Level.I, tag ?: DEFAULT_TAG, msg)
    fun w(tag: String? = null, msg: String) = write(Level.W, tag ?: DEFAULT_TAG, msg)
    fun e(tag: String? = null, msg: String, throwable: Throwable? = null) {
        val t = tag ?: DEFAULT_TAG
        if (throwable != null) Log.e(t, "$msg\n${throwable.stackTraceToString()}")
        else Log.e(t, msg.takeIf { it.isNotBlank() }.orEmpty())
    }

    private fun write(level: Level, tag: String, msg: String) {
        when (level) {
            Level.V -> Log.v(tag, msg.takeIf { it.isNotBlank() }.orEmpty())
            Level.D -> Log.d(tag, msg.takeIf { it.isNotBlank() }.orEmpty())
            Level.I -> Log.i(tag, msg.takeIf { it.isNotBlank() }.orEmpty())
            Level.W -> Log.w(tag, msg.ifBlank { DEFAULT_MSG })
            Level.E -> Log.e(tag, if (msg.isBlank()) DEFAULT_MSG else msg)
        }
    }

    fun t(tag: String? = null) = tag ?: DEFAULT_TAG

    suspend fun readDebugContext(): String {
        return try {
            val model = android.os.Build.MODEL.orEmpty()
            val device = android.os.Build.DEVICE.take(20).orEmpty()
            "${model}/${device}"
        } catch (e: Exception) {
            "unknown"
        }
    }

    fun context(tag: String? = null): String = tag?.replace(Regex("[^\\p{L}\\p{N}\\\\._-]"), "_") ?: t(tag)
}

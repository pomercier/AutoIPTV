package com.tv.autoiptv.data.remote

import java.io.IOException
import java.io.InputStream

class LimitedInput(private val stream: InputStream, private var remaining: Long) : InputStream() {
    override fun read(): Int {
        val value = stream.read()
        if (value != -1 && --remaining < 0) throw IOException("Source trop volumineuse")
        return value
    }
    override fun read(b: ByteArray, off: Int, len: Int): Int {
        val n = stream.read(b, off, len)
        if (n > 0) { remaining -= n; if (remaining < 0) throw IOException("Source trop volumineuse") }
        return n
    }
    override fun close() = stream.close()
}

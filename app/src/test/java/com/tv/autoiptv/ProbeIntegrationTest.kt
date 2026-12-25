package com.tv.autoiptv

import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.remote.HealthCheckSummary
import com.tv.autoiptv.data.remote.HealthStore
import com.tv.autoiptv.data.remote.StreamHealthChecker
import com.tv.autoiptv.data.remote.HEALTH_RETRY_BASE_MS
import kotlinx.coroutines.runBlocking
import okhttp3.OkHttpClient
import org.junit.After
import org.junit.Assert.*
import org.junit.Before
import org.junit.Test
import java.io.InputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

class ProbeIntegrationTest {
    private lateinit var serverSocket: ServerSocket
    private lateinit var executor: ExecutorService
    private lateinit var acceptThread: Thread
    private lateinit var base: String
    private val tsBytes = ByteArray(376) { 0x47 }
    private val client = OkHttpClient.Builder()
        .connectTimeout(500, TimeUnit.MILLISECONDS)
        .readTimeout(300, TimeUnit.MILLISECONDS)
        .callTimeout(900, TimeUnit.MILLISECONDS)
        .build()

    private data class Response(val status: String, val type: String, val body: ByteArray)

    private fun readHeaders(input: InputStream): String {
        val out = StringBuilder()
        var last4 = 0
        while (out.length < 8192) {
            val b = input.read()
            if (b < 0) break
            out.append(b.toChar())
            last4 = (last4 shl 8) or b
            if (last4 == 0x0d0a0d0a) break
        }
        return out.toString()
    }

    private fun handle(socket: Socket) {
        try {
            socket.soTimeout = 2000
            val request = readHeaders(socket.getInputStream())
            val path = request.lineSequence().firstOrNull()?.split(' ')?.getOrNull(1)?.substringBefore('?') ?: "/"
            if (path == "/slow") {
                try { Thread.sleep(1500) } catch (_: InterruptedException) { Thread.currentThread().interrupt() }
                return
            }
            if (path == "/hls/slow.m3u8") {
                val partial = "HTTP/1.1 200 OK\r\nContent-Type: application/vnd.apple.mpegurl\r\n" +
                    "Content-Length: 100\r\nConnection: close\r\n\r\n" + "#EXTM3U\n"
                val out = socket.getOutputStream()
                out.write(partial.toByteArray(Charsets.ISO_8859_1))
                out.flush()
                try { Thread.sleep(1500) } catch (_: InterruptedException) { Thread.currentThread().interrupt() }
                return
            }
            val reply: Response = when (path) {
                "/ts", "/hls/live/seg.ts" -> Response("200 OK", "video/mp2t", tsBytes)
                "/hls/master.m3u8" -> Response("200 OK", "application/vnd.apple.mpegurl",
                    "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=100000\nlive/variant.m3u8\n".toByteArray())
                "/hls/live/variant.m3u8" -> Response("200 OK", "application/vnd.apple.mpegurl",
                    "#EXTM3U\n#EXTINF:4,\nseg.ts\n".toByteArray())
                "/hls/dead.m3u8" -> Response("200 OK", "application/vnd.apple.mpegurl",
                    "#EXTM3U\n#EXTINF:4,\nmissing.ts\n".toByteArray())
                "/missing", "/hls/missing.ts" -> Response("404 Not Found", "text/plain", ByteArray(0))
                else -> Response("404 Not Found", "text/plain", ByteArray(0))
            }
            val head = "HTTP/1.1 ${reply.status}\r\nContent-Type: ${reply.type}\r\n" +
                "Content-Length: ${reply.body.size}\r\nConnection: close\r\n\r\n"
            val out = socket.getOutputStream()
            out.write(head.toByteArray(Charsets.ISO_8859_1))
            out.write(reply.body)
            out.flush()
        } catch (_: Exception) {
        } finally {
            runCatching { socket.close() }
        }
    }

    @Before fun startServer() {
        serverSocket = ServerSocket(0, 50, InetAddress.getLoopbackAddress())
        executor = Executors.newCachedThreadPool()
        acceptThread = Thread {
            while (!serverSocket.isClosed) {
                try {
                    val socket = serverSocket.accept()
                    executor.execute { handle(socket) }
                } catch (_: Exception) {
                    break
                }
            }
        }.apply { isDaemon = true; start() }
        base = "http://127.0.0.1:${serverSocket.localPort}"
    }

    @After fun stopServer() {
        runCatching { serverSocket.close() }
        executor.shutdownNow()
        acceptThread.join(1000)
    }

    private fun channel(id: String, path: String, active: Boolean = true, failures: Int = 0, failedAt: Long? = null) =
        Channel(id, id, "", "", "Test", base + path, active = active, failCount = failures, lastFailedAt = failedAt)

    private class FakeStore(initial: List<Channel>) : HealthStore {
        private val rows = initial.toMutableList()
        override suspend fun allChannels(): List<Channel> = rows.toList()
        override suspend fun setHealth(id: String, url: String, count: Int, now: Long) {
            val i = rows.indexOfFirst { it.id == id && it.url == url }
            if (i < 0) return
            val old = rows[i]
            rows[i] = old.copy(
                failCount = count,
                lastFailedAt = if (count == 0) null else now,
                active = when { count == 0 -> true; count >= 2 -> false; else -> old.active }
            )
        }
        fun channel(id: String) = rows.first { it.id == id }
        fun snapshot(): List<Channel> = rows.toList()
    }

    private fun runCheck(store: FakeStore): HealthCheckSummary =
        runBlocking { StreamHealthChecker(store, client).checkChannels() }

    @Test fun tsAndHlsVariantChainAreValidated() {
        val store = FakeStore(listOf(channel("ts", "/ts"), channel("hls", "/hls/master.m3u8")))
        val summary = runCheck(store)
        assertEquals(2, summary.checked)
        assertEquals(0, summary.eliminated)
        assertFalse(summary.aborted)
        assertTrue(store.channel("ts").active)
        assertTrue(store.channel("hls").active)
    }

    @Test fun deadHlsSegmentEliminatesImmediately() {
        val store = FakeStore(listOf(channel("hls", "/hls/dead.m3u8")))
        val summary = runCheck(store)
        assertEquals(1, summary.eliminated)
        assertFalse(store.channel("hls").active)
        assertTrue(store.channel("hls").failCount >= 2)
    }

    @Test fun http404EliminatesImmediately() {
        val store = FakeStore(listOf(channel("missing", "/missing")))
        val summary = runCheck(store)
        assertEquals(1, summary.eliminated)
        assertFalse(summary.aborted)
        assertFalse(store.channel("missing").active)
        assertEquals(2, store.channel("missing").failCount)
    }

    @Test fun timeoutIsConfirmedThenEliminatedAfterSecondStrike() {
        val store = FakeStore(listOf(channel("ok", "/ts"), channel("slow", "/slow")))
        val first = runCheck(store)
        assertEquals(0, first.eliminated)
        assertFalse(first.aborted)
        assertTrue(store.channel("slow").active)
        assertEquals(1, store.channel("slow").failCount)
        val second = runCheck(store)
        assertEquals(1, second.eliminated)
        assertFalse(store.channel("slow").active)
        assertEquals(2, store.channel("slow").failCount)
    }

    @Test fun partialHlsTransferTimeoutIsAmbiguousThenEliminated() {
        val store = FakeStore(listOf(channel("ok", "/ts"), channel("slowhls", "/hls/slow.m3u8")))
        val first = runCheck(store)
        assertFalse(first.aborted)
        assertEquals(0, first.eliminated)
        assertTrue(store.channel("slowhls").active)
        assertEquals(1, store.channel("slowhls").failCount)
        val second = runCheck(store)
        assertEquals(1, second.eliminated)
        assertFalse(store.channel("slowhls").active)
        assertEquals(2, store.channel("slowhls").failCount)
    }

    @Test fun globalOutageAbortsWithoutModification() {
        val initial = listOf(channel("a", "/slow"), channel("b", "/slow"))
        val store = FakeStore(initial)
        val summary = runCheck(store)
        assertTrue(summary.aborted)
        assertEquals(0, summary.eliminated)
        assertEquals(0, summary.restored)
        assertEquals(initial, store.snapshot())
    }

    @Test fun eliminatedChannelIsRecheckedAfterBackoffAndRestored() {
        val now = System.currentTimeMillis()
        val due = channel("revive", "/ts", active = false, failures = 2, failedAt = now - HEALTH_RETRY_BASE_MS - 1000)
        val notDue = channel("later", "/ts", active = false, failures = 2, failedAt = now)
        val store = FakeStore(listOf(due, notDue))
        val summary = runCheck(store)
        assertEquals(1, summary.checked)
        assertEquals(1, summary.restored)
        assertTrue(store.channel("revive").active)
        assertEquals(0, store.channel("revive").failCount)
        assertNull(store.channel("revive").lastFailedAt)
        assertFalse(store.channel("later").active)
    }
}

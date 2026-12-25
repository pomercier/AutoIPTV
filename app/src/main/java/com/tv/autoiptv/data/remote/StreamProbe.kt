package com.tv.autoiptv.data.remote

import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.IptvDao
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.sync.Semaphore
import kotlinx.coroutines.sync.withPermit
import kotlinx.coroutines.withContext
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull
import okhttp3.OkHttpClient
import okhttp3.Request
import okhttp3.Response
import java.io.IOException
import java.util.Locale
import java.util.concurrent.atomic.AtomicInteger

/** Small persistence boundary so the probe pipeline can be tested with an in-memory store. */
interface HealthStore {
    suspend fun allChannels(): List<Channel>
    suspend fun setHealth(id: String, url: String, count: Int, now: Long)
}

class DaoHealthStore(private val dao: IptvDao) : HealthStore {
    override suspend fun allChannels(): List<Channel> = dao.allChannels()
    override suspend fun setHealth(id: String, url: String, count: Int, now: Long) = dao.setHealth(id, url, count, now)
}

class StreamHealthChecker(
    private val store: HealthStore,
    private val client: OkHttpClient = Network.probeClient
) {
    constructor(dao: IptvDao, client: OkHttpClient = Network.probeClient) : this(DaoHealthStore(dao), client)

    private data class Checked(val channel: Channel, val result: ProbeResult)

    private fun request(url: String, c: Channel): Request = Request.Builder().url(url)
        .header("User-Agent", c.userAgent.ifBlank { "AutoIPTV/1.0" })
        .apply { if (c.referrer.isNotBlank()) header("Referer", c.referrer) }
        .header("Accept", "*/*")
        .build()

    private data class LimitedBody(val bytes: ByteArray, val transportFailed: Boolean)

    /** Returns null when the socket failed before sending any byte (likely transient). */
    private fun readLimited(response: Response, max: Int): LimitedBody? {
        val body = response.body ?: return LimitedBody(ByteArray(0), false)
        val input = body.byteStream()
        val out = ByteArray(max)
        var total = 0
        var failed = false
        try {
            while (total < max) {
                val n = input.read(out, total, minOf(4096, max - total))
                if (n <= 0) break
                total += n
                if (total >= 4096) {
                    val prefix = String(out, 0, minOf(total, 64), Charsets.UTF_8)
                        .trimStart('\uFEFF', ' ', '\t', '\r', '\n')
                    if (!prefix.startsWith("#EXTM3U", ignoreCase = true)) break
                }
            }
        } catch (_: IOException) {
            // A live stream can drop before we accumulated the full probe buffer.
            failed = true
        }
        return if (total == 0 && failed) null else LimitedBody(out.copyOf(total), failed)
    }

    private fun probeUrl(url: String, c: Channel, depth: Int = 0): ProbeResult {
        if (url.toHttpUrlOrNull() == null) return ProbeResult(ProbeVerdict.DEAD, "URL invalide")
        return try {
            probeUrlUnsafe(url, c, depth)
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            ProbeResult(ProbeVerdict.UNREACHABLE, e.message?.take(120) ?: "Erreur de vérification")
        }
    }

    private fun probeUrlUnsafe(url: String, c: Channel, depth: Int): ProbeResult = try {
        client.newCall(request(url, c)).execute().use { response ->
            val code = response.code
            val statusResult = StreamProbeClassifier.classifyHttpStatus(code)
            if (statusResult != null) statusResult
            else {
                val contentType = response.header("Content-Type")
                val limited = readLimited(response, 32 * 1024)
                    ?: return@use ProbeResult(ProbeVerdict.UNREACHABLE, "Délai dépassé")
                val bytes = limited.bytes
                val sniff = StreamProbeClassifier.classifyBytes(bytes, contentType)
                if (sniff.verdict != ProbeVerdict.OK) {
                    // A playlist cut mid-transfer is an ambiguous network failure, not proof it is empty.
                    if (limited.transportFailed && streamLooksHls(bytes, contentType) &&
                        sniff.verdict == ProbeVerdict.DEAD) ProbeResult(ProbeVerdict.UNREACHABLE, "Transfert interrompu")
                    else sniff
                } else if (streamLooksHls(bytes, contentType)) {
                    val text = String(bytes, Charsets.UTF_8)
                    val next = StreamProbeClassifier.firstHlsUri(text, response.request.url.toString())
                    if (next == null) {
                        if (limited.transportFailed) ProbeResult(ProbeVerdict.UNREACHABLE, "Transfert interrompu")
                        else ProbeResult(ProbeVerdict.DEAD, "Playlist HLS vide")
                    } else if (depth >= 3) ProbeResult(ProbeVerdict.OK)
                    else probeUrl(next, c, depth + 1)
                } else ProbeResult(ProbeVerdict.OK)
            }
        }
    } catch (e: IOException) {
        val reason = e.message?.take(120) ?: e.javaClass.simpleName
        ProbeResult(ProbeVerdict.UNREACHABLE, reason)
    }

    private fun streamLooksHls(bytes: ByteArray, contentType: String?): Boolean {
        val text = String(bytes, Charsets.UTF_8).trimStart('\uFEFF', ' ', '\t', '\r', '\n')
        return text.startsWith("#EXTM3U", ignoreCase = true) ||
            contentType.orEmpty().lowercase(Locale.ROOT).contains("mpegurl")
    }

    private suspend fun probeAll(channels: List<Channel>, onProgress: ((Int, Int) -> Unit)?): List<Checked> {
        val semaphore = Semaphore(16)
        val done = AtomicInteger()
        return coroutineScope {
            channels.map { c ->
                async(Dispatchers.IO) {
                    semaphore.withPermit {
                        val result = probeUrl(c.url, c)
                        onProgress?.invoke(done.incrementAndGet(), channels.size)
                        Checked(c, result)
                    }
                }
            }.awaitAll()
        }
    }

    private fun outage(checked: List<Checked>): Boolean =
        checked.size >= 2 && checked.all { it.result.verdict == ProbeVerdict.UNREACHABLE }

    /**
     * Probe active channels and eliminated channels whose backoff has elapsed. Definitive
     * failures (HTTP 4xx, HTML page, empty body, empty/malformed HLS) eliminate immediately;
     * ambiguous network errors are confirmed by one immediate retry, then need two consecutive
     * strikes. A global network outage aborts without modifying data. Successful re-checks
     * automatically restore eliminated channels.
     */
    suspend fun checkChannels(onProgress: (Int, Int) -> Unit = { _, _ -> }): HealthCheckSummary = withContext(Dispatchers.IO) {
        val now = System.currentTimeMillis()
        val candidates = store.allChannels().filter { it.active || healthRecheckDue(it, now) }
        if (candidates.isEmpty()) return@withContext HealthCheckSummary(0, 0, 0)
        val first = probeAll(candidates, onProgress)
        if (outage(first)) return@withContext HealthCheckSummary(0, 0, first.size, aborted = true)

        // Ambiguous errors (timeouts, connection resets, 5xx) get a second immediate probe.
        val ambiguous = first.filter { it.result.verdict == ProbeVerdict.UNREACHABLE }
        val confirmed = if (ambiguous.isEmpty()) first else {
            val retries = probeAll(ambiguous.map { it.channel }, null)
                .associateBy { it.channel.id to it.channel.url }
            first.map { c ->
                if (c.result.verdict != ProbeVerdict.UNREACHABLE) c
                else retries[c.channel.id to c.channel.url]?.let { Checked(c.channel, it.result) } ?: c
            }
        }
        if (outage(confirmed)) return@withContext HealthCheckSummary(0, 0, confirmed.size, aborted = true)

        val finishedAt = System.currentTimeMillis()
        var eliminated = 0
        var restored = 0
        for ((c, result) in confirmed) {
            when (result.verdict) {
                ProbeVerdict.OK -> {
                    if (c.failCount > 0 || !c.active) {
                        store.setHealth(c.id, c.url, 0, finishedAt)
                        if (!c.active) restored++
                    }
                }
                ProbeVerdict.DEAD -> {
                    if (c.active) {
                        eliminated++
                        store.setHealth(c.id, c.url, 2, finishedAt)
                    } else {
                        store.setHealth(c.id, c.url, nextDeadFailCount(c.failCount), finishedAt)
                    }
                }
                ProbeVerdict.UNREACHABLE -> {
                    if (c.active) {
                        val next = (c.failCount + 1).coerceAtMost(2)
                        if (next >= 2) eliminated++
                        store.setHealth(c.id, c.url, next, finishedAt)
                    } else {
                        store.setHealth(c.id, c.url, nextDeadFailCount(c.failCount), finishedAt)
                    }
                }
            }
        }
        HealthCheckSummary(eliminated, restored, confirmed.size)
    }
}

package com.tv.autoiptv.data.remote

import com.tv.autoiptv.data.local.Channel
import java.net.URI
import java.util.Locale

enum class ProbeVerdict { OK, DEAD, UNREACHABLE }
data class ProbeResult(val verdict: ProbeVerdict, val reason: String = "")
data class HealthCheckSummary(val eliminated: Int, val restored: Int, val checked: Int, val aborted: Boolean = false)

const val HEALTH_RETRY_BASE_MS = 24L * 60 * 60 * 1000
const val HEALTH_RETRY_MAX_MS = 7L * 24 * 60 * 60 * 1000

/** Exponential backoff between automatic re-checks of eliminated channels (24 h, 48 h, … cap 7 days). */
fun healthRetryDelayMs(failCount: Int): Long {
    val steps = (failCount - 2).coerceIn(0, 10)
    return minOf(HEALTH_RETRY_MAX_MS, HEALTH_RETRY_BASE_MS shl steps)
}

fun nextDeadFailCount(current: Int): Int = if (current < 2) 2 else (current + 1).coerceAtMost(60)

fun healthRecheckDue(channel: Channel, now: Long): Boolean =
    !channel.active && channel.failCount >= 2 &&
        (channel.lastFailedAt == null || now - channel.lastFailedAt >= healthRetryDelayMs(channel.failCount))

/** Lightweight validation of IPTV responses; no decoder or full download is required. */
object StreamProbeClassifier {
    fun classifyHttpStatus(code: Int): ProbeResult? = when {
        code in 200..299 -> null
        code == 408 || code == 429 || code >= 500 -> ProbeResult(ProbeVerdict.UNREACHABLE, "HTTP $code")
        else -> ProbeResult(ProbeVerdict.DEAD, "HTTP $code")
    }

    fun classifyBytes(bytes: ByteArray, contentType: String?): ProbeResult {
        if (bytes.isEmpty()) return ProbeResult(ProbeVerdict.DEAD, "Flux vide")
        val text = String(bytes.copyOf(minOf(bytes.size, 4096)), Charsets.UTF_8)
            .trimStart('\uFEFF', ' ', '\t', '\r', '\n')
        val lower = text.lowercase(Locale.ROOT)
        if (lower.startsWith("<!doctype html") || lower.startsWith("<html") ||
            lower.contains("<title>404") || lower.contains("page not found") ||
            (lower.contains("<body") && !lower.contains("#extm3u") && !lower.contains("<mpd"))) {
            return ProbeResult(ProbeVerdict.DEAD, "Page HTML au lieu d'un flux")
        }
        if (lower.startsWith("#extm3u")) return ProbeResult(ProbeVerdict.OK)
        if (lower.contains("<mpd")) return ProbeResult(ProbeVerdict.OK)
        val b0 = bytes[0].toInt() and 0xFF
        val b1 = bytes.getOrNull(1)?.toInt()?.and(0xFF) ?: -1
        val b2 = bytes.getOrNull(2)?.toInt()?.and(0xFF) ?: -1
        val b3 = bytes.getOrNull(3)?.toInt()?.and(0xFF) ?: -1
        val ts = b0 == 0x47 && (bytes.size < 189 || (bytes[188].toInt() and 0xFF) == 0x47)
        val flv = b0 == 0x46 && b1 == 0x4C && b2 == 0x56
        val ebml = b0 == 0x1A && b1 == 0x45 && b2 == 0xDF && b3 == 0xA3
        val id3 = b0 == 0x49 && b1 == 0x44 && b2 == 0x33
        val mp4 = String(bytes.copyOf(minOf(bytes.size, 128)), Charsets.ISO_8859_1).contains("ftyp")
        if (ts || flv || ebml || id3 || mp4) return ProbeResult(ProbeVerdict.OK)
        val ct = contentType.orEmpty().lowercase(Locale.ROOT)
        if (ct.startsWith("video/") || ct.startsWith("audio/") ||
            ct.contains("mpegurl") || ct.contains("dash+xml") || ct.contains("octet-stream")) {
            return ProbeResult(ProbeVerdict.OK)
        }
        if (ct.startsWith("text/") || ct.contains("json") || lower.startsWith("{") || lower.startsWith("[")) {
            return ProbeResult(ProbeVerdict.DEAD, "Réponse non vidéo")
        }
        return ProbeResult(ProbeVerdict.OK)
    }

    /** First media/playlist URI declared by an HLS playlist, or null when malformed/empty. */
    fun firstHlsUri(body: String, baseUrl: String): String? = try {
        val base = URI(baseUrl)
        var resolved: String? = null
        for (raw in body.lineSequence()) {
            val line = raw.trim()
            if (line.isEmpty() || line.startsWith("#")) continue
            val uri = base.resolve(line)
            resolved = if (uri.scheme == "http" || uri.scheme == "https") uri.toString() else null
            break
        }
        resolved
    } catch (_: Exception) {
        null
    }
}

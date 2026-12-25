package com.tv.autoiptv.data.remote

import com.tv.autoiptv.data.local.EpgAlias
import com.tv.autoiptv.data.local.Program
import com.tv.autoiptv.data.repository.ChannelDeduplicator
import org.xmlpull.v1.XmlPullParser
import org.xmlpull.v1.XmlPullParserFactory
import java.io.InputStream
import java.io.PushbackInputStream
import java.time.LocalDateTime
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.util.zip.GZIPInputStream
import java.time.format.ResolverStyle
import kotlinx.coroutines.currentCoroutineContext
import kotlinx.coroutines.ensureActive

object XmltvStreamingParser {
    private val datePattern = DateTimeFormatter.ofPattern("uuuuMMddHHmmss").withResolverStyle(ResolverStyle.STRICT)
    fun timestamp(value: String?): Long? = runCatching {
        val parts = value!!.trim().split(Regex("\\s+"))
        require(parts[0].length == 14)
        val offset = if (parts.size > 1) ZoneOffset.of(parts[1]) else ZoneOffset.UTC
        LocalDateTime.parse(parts[0], datePattern).toInstant(offset).toEpochMilli()
    }.getOrNull()
    suspend fun parse(input: InputStream, source: String, generation: String, cutoff: Long, horizon: Long,
                      onAliases: suspend (List<EpgAlias>) -> Unit, onPrograms: suspend (List<Program>) -> Unit): Int {
        val peek = PushbackInputStream(input.buffered(), 2)
        val first = peek.read(); val second = peek.read()
        if (second != -1) peek.unread(second)
        if (first != -1) peek.unread(first)
        val stream = LimitedInput(if (first == 0x1f && second == 0x8b) GZIPInputStream(peek) else peek, 768L * 1024 * 1024)
        val aliases = ArrayList<EpgAlias>(300); val programs = ArrayList<Program>(500)
        var count = 0; var root = false
        stream.use {
            val p = XmlPullParserFactory.newInstance().newPullParser()
            if (p.getFeature(XmlPullParser.FEATURE_PROCESS_DOCDECL)) p.setFeature(XmlPullParser.FEATURE_PROCESS_DOCDECL, false)
            p.setInput(it, null)
            while (p.eventType != XmlPullParser.END_DOCUMENT) {
                currentCoroutineContext().ensureActive()
                if (p.eventType == XmlPullParser.START_TAG) when (p.name) {
                    "tv" -> if (p.depth == 1) root = true
                    "channel" -> {
                        val id = p.getAttributeValue(null, "id").orEmpty()
                        val depth = p.depth
                        if (id.isNotBlank()) {
                            val idNoExt = id.replace(Regex("\\.(?:ca[0-9]*|us[0-9]*|fr[0-9]*|uk[0-9]*|gb[0-9]*)$", RegexOption.IGNORE_CASE), "")
                            val n1 = normalizedName(idNoExt)
                            val n2 = ChannelDeduplicator.canonicalChannelName(idNoExt)
                            if (n1.isNotBlank()) aliases += EpgAlias(source, generation, id, n1)
                            if (n2.isNotBlank() && n2 != n1) aliases += EpgAlias(source, generation, id, n2)
                        }
                        while (p.next() != XmlPullParser.END_DOCUMENT && !(p.eventType == XmlPullParser.END_TAG && p.depth == depth)) {
                            if (p.eventType == XmlPullParser.START_TAG && p.name == "display-name" && p.depth == depth + 1) {
                                val raw = p.nextText()
                                val n1 = normalizedName(raw)
                                val n2 = ChannelDeduplicator.canonicalChannelName(raw)
                                if (id.isNotBlank() && n1.isNotBlank()) aliases += EpgAlias(source, generation, id, n1)
                                if (id.isNotBlank() && n2.isNotBlank() && n2 != n1) aliases += EpgAlias(source, generation, id, n2)
                            }
                        }
                        if (aliases.size >= 300) { onAliases(aliases.toList()); aliases.clear() }
                    }
                    "programme" -> {
                        val id = p.getAttributeValue(null, "channel").orEmpty()
                        val start = timestamp(p.getAttributeValue(null, "start"))
                        val end = timestamp(p.getAttributeValue(null, "stop"))
                        val depth = p.depth
                        var title = ""; var french = false
                        var desc = ""; var frenchDesc = false
                        while (p.next() != XmlPullParser.END_DOCUMENT && !(p.eventType == XmlPullParser.END_TAG && p.depth == depth)) {
                            if (p.eventType == XmlPullParser.START_TAG && p.depth == depth + 1) when (p.name) {
                                "title" -> {
                                    val fr = p.getAttributeValue(null, "lang").orEmpty().startsWith("fr", true)
                                    val t = p.nextText().trim()
                                    if (t.isNotBlank() && (title.isBlank() || (fr && !french))) { title = t; french = fr }
                                }
                                "desc" -> {
                                    val fr = p.getAttributeValue(null, "lang").orEmpty().startsWith("fr", true)
                                    val d = p.nextText().trim().replace(Regex("\\s+"), " ")
                                    if (d.isNotBlank() && (desc.isBlank() || (fr && !frenchDesc))) { desc = d.take(220); frenchDesc = fr }
                                }
                            }
                        }
                        if (id.isNotBlank() && start != null && end != null && start < end && end > cutoff && start < horizon && title.isNotBlank()) {
                            programs += Program(source, generation, id, start, end, title, desc); count++
                            if (programs.size >= 500) { onPrograms(programs.toList()); programs.clear() }
                        }
                    }
                }
                p.next()
            }
        }
        require(root && count > 0) { "Guide XMLTV vide ou invalide" }
        if (aliases.isNotEmpty()) onAliases(aliases)
        if (programs.isNotEmpty()) onPrograms(programs)
        return count
    }
}

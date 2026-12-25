package com.tv.autoiptv.data.remote

import com.tv.autoiptv.data.repository.ChannelDeduplicator
import junit.framework.TestCase
import kotlin.test.Test
import kotlin.test.assertTrue

class M3uParserTest : TestCase() {
    @Test
    fun testParsingSimple() {
        val m3u = """
#EXTM3U
#EXTINF:-1 tvg-id="news.fr" tvg-logo="https://example.com/news.png" group-title="Infos",La Une
http://stream.example.com/news.m3u8
#EXTINF:-1 tvg-id="sport.be" tvg-logo="" group-title="Sports",Sport 24
http://stream.example.com/sport.m3u8
""".trimIndent()
        val channels = M3uParser.parse(m3u.reader(), "http://example.com/")
        assertTrue(channels.isNotEmpty())
    }

    @Test
    fun testDeduplicationByTvId() {
        val m3u = """
#EXTM3U
#EXTINF:-1 tvg-id="news.fr",News 1
http://stream1.com/news.m3u8
#EXTINF:-1 tvg-id="news.fr",News 2
http://stream2.com/news.m3u8
""".trimIndent()
        val channels = ChannelDeduplicator.deduplicateChannels(M3uParser.parse(m3u.reader(), "http://example.com/"))
        assertEquals(1, channels.size)
    }

    @Test
    fun testDeduplicationByTitleNormalization() {
        val m3u = """
#EXTM3U
#EXTINF:-1,La Une HD
http://stream1.com/news.m3u8
#EXTINF:-1,  LA UNE (1080p)
http://stream2.com/news.m3u8
""".trimIndent()
        val channels = ChannelDeduplicator.deduplicateChannels(M3uParser.parse(m3u.reader(), "http://example.com/"))
        assertEquals(1, channels.size)
    }

    @Test
    fun testEmptyPlaylistRejected() {
        val m3u = "#EXTM3U"
        val failed = runCatching { M3uParser.parse(m3u.reader(), "http://example.com/") }.isFailure
        assertTrue(failed)
    }

    @Test
    fun testHandlingMissingLogo() {
        val m3u = """
#EXTM3U
#EXTINF:-1 tvg-id="test" group-title="Test",Chaîne Test
http://stream.example.com/test.m3u8
""".trimIndent()
        val channels = M3uParser.parse(m3u.reader(), "http://example.com/")
        assertEquals(1, channels.size)
    }

    @Test
    fun testHandlingMissingChannelTitle() {
        val m3u = """
#EXTM3U
#EXTINF:-1 tvg-id="test",
http://stream.example.com/test.m3u8
""".trimIndent()
        val failed = runCatching { M3uParser.parse(m3u.reader(), "http://example.com/") }.isFailure
        assertTrue(failed)
    }

    @Test
    fun testUrlNormalization() {
        val m3u = """
#EXTM3U
#EXTINF:-1 tvg-id="test",Test
https://reseau.local:8080/video.m3u8?param=abc&extra=def
""".trimIndent()
        val channels = M3uParser.parse(m3u.reader(), "https://reseau.local/")
        assertEquals(1, channels.size)
    }
}

private fun assertEquals(expected: Int, actual: Int) {
    if (expected != actual) throw AssertionError("Expected $expected, got $actual")
}

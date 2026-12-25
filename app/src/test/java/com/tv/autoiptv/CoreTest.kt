package com.tv.autoiptv

import com.tv.autoiptv.data.local.*
import com.tv.autoiptv.data.remote.*
import com.tv.autoiptv.data.repository.ChannelDeduplicator
import com.tv.autoiptv.data.repository.DefaultSources
import com.tv.autoiptv.data.repository.BackupChannel
import com.tv.autoiptv.data.repository.BackupData
import com.tv.autoiptv.data.repository.decodeBackup
import com.tv.autoiptv.data.repository.encodeBackup
import com.tv.autoiptv.data.repository.searchFold
import com.tv.autoiptv.data.repository.mergePlaylist
import com.tv.autoiptv.data.repository.EpgMatching
import com.tv.autoiptv.data.remote.ProbeResult
import com.tv.autoiptv.data.remote.ProbeVerdict
import com.tv.autoiptv.data.remote.StreamProbeClassifier
import com.tv.autoiptv.player.PlaybackReadiness
import kotlinx.coroutines.runBlocking
import org.junit.Test
import org.junit.Assert.*
import java.io.ByteArrayOutputStream
import java.io.ByteArrayInputStream
import java.time.Instant
import java.util.zip.GZIPOutputStream

class CoreTest {
    private fun playlist(vararg urls: String) = M3uParser.parse(("#EXTM3U\n" + urls.joinToString("\n") {
        "#EXTINF:-1 tvg-id=\"test.ca\" group-title=\"Info, affaires\" tvg-logo=\"https://example.org/logo.png\",Télé Québec HD\n#EXTVLCOPT:http-user-agent=TV Client\n#EXTVLCOPT:http-referrer=https://example.org/\n$it"
    }).reader(), "https://example.org/list.m3u")
    @Test fun parsesHeadersAndRelativeUrl() {
        val c = playlist("live.m3u8").single()
        assertEquals("Télé Québec HD", c.name); assertEquals("Info, affaires", c.category)
        assertEquals("test.ca", c.tvgId); assertEquals("TV Client", c.userAgent)
        assertEquals("https://example.org/live.m3u8", c.url); assertEquals("https://example.org/", c.referrer)
    }
    @Test fun normalizesAccentsAndSuffixes() {
        assertEquals("tele quebec", normalizedName("  Télé Québec  HD  QC "))
        assertEquals("france 2", normalizedName("France 2 FHD FR"))
        assertEquals("radio canada", normalizedName("Radio-Canada"))
    }
    @Test fun duplicateUrlNotRepeated() { assertEquals(1, playlist("a", "a").size) }
    @Test(expected = IllegalArgumentException::class) fun rejectsInvalidPlaylist() { M3uParser.parse("html".reader(), "https://example.org/") }
    @Test fun healthResetAndFavoritePreserved() {
        val old = playlist("a").single().copy(favorite = true, failCount = 4, lastFailedAt = 5)
        val c = mergePlaylist(playlist("b"), listOf(old)).single()
        assertEquals(old.id, c.id); assertTrue(c.favorite); assertEquals(0, c.failCount); assertNull(c.lastFailedAt)
    }
    @Test fun reorderedUrlsPreserveHealth() {
        val old = playlist("a", "b").mapIndexed { i, c -> c.copy(failCount = i + 1, active = i + 1 < 2) }
        val changed = mergePlaylist(playlist("b", "a"), old)
        for (c in changed) assertEquals(old.single { it.url == c.url }, c)
    }
    @Test fun eliminatedChannelStaysRemovedAcrossSync() {
        val old = playlist("a").single().copy(failCount = 2, active = false)
        val changed = mergePlaylist(playlist("a"), listOf(old)).single()
        assertEquals(2, changed.failCount)
        assertFalse(changed.active)
    }
    @Test fun streamProbeClassifiesResponses() {
        assertEquals(ProbeVerdict.DEAD, StreamProbeClassifier.classifyHttpStatus(404)?.verdict)
        assertEquals(ProbeVerdict.UNREACHABLE, StreamProbeClassifier.classifyHttpStatus(503)?.verdict)
        assertEquals(ProbeVerdict.DEAD, StreamProbeClassifier.classifyBytes("<!DOCTYPE html><html><body>Erreur</body></html>".toByteArray(), "text/html").verdict)
        assertEquals(ProbeVerdict.DEAD, StreamProbeClassifier.classifyBytes(ByteArray(0), "video/mp2t").verdict)
        assertEquals(ProbeVerdict.DEAD, StreamProbeClassifier.classifyBytes("{\"error\":\"expired\"}".toByteArray(), "application/json").verdict)
        assertEquals(ProbeVerdict.OK, StreamProbeClassifier.classifyBytes("#EXTM3U\n#EXTINF:-1,x\nhttp://e.org/x.ts\n".toByteArray(), "application/vnd.apple.mpegurl").verdict)
        assertEquals(ProbeVerdict.OK, StreamProbeClassifier.classifyBytes(ByteArray(376) { 0x47 }, "video/mp2t").verdict)
    }
    @Test fun hlsFirstUriResolvesRelativeSegments() {
        assertEquals("https://e.org/live/seg.ts", StreamProbeClassifier.firstHlsUri("#EXTM3U\n#EXTINF:4,\nseg.ts\n", "https://e.org/live/index.m3u8"))
        assertEquals(null, StreamProbeClassifier.firstHlsUri("#EXTM3U\n#EXT-X-ENDLIST\n", "https://e.org/live/index.m3u8"))
    }
    @Test fun exactEpgIdHasPriority() {
        val c = playlist("a").single()
        val aliases = listOf(EpgAlias("FR", "g", "test.ca", "autre"), EpgAlias("CA", "g", "other", "tele quebec"))
        assertEquals("test.ca", EpgMatching(aliases, listOf("CA", "FR")).match(c)?.id)
    }
    @Test fun normalizedFallbackPicksBestMatchEvenWithHdVariants() {
        val c = Channel("1", "CBC News Network (1080p)", "CBCNewsNetwork.ca@SD", "", "News", "https://example.org/a")
        val sd = EpgAlias("CA", "g", "CBC.News.Network.ca2", "cbc news network")
        val hd = EpgAlias("CA", "g", "CBC.News.Network.HD.ca2", "cbc news network")
        assertEquals(hd, EpgMatching(listOf(sd, hd), listOf("CA")).match(c))
    }

    @Test fun infersCountryAndLanguageFromUrlAndTvgId() {
        val qc = M3uParser.parse("#EXTM3U\n#EXTINF:-1 tvg-id=\"ICI.ca@HD\" group-title=\"News\",ICI Télé\nhttps://example.org/1.m3u8".reader(), "https://iptv-org.github.io/iptv/subdivisions/ca-qc.m3u").single()
        assertEquals("Canada", qc.country)
        assertEquals("Français", qc.language)
        val us = M3uParser.parse("#EXTM3U\n#EXTINF:-1 tvg-id=\"CNN.us@SD\" group-title=\"News\",CNN\nhttps://example.org/2.m3u8".reader(), "https://iptv-org.github.io/iptv/countries/us.m3u").single()
        assertEquals("États-Unis", us.country)
        assertEquals("Anglais", us.language)
    }
    @Test fun videoNeedsFirstRenderedFrame() {
        val r = PlaybackReadiness()
        r.playing(true); assertFalse(r.ready)
        r.tracks(true, true); assertTrue(r.awaitingVideo); assertFalse(r.ready)
        r.rendered(); assertTrue(r.ready)
        r.playing(false); assertFalse(r.ready)
        r.playing(true); assertTrue(r.ready)
        r.reset(); assertFalse(r.ready)
    }
    @Test fun audioOnlyDoesNotNeedVideoFrame() {
        val r = PlaybackReadiness()
        r.tracks(true, false); r.playing(true)
        assertTrue(r.ready); assertFalse(r.awaitingVideo)
    }
    @Test fun timestampsAndInvalidDates() {
        assertEquals(Instant.parse("2026-12-20T17:00:00Z").toEpochMilli(), XmltvStreamingParser.timestamp("20261220120000 -0500"))
        assertEquals(Instant.parse("2026-12-20T12:00:00Z").toEpochMilli(), XmltvStreamingParser.timestamp("20261220120000"))
        assertNull(XmltvStreamingParser.timestamp("20260230120000 +0000"))
    }
    @Test fun gzipAndStreamingBatches() = runBlocking {
        val xml = buildString {
            append("<tv><channel id=\"test.ca\"><display-name>Télé Québec HD</display-name></channel>")
            repeat(501) { append("<programme channel=\"test.ca\" start=\"20261220120000 -0500\" stop=\"20261220130000 -0500\"><title lang=\"en\">News</title><title lang=\"fr\">Nouvelles</title><desc lang=\"fr\">Bulletin de nouvelles.</desc></programme>") }
            append("</tv>")
        }
        val compressed = ByteArrayOutputStream().also { out -> GZIPOutputStream(out).use { it.write(xml.toByteArray()) } }.toByteArray()
        val alias = mutableListOf<EpgAlias>(); val batches = mutableListOf<Int>()
        val count = XmltvStreamingParser.parse(ByteArrayInputStream(compressed), "CA", "g", 0, Long.MAX_VALUE,
            { alias += it }, { rows -> assertTrue(rows.all { it.title == "Nouvelles" && it.description == "Bulletin de nouvelles." }); batches += rows.size })
        assertEquals(501, count); assertEquals(listOf(500, 1), batches); assertTrue(alias.any { it.normalized == "tele quebec" })
    }
    @Test(expected = IllegalArgumentException::class) fun rejectsEmptyEpg() { runBlocking {
        XmltvStreamingParser.parse("<tv/>".byteInputStream(), "CA", "g", 0, Long.MAX_VALUE, {}, {})
    } }
    @Test(expected = java.io.IOException::class) fun boundedInput() { LimitedInput("12345".byteInputStream(), 4).readBytes() }

    @Test fun deduplicatesM3uUrlsCanonically() {
        val urls = listOf(
            "https://IPTV-ORG.github.io:443/iptv/countries/ca.m3u",
            "https://iptv-org.github.io/iptv/countries/ca.m3u#top",
            "  https://iptv-org.github.io/iptv/countries/us.m3u  ",
            "https://iptv-org.github.io/iptv/countries/ca.m3u"
        )
        val dedup = ChannelDeduplicator.deduplicateUrls(urls)
        assertEquals(2, dedup.size)
        assertTrue(dedup[1].endsWith("/us.m3u"))
    }

    @Test fun deduplicatesChannelsByUrlTvgIdAndNameKeepingBestQuality() {
        val sd = Channel("1", "CBC News (480p) [Geo-blocked]", "CBCNews.ca", "", "Autres", "http://example.org/sd.m3u8")
        val fhd = Channel("2", "CBC News (1080p)", "cbcnews.ca", "https://logo.png", "News", "https://example.org/hd.m3u8")
        val sameUrl = Channel("3", "CBC News Mirror", "", "", "News", "https://EXAMPLE.ORG:443/hd.m3u8")
        val nameDup = Channel("4", "CBC News HD CA", "", "", "News", "https://example.org/other.m3u8")
        val result = ChannelDeduplicator.deduplicateChannels(listOf(sd, fhd, sameUrl, nameDup))
        assertEquals(1, result.size)
        assertEquals("https://example.org/hd.m3u8", result.single().url)
        assertEquals("https://logo.png", result.single().logo)
        assertEquals("News", result.single().category)
    }

    @Test fun searchFoldsAccentsAndCase() {
        assertEquals("tele quebec", searchFold("  Télé Québec  "))
        assertTrue(searchFold("Émission spéciale d'été").contains(searchFold("emission speciale")))
    }
    @Test fun backupRoundTripPreservesSettingsFavoritesAndHealth() {
        val data = BackupData(
            m3uUrls = listOf("https://example.org/list.m3u"),
            epgUrls = listOf("https://example.org/guide.xml"),
            hideOffline = false,
            previewMuted = true,
            previewVolume = 35,
            channels = listOf(
                BackupChannel("id-1", "https://example.org/live.m3u8", favorite = true, failCount = 3, lastFailedAt = 1_700_000_000_123L),
                BackupChannel("id-2", "https://example.org/other.m3u8", favorite = false, failCount = 0, lastFailedAt = null)
            )
        )
        val restored = decodeBackup(encodeBackup(data))
        assertEquals(data, restored)
        try {
            decodeBackup("not a backup")
            fail("A invalid backup must be rejected")
        } catch (_: IllegalArgumentException) { }
    }
    @Test fun healthBackoffGrowsAndCaps() {
        assertEquals(HEALTH_RETRY_BASE_MS, healthRetryDelayMs(2))
        assertEquals(2 * HEALTH_RETRY_BASE_MS, healthRetryDelayMs(3))
        assertEquals(HEALTH_RETRY_MAX_MS, healthRetryDelayMs(20))
        val dead = playlist("a").single().copy(active = false, failCount = 2, lastFailedAt = 1_000L)
        assertFalse(healthRecheckDue(dead, 1_000L + HEALTH_RETRY_BASE_MS - 1))
        assertTrue(healthRecheckDue(dead, 1_000L + HEALTH_RETRY_BASE_MS))
        val active = dead.copy(active = true)
        assertFalse(healthRecheckDue(active, 1_000L + HEALTH_RETRY_BASE_MS * 3))
    }
    @Test fun defaultSourcesContainAllPromptUrlsAndEpg() {
        assertEquals(314, DefaultSources.m3uUrls.size)
        assertEquals(314, ChannelDeduplicator.deduplicateUrls(DefaultSources.m3uUrls).size)
        assertTrue(DefaultSources.m3uUrls.contains("https://iptv-org.github.io/iptv/languages/eng.m3u"))
        assertTrue(DefaultSources.m3uUrls.contains("https://iptv-org.github.io/iptv/countries/ca.m3u"))
        assertTrue(DefaultSources.m3uUrls.contains("https://iptv-org.github.io/iptv/countries/us.m3u"))
        assertTrue(DefaultSources.epgUrls.size >= 4)
    }
}

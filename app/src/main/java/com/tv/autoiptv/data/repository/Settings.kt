package com.tv.autoiptv.data.repository

import android.content.Context
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow
import okhttp3.HttpUrl.Companion.toHttpUrlOrNull

data class Preferences(
    val m3uUrls: List<String> = DefaultSources.m3uUrls,
    val epgUrls: List<String> = DefaultSources.epgUrls,
    val hideOffline: Boolean = true,
    val previewMuted: Boolean = false,
    val previewVolume: Int = 50,
    val timeZone: String = "America/Toronto",
    val language: String = "auto"
) {
    val cleanM3uUrls: List<String> get() = ChannelDeduplicator.deduplicateUrls(m3uUrls)
    val cleanEpgUrls: List<String> get() = ChannelDeduplicator.deduplicateUrls(epgUrls)
}

class Settings(context: Context) {
    private val prefs = context.getSharedPreferences("autoiptv", Context.MODE_PRIVATE)

    private fun loadList(key: String, defaults: List<String>): List<String> {
        val raw = prefs.getString(key, null) ?: return defaults
        return ChannelDeduplicator.deduplicateUrls(raw.lines())
    }

    private val mutable = MutableStateFlow(
        Preferences(
            m3uUrls = loadList("m3uUrls", DefaultSources.m3uUrls),
            epgUrls = loadList("epgUrls", DefaultSources.epgUrls),
            hideOffline = prefs.getBoolean("hideOffline", true),
            previewMuted = prefs.getBoolean("previewMuted", false),
            previewVolume = prefs.getInt("previewVolume", 50).coerceIn(0, 100),
            timeZone = prefs.getString("timeZone", "America/Toronto") ?: "America/Toronto",
            language = prefs.getString("language", "auto") ?: "auto"
        )
    )
    val values = mutable.asStateFlow()

    fun isValidUrl(url: String?): Boolean {
        if (url.isNullOrBlank()) return false
        val parsed = url.trim().toHttpUrlOrNull() ?: return false
        return parsed.scheme == "http" || parsed.scheme == "https"
    }

    fun save(value: Preferences) {
        val cleanM3u = value.cleanM3uUrls
        val cleanEpg = value.cleanEpgUrls
        require(cleanM3u.isNotEmpty()) { "Au moins une URL M3U est requise" }
        for (url in cleanM3u) {
            require(isValidUrl(url)) { "URL M3U invalide : $url" }
        }
        for (url in cleanEpg) {
            require(isValidUrl(url)) { "URL EPG invalide : $url" }
        }
        val normalized = value.copy(
            m3uUrls = cleanM3u,
            epgUrls = cleanEpg,
            previewVolume = value.previewVolume.coerceIn(0, 100),
            timeZone = value.timeZone.ifBlank { "auto" },
            language = value.language.ifBlank { "auto" }
        )
        prefs.edit()
            .putString("m3uUrls", cleanM3u.joinToString("\n"))
            .putString("epgUrls", cleanEpg.joinToString("\n"))
            .putBoolean("hideOffline", normalized.hideOffline)
            .putBoolean("previewMuted", normalized.previewMuted)
            .putInt("previewVolume", normalized.previewVolume)
            .putString("timeZone", normalized.timeZone)
            .putString("language", normalized.language)
            .apply()
        mutable.value = normalized
    }
}

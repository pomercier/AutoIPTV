package com.tv.autoiptv.data.repository

import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.remote.normalizedName
import java.net.URI
import java.util.Locale

/**
 * Mécanismes de détection et d'élimination de tous types de doublons :
 * 1. Doublons d'URLs de sources M3U (normalisation canonique d'URL).
 * 2. Doublons de chaînes par URL de flux canonique identique.
 * 3. Doublons de chaînes par identifiant EPG (tvg-id) identique (insensible à la casse).
 * 4. Doublons de chaînes par nom normalisé (après retrait des balises de qualité, région, [Geo-blocked], etc.).
 *
 * Lorsqu'un doublon est détecté, la meilleure variante est conservée (qualité, HTTPS, métadonnées)
 * et enrichie des champs manquants (tvgId, logo, catégorie, en-têtes) issus du doublon.
 */
object ChannelDeduplicator {

    private val bracketTags = Regex("""\[[^\]]*]|\([^)]*\)""")
    private val qualityTags = Regex("""\b(?:2160p|4k|uhd|1080p|fhd|720p|hd|576p|480p|360p|sd)\b""", RegexOption.IGNORE_CASE)
    private val extraSuffixes = Regex("""(?:^|\s+)(?:hd|fhd|uhd|4k|sd|1080p|720p|480p|ca|us|usa|fr|qc|uk|en|tv)(?:\s+(?:hd|fhd|uhd|4k|sd|1080p|720p|480p|ca|us|usa|fr|qc|uk|en|tv))*$""")

    /** Normalise une URL pour détecter les doublons (schéma/hôte en minuscules, ports par défaut et fragment retirés). */
    fun canonicalUrl(raw: String): String {
        val trimmed = raw.trim()
        if (trimmed.isEmpty()) return ""
        return runCatching {
            val uri = URI(trimmed)
            val scheme = uri.scheme?.lowercase(Locale.ROOT) ?: return trimmed
            val host = uri.host?.lowercase(Locale.ROOT) ?: return trimmed
            val port = when {
                scheme == "http" && uri.port == 80 -> -1
                scheme == "https" && uri.port == 443 -> -1
                else -> uri.port
            }
            val path = uri.rawPath.orEmpty().let { if (it == "/") "" else it }
            val query = uri.rawQuery?.let { "?$it" }.orEmpty()
            val portPart = if (port > 0) ":$port" else ""
            "$scheme://$host$portPart$path$query"
        }.getOrElse { trimmed }
    }

    /** Déduplique une liste d'URLs (M3U ou EPG) en conservant l'ordre initial. */
    fun deduplicateUrls(urls: List<String>): List<String> {
        val seen = LinkedHashSet<String>()
        val result = mutableListOf<String>()
        for (raw in urls) {
            val trimmed = raw.trim()
            if (trimmed.isEmpty()) continue
            val key = canonicalUrl(trimmed)
            if (seen.add(key)) result += trimmed
        }
        return result
    }

    /** Nom canonique d'une chaîne pour détecter les doublons multi-playlists. */
    fun canonicalChannelName(name: String): String {
        val stripped = bracketTags.replace(name, " ")
        val base = normalizedName(stripped)
        return extraSuffixes.replace(base, "").trim().replace(Regex("\\s+"), " ")
    }

    /** Score de qualité/fiabilité pour choisir la meilleure entrée entre deux doublons. */
    fun qualityScore(channel: Channel): Int {
        var score = 0
        val lower = channel.name.lowercase(Locale.ROOT)
        score += when {
            lower.contains("2160p") || lower.contains("4k") || lower.contains("uhd") -> 40
            lower.contains("1080p") || lower.contains("fhd") -> 30
            lower.contains("720p") || Regex("""\bhd\b""").containsMatchIn(lower) -> 20
            lower.contains("480p") || lower.contains("360p") || Regex("""\bsd\b""").containsMatchIn(lower) -> 5
            else -> 15
        }
        if (channel.url.startsWith("https://", ignoreCase = true)) score += 10
        if (channel.tvgId.isNotBlank()) score += 8
        if (channel.logo.isNotBlank()) score += 5
        if (channel.category.isNotBlank() && channel.category != "Autres") score += 3
        if (lower.contains("geo-blocked")) score -= 25
        if (lower.contains("not 24/7")) score -= 15
        return score
    }

    private fun mergePair(a: Channel, b: Channel): Channel {
        val (primary, secondary) = if (qualityScore(a) >= qualityScore(b)) a to b else b to a
        return primary.copy(
            tvgId = primary.tvgId.ifBlank { secondary.tvgId },
            logo = primary.logo.ifBlank { secondary.logo },
            category = if (primary.category.isBlank() || primary.category == "Autres") secondary.category.ifBlank { primary.category } else primary.category,
            country = if (primary.country.isBlank() || primary.country == "Autres") secondary.country.ifBlank { primary.country } else primary.country,
            language = if (primary.language.isBlank() || primary.language == "Autres") secondary.language.ifBlank { primary.language } else primary.language,
            userAgent = primary.userAgent.ifBlank { secondary.userAgent },
            referrer = primary.referrer.ifBlank { secondary.referrer },
            mimeType = primary.mimeType.ifBlank { secondary.mimeType }
        )
    }

    /** Élimine tous les types de doublons de chaînes (URL canonique, tvg-id, nom normalisé). */
    fun deduplicateChannels(channels: List<Channel>): List<Channel> {
        if (channels.size <= 1) return channels

        // Passe 1 : déduplication par URL de flux canonique
        val byUrl = LinkedHashMap<String, Channel>(channels.size)
        for (ch in channels) {
            val urlKey = canonicalUrl(ch.url)
            val existing = byUrl[urlKey]
            byUrl[urlKey] = if (existing == null) ch else mergePair(existing, ch)
        }

        // Passe 2 : déduplication par tvg-id (insensible à la casse)
        val afterTvg = mutableListOf<Channel>()
        val tvgIndex = HashMap<String, Int>()
        for (ch in byUrl.values) {
            val tvgKey = ch.tvgId.trim().lowercase(Locale.ROOT)
            if (tvgKey.isEmpty()) {
                afterTvg += ch
            } else {
                val idx = tvgIndex[tvgKey]
                if (idx == null) {
                    tvgIndex[tvgKey] = afterTvg.size
                    afterTvg += ch
                } else {
                    afterTvg[idx] = mergePair(afterTvg[idx], ch)
                }
            }
        }

        // Passe 3 : déduplication par nom canonique normalisé
        val finalList = mutableListOf<Channel>()
        val nameIndex = HashMap<String, Int>()
        for (ch in afterTvg) {
            val nameKey = canonicalChannelName(ch.name)
            if (nameKey.isEmpty()) {
                finalList += ch
            } else {
                val idx = nameIndex[nameKey]
                if (idx == null) {
                    nameIndex[nameKey] = finalList.size
                    finalList += ch
                } else {
                    finalList[idx] = mergePair(finalList[idx], ch)
                }
            }
        }

        return finalList
    }
}

package com.tv.autoiptv.data.remote

import com.tv.autoiptv.data.local.Channel
import java.io.Reader
import java.net.URI
import java.security.MessageDigest
import java.text.Normalizer
import java.util.Locale

fun normalizedName(value: String): String {
    val clean = Normalizer.normalize(value, Normalizer.Form.NFD).replace(Regex("\\p{M}+"), "")
        .lowercase(Locale.ROOT).replace(Regex("[^\\p{L}\\p{N}]+"), " ").trim()
    return clean.replace(Regex("(?:^|\\s+)(?:hd|fhd|uhd|4k|ca|fr|qc)(?:\\s+(?:hd|fhd|uhd|4k|ca|fr|qc))*$"), "").trim()
        .replace(Regex("\\s+"), " ")
}
object M3uParser {
    private val attr = Regex("""([\w-]+)\s*=\s*(?:"([^"]*)"|([^\s,]+))""")

    private val countryNames = mapOf(
        "ca" to "Canada", "us" to "États-Unis", "fr" to "France", "uk" to "Royaume-Uni",
        "gb" to "Royaume-Uni", "be" to "Belgique", "ch" to "Suisse", "de" to "Allemagne",
        "es" to "Espagne", "it" to "Italie", "au" to "Australie", "nz" to "Nouvelle-Zélande",
        "ie" to "Irlande", "mx" to "Mexique", "br" to "Brésil", "jp" to "Japon",
        "in" to "Inde", "ma" to "Maroc", "dz" to "Algérie", "tn" to "Tunisie",
        "lu" to "Luxembourg", "mc" to "Monaco", "ht" to "Haïti", "sn" to "Sénégal",
        "ci" to "Côte d'Ivoire", "cm" to "Cameroun", "cd" to "RD Congo"
    )

    private val languageNames = mapOf(
        "fra" to "Français", "fre" to "Français", "fr" to "Français", "french" to "Français", "français" to "Français",
        "eng" to "Anglais", "en" to "Anglais", "english" to "Anglais", "anglais" to "Anglais",
        "spa" to "Espagnol", "es" to "Espagnol", "spanish" to "Espagnol",
        "deu" to "Allemand", "ger" to "Allemand", "de" to "Allemand", "german" to "Allemand",
        "ita" to "Italien", "it" to "Italien", "italian" to "Italien",
        "por" to "Portugais", "pt" to "Portugais", "portuguese" to "Portugais",
        "ara" to "Arabe", "ar" to "Arabe", "arabic" to "Arabe"
    )

    private val quebecCityCodes = setOf("camtr", "caque", "carim", "casag", "casbr", "catrr")

    fun inferCountry(attrCountry: String, tvgId: String, baseUrl: String): String {
        val cleanAttr = attrCountry.trim().substringBefore(';').substringBefore(',').trim()
        if (cleanAttr.isNotBlank()) {
            return countryNames[cleanAttr.lowercase(Locale.ROOT)] ?: cleanAttr
        }
        val idBase = tvgId.substringBefore('@').lowercase(Locale.ROOT)
        val dotCode = idBase.substringAfterLast('.', "")
        if (dotCode in countryNames) return countryNames.getValue(dotCode)

        val lowerUrl = baseUrl.lowercase(Locale.ROOT)
        Regex("""/countries/([a-z]{2})\.m3u""").find(lowerUrl)?.groupValues?.get(1)?.let { code ->
            return countryNames[code] ?: code.uppercase(Locale.ROOT)
        }
        Regex("""/subdivisions/([a-z]{2})-[a-z0-9]+\.m3u""").find(lowerUrl)?.groupValues?.get(1)?.let { code ->
            return countryNames[code] ?: code.uppercase(Locale.ROOT)
        }
        Regex("""/cities/([a-z]{2})[a-z0-9]+\.m3u""").find(lowerUrl)?.groupValues?.get(1)?.let { code ->
            return countryNames[code] ?: code.uppercase(Locale.ROOT)
        }
        return "Autres"
    }

    fun inferLanguage(attrLanguage: String, country: String, baseUrl: String, name: String): String {
        val cleanAttr = attrLanguage.trim().substringBefore(';').substringBefore(',').trim()
        if (cleanAttr.isNotBlank()) {
            return languageNames[cleanAttr.lowercase(Locale.ROOT)] ?: cleanAttr
        }
        val lowerUrl = baseUrl.lowercase(Locale.ROOT)
        Regex("""/languages/([a-z]{2,3})\.m3u""").find(lowerUrl)?.groupValues?.get(1)?.let { code ->
            return languageNames[code] ?: code.uppercase(Locale.ROOT)
        }
        if (lowerUrl.contains("/subdivisions/ca-qc.m3u") || quebecCityCodes.any { lowerUrl.contains("/cities/$it.m3u") }) {
            return "Français"
        }
        val lowerName = name.lowercase(Locale.ROOT)
        if (lowerName.contains("québec") || lowerName.contains("quebec") || lowerName.contains("radio-canada") ||
            lowerName.contains("tva ") || lowerName.contains("noovo") || lowerName.contains("ici ")) {
            return "Français"
        }
        return when (country) {
            "France", "Belgique", "Suisse", "Luxembourg", "Monaco", "Haïti" -> "Français"
            "États-Unis", "Royaume-Uni", "Australie", "Nouvelle-Zélande", "Irlande", "Canada" -> "Anglais"
            else -> "Autres"
        }
    }

    fun parse(reader: Reader, baseUrl: String): List<Channel> {
        val result = mutableListOf<Channel>()
        val occurrences = mutableMapOf<String, Int>()
        val seen = mutableSetOf<Pair<String, String>>()
        var fields: Map<String, String>? = null
        var name = ""; var ua = ""; var ref = ""; var mime = ""
        var header = false
        reader.buffered().useLines { lines ->
            lines.forEach { raw ->
                val line = raw.trim().removePrefix("\uFEFF")
                when {
                    line.startsWith("#EXTM3U") -> header = true
                    line.startsWith("#EXTINF:", true) -> {
                        var quoted = false
                        val comma = line.indexOfFirst { c -> if (c == '"') quoted = !quoted; c == ',' && !quoted }
                        val info = if (comma >= 0) line.substring(0, comma) else line
                        fields = attr.findAll(info).associate { it.groupValues[1].lowercase(Locale.ROOT) to (it.groups[2]?.value ?: it.groupValues[3]) }
                        name = if (comma >= 0) line.substring(comma + 1).trim() else ""
                        ua = ""; ref = ""; mime = ""
                    }
                    line.startsWith("#EXTVLCOPT:", true) -> {
                        val key = line.substringAfter(':').substringBefore('=').lowercase(Locale.ROOT)
                        val value = line.substringAfter('=', "").trim()
                        if (value.all { it.code in 32..126 || it == '\t' }) when (key) {
                            "http-user-agent" -> ua = value
                            "http-referrer", "http-referer" -> ref = value
                        }
                    }
                    line.startsWith("#KODIPROP:", true) && line.contains("manifest_type=") -> {
                        mime = when (line.substringAfter("manifest_type=").trim()) { "hls" -> "application/x-mpegURL"; "mpd" -> "application/dash+xml"; else -> "" }
                    }
                    line.isNotEmpty() && !line.startsWith("#") && fields != null -> {
                        val f = fields!!; fields = null
                        val url = runCatching { URI(baseUrl).resolve(line).toString() }.getOrNull() ?: return@forEach
                        if (!url.startsWith("https://", true) && !url.startsWith("http://", true)) return@forEach
                        val title = name.ifBlank { f["tvg-name"].orEmpty() }.ifBlank { return@forEach }
                        val tvgId = f["tvg-id"].orEmpty()
                        val category = f["group-title"].orEmpty().substringBefore(';').trim().ifBlank { "Autres" }
                        val country = inferCountry(f["tvg-country"].orEmpty(), tvgId, baseUrl)
                        val language = inferLanguage(f["tvg-language"].orEmpty(), country, baseUrl, title)
                        val key = listOf(tvgId, title, category).joinToString("\u0000")
                        if (!seen.add(key to url)) return@forEach
                        val n = occurrences.getOrDefault(key, 0); occurrences[key] = n + 1
                        val id = MessageDigest.getInstance("SHA-256").digest("$key\u0000$n".toByteArray()).joinToString("") { "%02x".format(it) }
                        result += Channel(id, title, tvgId, f["tvg-logo"].orEmpty(), category, url, ua, ref, mime, country = country, language = language)
                    }
                }
            }
        }
        require(header && result.isNotEmpty()) { "Playlist M3U vide ou invalide" }
        return result
    }
}

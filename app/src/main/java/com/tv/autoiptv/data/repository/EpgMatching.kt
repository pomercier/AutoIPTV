package com.tv.autoiptv.data.repository

import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.EpgAlias
import com.tv.autoiptv.data.remote.normalizedName
import java.util.Locale

class EpgMatching(aliases: List<EpgAlias>, private val priority: List<String>) {
    private val suffixRegex = Regex("""\.(?:ca[0-9]*|us[0-9]*|fr[0-9]*|uk[0-9]*|gb[0-9]*)$""", RegexOption.IGNORE_CASE)

    private val byId = aliases.groupBy { it.id.lowercase(Locale.ROOT) }
    private val byBaseId = aliases.groupBy { stripId(it.id) }
    private val byName = aliases.filter { it.normalized.isNotBlank() }.groupBy { it.normalized }

    private fun stripId(id: String): String {
        val beforeAt = id.substringBefore('@').trim().lowercase(Locale.ROOT)
        return suffixRegex.replace(beforeAt, "")
            .replace(Regex("""(?:^|[.\s_-])(?:hd|sd|fhd|uhd|4k)(?=$|[.\s_-])"""), "")
            .replace(Regex("[^a-z0-9]+"), "")
    }

    private fun best(rows: List<EpgAlias>): EpgAlias? {
        if (rows.isEmpty()) return null
        val distinct = rows.distinctBy { it.source to it.id }
        return distinct.minWithOrNull(
            compareBy<EpgAlias> { priority.indexOf(it.source).let { i -> if (i < 0) Int.MAX_VALUE else i } }
                .thenBy { !it.id.contains("hd", ignoreCase = true) }
                .thenBy { it.id.length }
                .thenBy { it.id }
        )
    }

    fun match(channel: Channel): EpgAlias? {
        if (channel.tvgId.isNotBlank()) {
            best(byId[channel.tvgId.lowercase(Locale.ROOT)].orEmpty())?.let { return it }
            val stripped = stripId(channel.tvgId)
            if (stripped.length >= 3) {
                best(byBaseId[stripped].orEmpty())?.let { return it }
            }
        }
        val norm = normalizedName(channel.name)
        if (norm.isNotBlank()) {
            best(byName[norm].orEmpty())?.let { return it }
        }
        val canonical = ChannelDeduplicator.canonicalChannelName(channel.name)
        if (canonical.isNotBlank() && canonical != norm) {
            best(byName[canonical].orEmpty())?.let { return it }
        }
        return null
    }
}

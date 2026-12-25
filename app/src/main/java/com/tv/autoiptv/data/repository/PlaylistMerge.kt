package com.tv.autoiptv.data.repository

import com.tv.autoiptv.data.local.Channel
import java.security.MessageDigest

/** First match unchanged URLs, then logical channel slots so a reorder never swaps health. */
fun mergePlaylist(fresh: List<Channel>, previous: List<Channel>): List<Channel> {
    fun identity(c: Channel) = Triple(c.tvgId, c.name, c.category)
    val oldGroups = previous.groupBy(::identity)
    val occupied = previous.mapTo(mutableSetOf()) { it.id }
    val result = mutableListOf<Channel>()
    for ((key, rows) in fresh.groupBy(::identity)) {
        val old = oldGroups[key].orEmpty().sortedByDescending { it.active }.toMutableList()
        val assigned = mutableMapOf<String, Channel>()
        for (row in rows) {
            val match = old.firstOrNull { it.url == row.url } ?: continue
            assigned[row.id] = match; old.remove(match)
        }
        for (row in rows) {
            val match = assigned[row.id] ?: (old.firstOrNull { it.id == row.id } ?: old.firstOrNull())?.also { old.remove(it) }
            if (match != null) {
                val same = match.url == row.url
                val count = if (same) match.failCount else 0
                result += row.copy(id = match.id, favorite = match.favorite, failCount = count,
                    lastFailedAt = if (same) match.lastFailedAt else null, active = count < 2)
            } else {
                var id = row.id
                var suffix = 0
                while (!occupied.add(id)) {
                    id = MessageDigest.getInstance("SHA-256").digest("${row.id}|${row.url}|${suffix++}".toByteArray()).joinToString("") { "%02x".format(it) }
                }
                result += row.copy(id = id)
            }
        }
    }
    return result
}

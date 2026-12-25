package com.tv.autoiptv.data.repository

import java.util.Base64

data class BackupChannel(
    val id: String,
    val url: String,
    val favorite: Boolean,
    val failCount: Int,
    val lastFailedAt: Long?
)

data class BackupData(
    val m3uUrls: List<String>,
    val epgUrls: List<String>,
    val hideOffline: Boolean,
    val previewMuted: Boolean,
    val previewVolume: Int,
    val timeZone: String = "America/Toronto",
    val language: String = "auto",
    val channels: List<BackupChannel>
)

private const val BACKUP_HEADER = "AUTOIPTV-BACKUP\t1"
private val encoder = Base64.getUrlEncoder().withoutPadding()
private val decoder = Base64.getUrlDecoder()

private fun encodeField(value: String): String = encoder.encodeToString(value.toByteArray(Charsets.UTF_8))
private fun decodeField(value: String): String = String(decoder.decode(value), Charsets.UTF_8)

/** Text format shared with the PC version (UTF-8, tab-separated, Base64URL fields). */
fun encodeBackup(data: BackupData): String = buildString {
    appendLine(BACKUP_HEADER)
    appendLine("setting\tm3uUrls\t${encodeField(data.m3uUrls.joinToString("\n"))}")
    appendLine("setting\tepgUrls\t${encodeField(data.epgUrls.joinToString("\n"))}")
    appendLine("setting\thideOffline\t${if (data.hideOffline) 1 else 0}")
    appendLine("setting\tpreviewMuted\t${if (data.previewMuted) 1 else 0}")
    appendLine("setting\tpreviewVolume\t${data.previewVolume.coerceIn(0, 100)}")
    appendLine("setting\ttimeZone\t${encodeField(data.timeZone.ifBlank { "auto" })}")
    appendLine("setting\tlanguage\t${encodeField(data.language.ifBlank { "auto" })}")
    for (c in data.channels) {
        appendLine(
            "channel\t${encodeField(c.id)}\t${encodeField(c.url)}\t${if (c.favorite) 1 else 0}\t" +
                "${c.failCount.coerceIn(0, 60)}\t${c.lastFailedAt ?: 0}"
        )
    }
}

fun decodeBackup(text: String): BackupData {
    val lines = text.lineSequence().map { it.trimEnd('\r') }.filter { it.isNotEmpty() }.toList()
    require(lines.isNotEmpty() && lines.first() == BACKUP_HEADER) { "Format de sauvegarde non reconnu" }
    var m3u = DefaultSources.m3uUrls
    var epg = DefaultSources.epgUrls
    var hide = true
    var muted = false
    var volume = 50
    var timeZone = "auto"
    var language = "auto"
    val channels = mutableListOf<BackupChannel>()
    for (line in lines.drop(1)) {
        val parts = line.split('\t')
        when (parts[0]) {
            "setting" -> {
                require(parts.size >= 3) { "Ligne de paramètre invalide" }
                when (parts[1]) {
                    "m3uUrls" -> m3u = ChannelDeduplicator.deduplicateUrls(decodeField(parts[2]).lines())
                    "epgUrls" -> epg = ChannelDeduplicator.deduplicateUrls(decodeField(parts[2]).lines())
                    "hideOffline" -> hide = parts[2] == "1"
                    "previewMuted" -> muted = parts[2] == "1"
                    "previewVolume" -> volume = parts[2].toIntOrNull()?.coerceIn(0, 100) ?: 50
                    "timeZone" -> timeZone = decodeField(parts[2]).ifBlank { "auto" }
                    "language" -> language = decodeField(parts[2]).ifBlank { "auto" }
                }
            }
            "channel" -> {
                require(parts.size >= 6) { "Ligne de chaîne invalide" }
                val count = parts[4].toIntOrNull()?.coerceIn(0, 60) ?: 0
                val failedAt = parts[5].toLongOrNull()?.takeIf { it > 0 }
                channels += BackupChannel(decodeField(parts[1]), decodeField(parts[2]), parts[3] == "1", count, failedAt)
            }
            else -> throw IllegalArgumentException("Ligne de sauvegarde inconnue")
        }
    }
    require(m3u.isNotEmpty()) { "La sauvegarde ne contient aucune source M3U" }
    return BackupData(m3u, epg, hide, muted, volume, timeZone, language, channels)
}

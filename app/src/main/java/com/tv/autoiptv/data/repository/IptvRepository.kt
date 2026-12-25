package com.tv.autoiptv.data.repository

import androidx.room.withTransaction
import com.tv.autoiptv.data.local.*
import com.tv.autoiptv.data.remote.*
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.NonCancellable
import kotlinx.coroutines.async
import kotlinx.coroutines.awaitAll
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.withContext
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.Semaphore
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.sync.withPermit
import java.io.IOException
import java.util.UUID
import java.util.concurrent.atomic.AtomicInteger

class IptvRepository(val db: IptvDatabase, val settings: Settings) {
    val dao = db.dao()
    private val merge = Mutex()
    private val m3uLock = Mutex()
    private val epgLock = Mutex()
    private val healthLock = Mutex()
    private val hour = 3_600_000L
    private val healthInterval = 6 * hour
    private val streamChecker = StreamHealthChecker(dao)

    suspend fun syncM3u() = withContext(Dispatchers.IO) {
        m3uLock.withLock {
            val urls = settings.values.value.cleanM3uUrls
            if (urls.isEmpty()) throw IOException("Aucune URL M3U configurée")
            try {
                val semaphore = Semaphore(8)
                val results = coroutineScope {
                    urls.map { url ->
                        async(Dispatchers.IO) {
                            semaphore.withPermit {
                                runCatching {
                                    Network.syncClient.newCall(Network.request(url)).execute().use { response ->
                                        if (!response.isSuccessful) throw IOException("Playlist HTTP ${response.code}")
                                        val body = response.body ?: throw IOException("Playlist absente")
                                        M3uParser.parse(
                                            LimitedInput(body.byteStream(), 32L * 1024 * 1024).reader(Charsets.UTF_8),
                                            response.request.url.toString()
                                        )
                                    }
                                }
                            }
                        }
                    }.awaitAll()
                }
                val combined = mutableListOf<Channel>()
                var failures = 0
                for (r in results) {
                    r.onSuccess { combined += it }.onFailure { failures++ }
                }
                if (combined.isEmpty()) {
                    throw IOException("Impossible de charger les playlists M3U ($failures/${urls.size} en échec)")
                }
                val fresh = ChannelDeduplicator.deduplicateChannels(combined)
                merge.withLock {
                    db.withTransaction {
                        check(settings.values.value.cleanM3uUrls == urls) { "URLs de playlist modifiées" }
                        val previous = dao.allChannels()
                        val merged = mergePlaylist(fresh, previous)
                        val keptIds = merged.mapTo(mutableSetOf()) { it.id }
                        val staleIds = previous.mapNotNull { if (it.id !in keptIds) it.id else null }
                        dao.deactivateChannels()
                        dao.putChannels(merged)
                        staleIds.chunked(500).forEach { dao.clearHealth(it) }
                        dao.clearCategories()
                        dao.putCategories(fresh.map { Category(it.category) }.distinct())
                        linkChannels()
                        val note = if (failures > 0) "$failures/${urls.size} source(s) M3U ignorée(s)" else null
                        dao.putStatus(SyncStatus("M3U", System.currentTimeMillis(), note))
                    }
                }
            } catch (e: CancellationException) { throw e }
            catch (e: Exception) { recordError("M3U", e); throw e }
        }
    }

    suspend fun syncEpg() = withContext(Dispatchers.IO) {
        epgLock.withLock {
            val urls = settings.values.value.cleanEpgUrls
            val failures = AtomicInteger(0)
            val semaphore = Semaphore(3)
            coroutineScope {
                urls.map { source ->
                    async(Dispatchers.IO) {
                        semaphore.withPermit {
                            val generation = UUID.randomUUID().toString()
                            val type = "EPG:$source"
                            try {
                                val now = System.currentTimeMillis()
                                Network.syncClient.newCall(Network.request(source)).execute().use { response ->
                                    if (!response.isSuccessful) throw IOException("Guide HTTP ${response.code}")
                                    val body = response.body ?: throw IOException("Guide absent")
                                    XmltvStreamingParser.parse(LimitedInput(body.byteStream(), 128L * 1024 * 1024),
                                        source, generation, now - 6 * hour, now + 48 * hour,
                                        { dao.putAliases(it) }, { dao.putPrograms(it) })
                                }
                                merge.withLock {
                                    db.withTransaction {
                                        check(source in settings.values.value.cleanEpgUrls) { "URL EPG modifiée" }
                                        dao.putFeed(EpgFeed(source, generation))
                                        dao.prunePrograms(source, generation)
                                        dao.pruneAliases(source, generation)
                                        linkChannels()
                                        dao.putStatus(SyncStatus(type, System.currentTimeMillis()))
                                    }
                                }
                            } catch (e: CancellationException) {
                                withContext(NonCancellable) { discard(source, generation) }; throw e
                            } catch (e: Exception) {
                                discard(source, generation); recordError(type, e); failures.incrementAndGet()
                            }
                        }
                    }
                }.awaitAll()
            }
            merge.withLock {
                db.withTransaction {
                    val configured = settings.values.value.cleanEpgUrls
                    // Conserve l'ancien guide tant qu'aucune nouvelle source n'a réussi.
                    if (configured.isEmpty() || dao.feeds().any { it.source in configured }) {
                        dao.feeds().filter { it.source !in configured }.forEach {
                            dao.deleteFeed(it.source); dao.prunePrograms(it.source, ""); dao.pruneAliases(it.source, "")
                        }
                    }
                    dao.purge(System.currentTimeMillis() - 6 * hour)
                    linkChannels()
                }
            }
            if (urls.isNotEmpty() && failures.get() == urls.size) throw IOException("Toutes les sources EPG sont indisponibles")
        }
    }
    /** Periodic automatic validation of active stream URLs; dead ones are removed from the guide. */
    suspend fun checkStreamsIfDue() {
        healthLock.withLock {
            val last = dao.status("HEALTH")?.lastSuccess ?: 0L
            if (System.currentTimeMillis() - last < healthInterval) return
            runHealthCheck()
        }
    }

    suspend fun checkStreams() = withContext(Dispatchers.IO) {
        healthLock.withLock { runHealthCheck() }
    }

    private suspend fun runHealthCheck() {
        try {
            val summary = streamChecker.checkChannels()
            if (summary.aborted) {
                recordError("HEALTH", IOException("Réseau indisponible — vérification des chaînes reportée"))
                return
            }
            val parts = mutableListOf<String>()
            if (summary.eliminated > 0) parts += "${summary.eliminated} chaîne(s) non fonctionnelle(s) éliminée(s)"
            if (summary.restored > 0) parts += "${summary.restored} chaîne(s) rétablie(s)"
            parts += "${summary.checked} vérifiée(s)"
            val note = parts.joinToString(" • ")
            dao.putStatus(SyncStatus("HEALTH", System.currentTimeMillis(), note))
        } catch (e: CancellationException) { throw e }
        catch (e: Exception) {
            recordError("HEALTH", e)
            throw e
        }
    }

    /** Serialize settings, favorites and stream health into a portable text backup. */
    suspend fun exportBackup(): String = withContext(Dispatchers.IO) {
        val prefs = settings.values.value
        val channels = dao.allChannels()
            .filter { it.favorite || it.failCount > 0 }
            .map { BackupChannel(it.id, it.url, it.favorite, it.failCount, it.lastFailedAt) }
        encodeBackup(
            BackupData(
                m3uUrls = prefs.m3uUrls,
                epgUrls = prefs.epgUrls,
                hideOffline = prefs.hideOffline,
                previewMuted = prefs.previewMuted,
                previewVolume = prefs.previewVolume,
                timeZone = prefs.timeZone,
                language = prefs.language,
                channels = channels
            )
        )
    }

    /** Restore a backup produced by either the Android or the PC version. */
    suspend fun importBackup(text: String) = withContext(Dispatchers.IO) {
        val data = decodeBackup(text)
        settings.save(
            settings.values.value.copy(
                m3uUrls = data.m3uUrls,
                epgUrls = data.epgUrls,
                hideOffline = data.hideOffline,
                previewMuted = data.previewMuted,
                previewVolume = data.previewVolume,
                timeZone = data.timeZone,
                language = data.language
            )
        )
        db.withTransaction {
            val now = System.currentTimeMillis()
            for (channel in data.channels) {
                dao.applyBackupState(
                    channel.id,
                    channel.url,
                    channel.favorite,
                    channel.failCount,
                    channel.lastFailedAt?.takeIf { it > 0 } ?: if (channel.failCount > 0) now else null
                )
            }
        }
    }

    private suspend fun discard(source: String, generation: String) {
        db.withTransaction {
            if (dao.feeds().none { it.source == source && it.generation == generation }) {
                dao.discardPrograms(source, generation); dao.discardAliases(source, generation)
            }
        }
    }
    private suspend fun recordError(type: String, e: Exception) {
        dao.putStatus(SyncStatus(type, dao.status(type)?.lastSuccess, e.message?.take(240) ?: "Erreur réseau"))
    }
    private suspend fun linkChannels() {
        val matching = EpgMatching(dao.aliases(), settings.values.value.cleanEpgUrls)
        for (channel in dao.allChannels()) {
            val match = matching.match(channel)
            if (channel.epgSource != match?.source || channel.epgId != match?.id) dao.link(channel.id, match?.source, match?.id)
        }
    }
}

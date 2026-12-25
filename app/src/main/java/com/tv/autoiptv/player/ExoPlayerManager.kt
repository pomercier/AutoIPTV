package com.tv.autoiptv.player

import android.content.Context
import androidx.media3.common.C
import androidx.media3.common.MediaItem
import androidx.media3.common.MimeTypes
import androidx.media3.common.PlaybackException
import androidx.media3.common.Player
import androidx.media3.common.Tracks
import androidx.media3.common.TrackSelectionOverride
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.DefaultDataSource
import androidx.media3.datasource.okhttp.OkHttpDataSource
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.exoplayer.DefaultRenderersFactory
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.IptvDao
import com.tv.autoiptv.data.remote.Network
import kotlinx.coroutines.*
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.asStateFlow

class StreamHealthTracker(private val dao: IptvDao, private val scope: CoroutineScope) {
    private val writes = Mutex()
    fun failed(c: Channel) { scope.launch(start = CoroutineStart.UNDISPATCHED) { writes.withLock { dao.fail(c.id, c.url, System.currentTimeMillis()) } } }
    fun succeeded(c: Channel) { scope.launch(start = CoroutineStart.UNDISPATCHED) { writes.withLock { dao.success(c.id, c.url) } } }
}
data class PlaybackState(val message: String? = null, val tracks: Tracks = Tracks.EMPTY)
@UnstableApi
class ExoPlayerManager(private val context: Context, private val scope: CoroutineScope, private val health: StreamHealthTracker) {
    private var player: ExoPlayer? = null
    private var timeout: Job? = null
    private var continuous: Job? = null
    private var failed = false
    private var channel: Channel? = null
    private var started = false
    private var healthReported = false
    private val readiness = PlaybackReadiness()
    private val mutable = MutableStateFlow(PlaybackState())
    val state = mutable.asStateFlow()

    /** Attach PlayerView or a test surface before prepare() to avoid a startup race. */
    fun open(c: Channel, attach: (ExoPlayer) -> Unit = {}): ExoPlayer? = try {
        openInternal(c, attach)
    } catch (e: Exception) {
        android.util.Log.e("AutoIPTV", "Initialisation locale du lecteur", e)
        release()
        mutable.value = PlaybackState("Lecteur indisponible — initialisation impossible")
        null
    }

    private fun openInternal(c: Channel, attach: (ExoPlayer) -> Unit): ExoPlayer {
        release()
        channel = c; started = false; failed = false; healthReported = false; readiness.reset()
        mutable.value = PlaybackState("Connexion…")
        val headers = buildMap { if (c.referrer.isNotBlank()) put("Referer", c.referrer) }
        val http = OkHttpDataSource.Factory(Network.playbackClient).setUserAgent(c.userAgent.ifBlank { "AutoIPTV/1.0" }).setDefaultRequestProperties(headers)
        // DefaultDataSource preserves normal HTTP/HLS/DASH handling and supports local test fixtures.
        val factory = DefaultDataSource.Factory(context, http)
        val p = ExoPlayer.Builder(context, DefaultRenderersFactory(context).setEnableDecoderFallback(true))
            .setMediaSourceFactory(DefaultMediaSourceFactory(context).setDataSourceFactory(factory)).build()
        player = p
        var triedHls = false
        fun media(mime: String?) = MediaItem.Builder().setUri(c.url).apply { if (!mime.isNullOrBlank()) setMimeType(mime) }.build()
        fun evaluate() {
            if (player !== p || failed) return
            if (!readiness.ready) { continuous?.cancel(); continuous = null; return }
            if (!started) { started = true; timeout?.cancel(); mutable.value = mutable.value.copy(message = null) }
            if (!healthReported && continuous == null) {
                continuous = scope.launch {
                    delay(5000)
                    if (player === p && readiness.ready && !failed) {
                        healthReported = true; health.succeeded(c)
                    }
                    continuous = null
                }
            }
        }
        p.addListener(object : Player.Listener {
            override fun onIsPlayingChanged(isPlaying: Boolean) {
                if (player !== p || failed) return
                readiness.playing(isPlaying); evaluate()
            }
            override fun onRenderedFirstFrame() {
                if (player !== p || failed) return
                readiness.rendered(); evaluate()
            }
            override fun onTracksChanged(tracks: Tracks) {
                if (player !== p || failed) return
                readiness.tracks(tracks.groups.isNotEmpty(), tracks.isTypeSelected(C.TRACK_TYPE_VIDEO))
                mutable.value = mutable.value.copy(tracks = tracks); evaluate()
            }
            override fun onPlayerError(error: PlaybackException) {
                if (player !== p || failed) return
                // Some IPTV URLs are extensionless HLS endpoints. Retry once within the original deadline.
                val parsing = error.errorCode == PlaybackException.ERROR_CODE_PARSING_CONTAINER_UNSUPPORTED ||
                    error.errorCode == PlaybackException.ERROR_CODE_PARSING_CONTAINER_MALFORMED
                val path = runCatching { android.net.Uri.parse(c.url).path.orEmpty().lowercase() }.getOrDefault("")
                if (!started && !triedHls && c.mimeType.isBlank() && !path.endsWith(".m3u8") && !path.endsWith(".mpd") && parsing) {
                    triedHls = true; readiness.reset(); continuous?.cancel(); continuous = null
                    p.setMediaItem(media(MimeTypes.APPLICATION_M3U8)); p.prepare(); p.playWhenReady = true
                    return
                }
                val localDecoder = error.errorCode == PlaybackException.ERROR_CODE_DECODER_INIT_FAILED
                fail("Flux indisponible (${error.errorCodeName})", !localDecoder)
            }
            override fun onPlaybackStateChanged(playbackState: Int) {
                if (player !== p || failed) return
                if (playbackState == Player.STATE_ENDED) {
                    if (started) { continuous?.cancel(); continuous = null; mutable.value = mutable.value.copy(message = "Flux terminé") }
                    else fail("Flux terminé avant démarrage")
                }
            }
        })
        attach(p)
        p.setMediaItem(media(c.mimeType))
        timeout = scope.launch {
            delay(8000)
            if (player === p && !started) {
                if (readiness.awaitingVideo || (p.playbackState == Player.STATE_READY && readiness.needsVideoFrame)) fail("Lecteur — aucune image reçue", false)
                else fail("Flux indisponible — délai de 8 s")
            }
        }
        p.prepare(); p.playWhenReady = true
        return p
    }
    private fun fail(message: String, streamFailure: Boolean = true) {
        if (failed) return
        failed = true; timeout?.cancel(); continuous?.cancel(); continuous = null
        if (streamFailure) channel?.let(health::failed)
        mutable.value = mutable.value.copy(message = message)
        player?.stop()
    }
    fun selectTrack(type: Int, group: Tracks.Group?, index: Int?) {
        val p = player ?: return
        p.trackSelectionParameters = p.trackSelectionParameters.buildUpon().clearOverridesOfType(type)
            .setTrackTypeDisabled(type, group == null).apply {
                if (group != null && index != null) addOverride(TrackSelectionOverride(group.mediaTrackGroup, index))
            }.build()
    }
    fun release(expected: ExoPlayer? = null) {
        if (expected != null && player !== expected) return
        timeout?.cancel(); continuous?.cancel(); continuous = null
        val old = player; player = null; channel = null; readiness.reset()
        old?.release()
    }
}

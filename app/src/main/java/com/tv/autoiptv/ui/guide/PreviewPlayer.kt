package com.tv.autoiptv.ui.guide

import android.content.Context
import android.media.AudioFocusRequest
import android.media.AudioManager
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.media3.common.AudioAttributes as MediaAudioAttributes
import androidx.media3.common.C
import androidx.media3.common.MediaItem
import androidx.media3.common.PlaybackException
import androidx.media3.common.Player
import androidx.media3.common.util.UnstableApi
import androidx.media3.datasource.DefaultDataSource
import androidx.media3.datasource.okhttp.OkHttpDataSource
import androidx.media3.exoplayer.ExoPlayer
import androidx.media3.exoplayer.source.DefaultMediaSourceFactory
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.remote.Network

/**
 * Single reusable ExoPlayer dedicated to the guide preview. It survives channel changes and
 * explicitly manages Android audio focus (pause on transient loss, duck on can-duck, abandon when
 * the preview stops). Preview errors never touch channel health.
 */
@UnstableApi
class PreviewPlayer(context: Context, initialVolume: Float = 0.5f) {
    private val appContext = context.applicationContext
    private val audioManager = appContext.getSystemService(Context.AUDIO_SERVICE) as AudioManager
    private var volume = initialVolume.coerceIn(0f, 1f)
    private var hasFocus = false
    private var hasMedia = false
    private var ducked = false

    var failed by mutableStateOf(false)
        private set

    private val focusListener = AudioManager.OnAudioFocusChangeListener { change -> onFocusChanged(change) }
    private val focusRequest = AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
        .setAudioAttributes(
            android.media.AudioAttributes.Builder()
                .setUsage(android.media.AudioAttributes.USAGE_MEDIA)
                .setContentType(android.media.AudioAttributes.CONTENT_TYPE_MOVIE)
                .build()
        )
        .setWillPauseWhenDucked(true)
        .setOnAudioFocusChangeListener(focusListener)
        .build()

    val exoPlayer: ExoPlayer = ExoPlayer.Builder(appContext)
        .setAudioAttributes(
            MediaAudioAttributes.Builder()
                .setUsage(C.USAGE_MEDIA)
                .setContentType(C.AUDIO_CONTENT_TYPE_MOVIE)
                .build(),
            false
        )
        .build().apply {
            volume = this@PreviewPlayer.volume
            addListener(object : Player.Listener {
                override fun onPlayerError(error: PlaybackException) {
                    failed = true
                    stop()
                }
            })
        }

    private fun effectiveVolume(): Float = if (ducked) volume * 0.3f else volume

    private fun applyVolume() {
        exoPlayer.volume = if (hasFocus) effectiveVolume() else 0f
    }

    private fun requestFocus(): Boolean {
        if (hasFocus) return true
        hasFocus = audioManager.requestAudioFocus(focusRequest) == AudioManager.AUDIOFOCUS_REQUEST_GRANTED
        return hasFocus
    }

    private fun abandonFocus() {
        if (hasFocus) audioManager.abandonAudioFocusRequest(focusRequest)
        hasFocus = false
        ducked = false
    }

    private fun onFocusChanged(change: Int) {
        when (change) {
            AudioManager.AUDIOFOCUS_GAIN -> {
                hasFocus = true
                ducked = false
                applyVolume()
                if (hasMedia && !failed) exoPlayer.playWhenReady = true
            }
            AudioManager.AUDIOFOCUS_LOSS_TRANSIENT_CAN_DUCK -> {
                ducked = true
                applyVolume()
            }
            AudioManager.AUDIOFOCUS_LOSS_TRANSIENT -> {
                ducked = false
                if (hasMedia) exoPlayer.playWhenReady = false
            }
            AudioManager.AUDIOFOCUS_LOSS -> {
                hasFocus = false
                ducked = false
                if (hasMedia) exoPlayer.playWhenReady = false
            }
        }
    }

    fun setVolume(value: Float) {
        volume = value.coerceIn(0f, 1f)
        if (!hasMedia) return
        if (volume <= 0f) abandonFocus()
        else if (!hasFocus) requestFocus()
        applyVolume()
    }

    fun play(channel: Channel) {
        failed = false
        hasMedia = true
        ducked = false
        if (volume > 0f) requestFocus() else abandonFocus()
        val headers = buildMap { if (channel.referrer.isNotBlank()) put("Referer", channel.referrer) }
        val http = OkHttpDataSource.Factory(Network.playbackClient)
            .setUserAgent(channel.userAgent.ifBlank { "AutoIPTV/1.0" })
            .setDefaultRequestProperties(headers)
        val dataSource = DefaultDataSource.Factory(appContext, http)
        val item = MediaItem.Builder().setUri(channel.url).apply {
            if (channel.mimeType.isNotBlank()) setMimeType(channel.mimeType)
        }.build()
        val source = DefaultMediaSourceFactory(appContext).setDataSourceFactory(dataSource).createMediaSource(item)
        exoPlayer.stop()
        exoPlayer.setMediaSource(source)
        exoPlayer.prepare()
        applyVolume()
        exoPlayer.playWhenReady = true
    }

    fun stop() {
        hasMedia = false
        exoPlayer.stop()
        exoPlayer.clearMediaItems()
        exoPlayer.playWhenReady = false
        abandonFocus()
    }

    fun release() {
        stop()
        exoPlayer.release()
    }
}

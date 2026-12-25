package com.tv.autoiptv.player

/** Gate the startup deadline and health success on actual playback, not just STATE_READY. */
class PlaybackReadiness {
    private var tracksKnown = false
    private var hasVideo = false
    private var firstFrame = false
    private var playing = false
    val ready: Boolean get() = tracksKnown && playing && (!hasVideo || firstFrame)
    val needsVideoFrame: Boolean get() = tracksKnown && hasVideo && !firstFrame
    val awaitingVideo: Boolean get() = playing && needsVideoFrame
    fun tracks(known: Boolean, video: Boolean) { tracksKnown = known; hasVideo = video }
    fun rendered() { firstFrame = true }
    fun playing(value: Boolean) { playing = value }
    fun reset() { tracksKnown = false; hasVideo = false; firstFrame = false; playing = false }
}

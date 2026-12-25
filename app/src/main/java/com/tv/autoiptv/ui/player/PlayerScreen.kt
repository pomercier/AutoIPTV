package com.tv.autoiptv.ui.player

import android.view.KeyEvent as NativeKey
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.C
import androidx.media3.common.util.UnstableApi
import androidx.media3.ui.PlayerView
import androidx.tv.material3.Text
import coil.compose.AsyncImage
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.Program
import com.tv.autoiptv.player.ExoPlayerManager
import com.tv.autoiptv.ui.guide.*
import com.tv.autoiptv.ui.theme.*
import kotlinx.coroutines.delay

@UnstableApi
@Composable fun PlayerScreen(manager: ExoPlayerManager, channel: Channel, guide: List<Program>, now: Long,
                             zap: (Int) -> Unit, exit: () -> Unit, favorite: () -> Unit) {
    var playerView by remember { mutableStateOf<PlayerView?>(null) }
    var osd by remember { mutableStateOf(true) }
    var trigger by remember { mutableIntStateOf(0) }
    var tracks by remember { mutableStateOf(false) }
    val focus = remember { FocusRequester() }; val trackFocus = remember { FocusRequester() }
    val state by manager.state.collectAsState()
    fun show() { osd = true; trigger++ }
    DisposableEffect(channel.id, channel.url, playerView) {
        val view = playerView
        val session = view?.let { manager.open(channel) { exo -> it.player = exo } }
        if (session == null && view != null) view.player = null
        show()
        onDispose {
            if (view?.player === session) view?.player = null
            if (session != null) manager.release(session)
        }
    }
    LaunchedEffect(trigger, tracks) { if (!tracks) { delay(5000); osd = false } }
    LaunchedEffect(tracks) { withFrameNanos {}; runCatching { if (tracks) trackFocus.requestFocus() else focus.requestFocus() } }
    BackHandler { if (tracks) tracks = false else exit() }
    Box(Modifier.fillMaxSize().background(Color.Black).onPreviewKeyEvent { e ->
        val key = e.nativeKeyEvent
        if (tracks) return@onPreviewKeyEvent false
        val handled = key.keyCode in listOf(NativeKey.KEYCODE_DPAD_UP, NativeKey.KEYCODE_DPAD_DOWN, NativeKey.KEYCODE_DPAD_CENTER,
            NativeKey.KEYCODE_ENTER, NativeKey.KEYCODE_DPAD_LEFT, NativeKey.KEYCODE_DPAD_RIGHT, NativeKey.KEYCODE_INFO, NativeKey.KEYCODE_MENU)
        if (handled && key.action == NativeKey.ACTION_UP && !key.isCanceled) when (key.keyCode) {
            NativeKey.KEYCODE_DPAD_UP -> zap(-1)
            NativeKey.KEYCODE_DPAD_DOWN -> zap(1)
            NativeKey.KEYCODE_INFO, NativeKey.KEYCODE_MENU, NativeKey.KEYCODE_DPAD_RIGHT -> { tracks = true; show() }
            NativeKey.KEYCODE_DPAD_CENTER, NativeKey.KEYCODE_ENTER -> { if (key.eventTime - key.downTime >= 650) favorite(); show() }
            else -> show()
        }
        handled
    }.focusRequester(focus).focusable()) {
        AndroidView(factory = { ctx -> PlayerView(ctx).apply {
            useController = false; isFocusable = false; isFocusableInTouchMode = false
            descendantFocusability = android.view.ViewGroup.FOCUS_BLOCK_DESCENDANTS
        }.also { playerView = it } }, modifier = Modifier.fillMaxSize())
        if (state.message != null) Box(Modifier.align(Alignment.TopCenter).padding(36.dp).background(Background).padding(16.dp)) {
            Text(state.message.orEmpty(), color = Color.White)
        }
        if (osd && !tracks) {
            val current = currentProgram(guide, now); val next = upcomingProgram(guide, now)
            Column(Modifier.align(Alignment.BottomCenter).fillMaxWidth().background(Background.copy(alpha = .94f)).padding(28.dp),
                verticalArrangement = Arrangement.spacedBy(9.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(16.dp)) {
                    if (channel.logo.isNotBlank()) AsyncImage(channel.logo, null, Modifier.size(60.dp))
                    Text(channel.name, fontSize = 30.sp, color = Accent)
                }
                Text(current?.title ?: "Programme non disponible", color = Color.White, fontSize = 22.sp)
                if (current != null) {
                    Box(Modifier.fillMaxWidth().height(5.dp).background(Panel)) {
                        Box(Modifier.fillMaxWidth(progress(current, now)).fillMaxHeight().background(Accent))
                    }
                    Text("${timeLabel(current.start)} – ${timeLabel(current.end)}", color = Muted)
                }
                Text("À suivre : ${next?.title ?: "—"}", color = Muted)
                Text("↑ ↓ Zapping  •  OK Info  •  → Audio / sous-titres  •  Retour Guide", color = Muted, fontSize = 13.sp)
            }
        }
        if (tracks) Column(Modifier.align(Alignment.CenterEnd).width(390.dp).fillMaxHeight().background(Background).padding(20.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("Audio et sous-titres", color = Accent, fontSize = 24.sp)
            ActionLabel("Fermer", Modifier.fillMaxWidth().focusRequester(trackFocus)) { tracks = false }
            LazyColumn(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                for (type in listOf(C.TRACK_TYPE_AUDIO, C.TRACK_TYPE_TEXT)) {
                    item { Text(if (type == C.TRACK_TYPE_AUDIO) "Audio" else "Sous-titres", color = Muted) }
                    if (type == C.TRACK_TYPE_TEXT) item { ActionLabel("Désactivés", Modifier.fillMaxWidth()) { manager.selectTrack(type, null, null) } }
                    state.tracks.groups.filter { it.type == type }.forEach { group ->
                        for (i in 0 until group.length) if (group.isTrackSupported(i)) item {
                            val f = group.getTrackFormat(i)
                            ActionLabel((if (group.isTrackSelected(i)) "✓ " else "") + (f.label ?: f.language ?: "Piste ${i + 1}"), Modifier.fillMaxWidth()) { manager.selectTrack(type, group, i) }
                        }
                    }
                }
            }
        }
    }
}

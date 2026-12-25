package com.tv.autoiptv.ui.guide

import android.view.TextureView
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.media3.common.util.UnstableApi
import androidx.tv.material3.Text
import coil.compose.AsyncImage
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.Program
import com.tv.autoiptv.ui.theme.Accent
import com.tv.autoiptv.ui.theme.Muted

/**
 * Live preview of the selected channel in the upper-left corner of the guide, with programme
 * title/time/progress overlay. The underlying ExoPlayer is reused across channels by
 * [PreviewPlayer]; volume/mute come from the user's preview settings.
 */
@UnstableApi
@Composable
fun StreamPreview(player: PreviewPlayer, channel: Channel, program: Program?, now: Long, timeZone: String = "auto", modifier: Modifier = Modifier) {
    Box(modifier.clip(RoundedCornerShape(10.dp)).background(Color.Black).border(1.dp, Color(0x33FFFFFF), RoundedCornerShape(10.dp))) {
        key(player) {
            AndroidView(
                factory = { ctx ->
                    TextureView(ctx).apply {
                        isOpaque = true
                        player.exoPlayer.setVideoTextureView(this)
                    }
                },
                onRelease = { view -> player.exoPlayer.clearVideoTextureView(view) },
                modifier = Modifier.fillMaxSize()
            )
        }
        if (player.failed) {
            Text("Aperçu indisponible", color = Muted, fontSize = 12.sp,
                modifier = Modifier.align(Alignment.Center))
        }
        if (channel.logo.isNotBlank()) {
            AsyncImage(channel.logo, null,
                Modifier.align(Alignment.TopStart).padding(6.dp).size(26.dp)
                    .background(Color.Black.copy(alpha = .55f), RoundedCornerShape(4.dp)))
        }
        Column(Modifier.align(Alignment.BottomStart).fillMaxWidth()
            .background(Color.Black.copy(alpha = .76f)).padding(horizontal = 8.dp, vertical = 5.dp)) {
            Text(program?.title ?: "Programme non disponible", color = Color.White, fontSize = 12.sp,
                fontWeight = FontWeight.Bold, maxLines = 1, overflow = TextOverflow.Ellipsis)
            if (program != null) {
                val live = program.start <= now && program.end > now
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Text("${timeLabel(program.start, timeZone)} – ${timeLabel(program.end, timeZone)}", color = Muted, fontSize = 10.sp)
                    if (live) Box(Modifier.weight(1f).height(2.dp).background(Color(0x33FFFFFF))) {
                        Box(Modifier.fillMaxWidth(progress(program, now)).fillMaxHeight().background(Accent))
                    }
                }
            }
        }
    }
}

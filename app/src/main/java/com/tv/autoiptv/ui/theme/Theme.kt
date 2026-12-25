package com.tv.autoiptv.ui.theme

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.input.key.onPreviewKeyEvent
import android.view.KeyEvent
import androidx.compose.ui.unit.dp
import androidx.tv.material3.MaterialTheme
import androidx.tv.material3.darkColorScheme
import androidx.tv.material3.Text

// Palette OLED « NovaStream » : fond quasi noir, accents néon cyan / émeraude.
val Background = Color(0xFF070A0F)
val Panel = Color(0xFF101520)
val PanelLight = Color(0xFF171F2E)
val Accent = Color(0xFF00E5FF)
val Emerald = Color(0xFF00E676)
val Rose = Color(0xFFF43F5E)
val Amber = Color(0xFFF59E0B)
val Muted = Color(0xFF94A3B8)
val Hairline = Color(0x1AFFFFFF)

@Composable fun AutoIptvTheme(content: @Composable () -> Unit) {
    MaterialTheme(colorScheme = darkColorScheme(primary = Accent, background = Background, surface = Panel, onSurface = Color.White), content = content)
}
@OptIn(ExperimentalFoundationApi::class)
@Composable fun TvAction(
    onClick: () -> Unit, modifier: Modifier = Modifier, onLongClick: (() -> Unit)? = null,
    selected: Boolean = false, shape: Shape = RoundedCornerShape(8.dp),
    contentPadding: PaddingValues = PaddingValues(12.dp), idleColor: Color = Panel,
    onFocus: ((Boolean) -> Unit)? = null, content: @Composable RowScope.() -> Unit
) {
    var focused by remember { mutableStateOf(false) }
    Row(modifier.onFocusChanged { focused = it.isFocused; onFocus?.invoke(it.isFocused) }
        .background(if (focused) Accent.copy(alpha = .16f) else if (selected) Accent.copy(alpha = .12f) else idleColor, shape)
        .border(if (focused) 2.dp else 1.dp, if (focused) Accent else if (selected) Accent.copy(alpha = .55f) else Hairline, shape)
        .onPreviewKeyEvent { event ->
            val key = event.nativeKeyEvent
            if (key.keyCode !in listOf(KeyEvent.KEYCODE_DPAD_CENTER, KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER)) false
            else {
                if (key.action == KeyEvent.ACTION_UP && !key.isCanceled) {
                    if (onLongClick != null && key.eventTime - key.downTime >= 650) onLongClick() else onClick()
                }
                true
            }
        }.combinedClickable(onClick = onClick, onLongClick = onLongClick)
        .padding(contentPadding), horizontalArrangement = Arrangement.spacedBy(10.dp), content = content)
}
@Composable fun ActionLabel(text: String, modifier: Modifier = Modifier, onClick: () -> Unit) {
    TvAction(onClick, modifier) { Text(text, color = Color.White) }
}

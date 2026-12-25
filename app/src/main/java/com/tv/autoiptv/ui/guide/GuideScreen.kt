package com.tv.autoiptv.ui.guide

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.platform.LocalContext
import androidx.media3.common.util.UnstableApi
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.tv.material3.Text
import coil.compose.AsyncImage
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.Program
import com.tv.autoiptv.data.repository.searchFold
import com.tv.autoiptv.ui.theme.*
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.launch
import java.text.SimpleDateFormat
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.Date
import java.util.Locale

private const val HALF = 1_800_000L
private const val HOUR = 3_600_000L
private val DP_PER_MIN = 4.dp
private val CHANNEL_COL = 218.dp
private val ROW_HEIGHT = 62.dp
const val FAVORITES = "★ Favoris"

fun resolveZoneId(id: String): ZoneId = when {
    id.isBlank() || id == "auto" -> ZoneId.systemDefault()
    id.startsWith("UTC") || id.startsWith("GMT") -> runCatching { ZoneId.of(id.replace("UTC", "GMT").replace("GMT+","GMT+")) }.getOrElse {
        runCatching { ZoneId.of(id) }.getOrElse { ZoneId.systemDefault() }
    }
    else -> runCatching { ZoneId.of(id) }.getOrElse { ZoneId.systemDefault() }
}

fun timeLabel(t: Long, zoneId: String = "auto"): String {
    val z = resolveZoneId(zoneId)
    return DateTimeFormatter.ofPattern("HH:mm", Locale.getDefault()).withZone(z).format(Instant.ofEpochMilli(t))
}
fun currentProgram(programs: List<Program>, now: Long) = programs.lastOrNull { it.start <= now && it.end > now }
fun upcomingProgram(programs: List<Program>, now: Long) = programs.firstOrNull { it.start > now }
fun progress(p: Program, now: Long) = ((now - p.start).toDouble() / (p.end - p.start)).coerceIn(0.0, 1.0).toFloat()

/** Couleur d'accent par genre, pour l'étiquette de catégorie et le liseré des cellules. */
fun genreColor(category: String): Color {
    val c = category.lowercase(Locale.ROOT)
    return when {
        listOf("news", "actualit", "nouvelles", "info").any { c.contains(it) } -> Rose
        c.contains("sport") -> Emerald
        listOf("movie", "film", "cinéma", "cinema", "series", "série", "entertainment", "divertissement").any { c.contains(it) } -> Color(0xFFA855F7)
        listOf("documentary", "docu", "science", "education", "éducation", "culture", "history").any { c.contains(it) } -> Amber
        listOf("kids", "children", "jeunesse", "animation", "family").any { c.contains(it) } -> Color(0xFFEC4899)
        listOf("general", "généraliste").any { c.contains(it) } -> Color(0xFF38BDF8)
        else -> Accent
    }
}

@UnstableApi
@Composable fun GuideScreen(
    channels: List<Channel>, programs: Map<Pair<String, String>, List<Program>>,
    now: Long, hideOffline: Boolean, previewActive: Boolean, previewMuted: Boolean, previewVolume: Int, ready: Boolean,
    timeZone: String,
    language: String?, setLanguage: (String?) -> Unit,
    country: String?, setCountry: (String?) -> Unit,
    category: String?, setCategory: (String?) -> Unit,
    onlyWithGuide: Boolean, setOnlyWithGuide: (Boolean) -> Unit,
    search: String, setSearch: (String) -> Unit,
    restoreId: String?, consumeRestore: () -> Unit, toggleFavorite: (String) -> Unit,
    play: (List<Channel>, Int) -> Unit, openSettings: () -> Unit
) {
    fun guideOf(c: Channel) = programs[(c.epgSource ?: "") to (c.epgId ?: "")].orEmpty()
    val pool = remember(channels, hideOffline) { channels.filter { !hideOffline || it.failCount < 2 } }
    val languages = remember(pool) {
        pool.groupingBy { it.language.ifBlank { "Autres" } }.eachCount().entries
            .sortedWith(compareByDescending<Map.Entry<String, Int>> { it.value }.thenBy { it.key })
    }
    val countries = remember(pool, language) {
        pool.filter { language == null || it.language == language }.groupingBy { it.country.ifBlank { "Autres" } }.eachCount()
            .entries.sortedWith(compareByDescending<Map.Entry<String, Int>> { it.value }.thenBy { it.key })
    }
    val scoped = remember(pool, language, country) {
        pool.filter { (language == null || it.language == language) && (country == null || it.country == country) }
    }
    val categoryCounts = remember(scoped) {
        scoped.groupingBy { it.category.ifBlank { "Autres" } }.eachCount().entries
            .sortedWith(compareByDescending<Map.Entry<String, Int>> { it.value }.thenBy { it.key })
    }
    val favoriteCount = remember(scoped) { scoped.count { it.favorite } }

    val needle = remember(search) { searchFold(search) }
    val searchCorpus = remember(channels, programs) {
        channels.associate { ch ->
            ch.id to buildString {
                append(searchFold(ch.name)); append('\n')
                append(searchFold(ch.category)); append('\n')
                append(searchFold(ch.country)); append('\n')
                programs[((ch.epgSource ?: "") to (ch.epgId ?: ""))].orEmpty().forEach { p ->
                    append(searchFold(p.title)); append('\n')
                    append(searchFold(p.description)); append('\n')
                }
            }
        }
    }
    val visible = remember(channels, language, country, category, onlyWithGuide, needle, hideOffline, searchCorpus) {
        channels.filter { ch ->
            (!hideOffline || ch.failCount < 2) &&
                (language == null || ch.language == language) &&
                (country == null || ch.country == country) &&
                (category == null || (if (category == FAVORITES) ch.favorite else ch.category == category)) &&
                (!onlyWithGuide || guideOf(ch).isNotEmpty()) &&
                (needle.isEmpty() || searchCorpus[ch.id]?.contains(needle) == true)
        }.sortedWith(compareBy<Channel> { it.failCount >= 2 }.thenByDescending { guideOf(it).isNotEmpty() }
            .thenBy { it.name.lowercase(Locale.ROOT) })
    }
    val withGuideCount = remember(visible, programs) { visible.count { guideOf(it).isNotEmpty() } }

    val slot = (now / HALF) * HALF
    val timelineStart = slot - 2 * HOUR
    val timelineEnd = slot + 6 * HOUR
    val totalMinutes = ((timelineEnd - timelineStart) / 60_000L).toInt()
    val totalWidth: Dp = DP_PER_MIN * totalMinutes.toFloat()
    fun xOf(t: Long): Dp = DP_PER_MIN * (((t - timelineStart) / 60_000f).coerceIn(0f, totalMinutes.toFloat()))

    val hs = rememberScrollState()
    val density = LocalDensity.current
    val scope = rememberCoroutineScope()
    val listState = rememberLazyListState()
    val firstFocus = remember { FocusRequester() }
    val rowFocus = remember { FocusRequester() }
    var openPicker by remember { mutableStateOf<String?>(null) }
    var selId by remember { mutableStateOf<String?>(null) }
    var selStart by remember { mutableLongStateOf(0L) }

    fun scrollToNow(animated: Boolean) = scope.launch {
        val target = (with(density) { xOf(now).toPx() } - with(density) { 120.dp.toPx() }).toInt().coerceAtLeast(0)
        if (animated) hs.animateScrollTo(target.coerceAtMost(hs.maxValue)) else hs.scrollTo(target.coerceAtMost(hs.maxValue))
    }
    LaunchedEffect(slot) { snapshotFlow { hs.maxValue }.first { it > 0 }; scrollToNow(false) }
    LaunchedEffect(language, country, category, onlyWithGuide) { if (restoreId == null) listState.scrollToItem(0) }
    LaunchedEffect(restoreId, visible.isEmpty()) {
        val i = visible.indexOfFirst { it.id == restoreId }
        if (i >= 0) { listState.scrollToItem(i); withFrameNanos {}; runCatching { rowFocus.requestFocus() }; consumeRestore() }
        else { if (restoreId != null) consumeRestore() else if (visible.isNotEmpty()) { withFrameNanos {}; runCatching { firstFocus.requestFocus() } } }
    }

    val selChannel = visible.find { it.id == selId } ?: visible.firstOrNull()
    val selGuide = selChannel?.let { guideOf(it) }.orEmpty()
    val selProgram = selGuide.find { it.start == selStart } ?: currentProgram(selGuide, now) ?: upcomingProgram(selGuide, now)
    val context = LocalContext.current
    val previewPlayer = remember { PreviewPlayer(context) }
    val effectivePreviewVolume = if (previewMuted) 0f else previewVolume.coerceIn(0, 100) / 100f
    LaunchedEffect(previewPlayer, effectivePreviewVolume) { previewPlayer.setVolume(effectivePreviewVolume) }
    DisposableEffect(previewPlayer) { onDispose { previewPlayer.release() } }
    var previewChannel by remember { mutableStateOf<Channel?>(null) }
    LaunchedEffect(selChannel?.id, selChannel?.url, previewActive) {
        if (selChannel == null || !previewActive) { previewChannel = null; return@LaunchedEffect }
        delay(350)
        previewChannel = selChannel
    }
    LaunchedEffect(previewChannel?.id, previewChannel?.url, previewActive) {
        val channel = previewChannel
        if (!previewActive || channel == null) previewPlayer.stop() else previewPlayer.play(channel)
    }
    val previewGuide = previewChannel?.let { guideOf(it) }.orEmpty()
    val previewProgram = currentProgram(previewGuide, now) ?: upcomingProgram(previewGuide, now)
    val hasFilters = language != null || country != null || category != null || onlyWithGuide || search.isNotBlank()

    Column(Modifier.fillMaxSize().padding(horizontal = 18.dp, vertical = 12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        DetailPanel(selChannel, visible.indexOfFirst { it.id == selChannel?.id } + 1, selProgram, now,
            timeZone,
            if (previewActive) previewChannel else null, previewProgram, previewPlayer,
            play = { if (selChannel != null) play(visible, visible.indexOfFirst { it.id == selChannel.id }) },
            toggleFavorite = { if (selChannel != null) toggleFavorite(selChannel.id) })

        // Ligne A : recherche + pastilles de catégories + horloge
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            var searchFocused by remember { mutableStateOf(false) }
            BasicTextField(search, setSearch, singleLine = true, textStyle = TextStyle(color = Color.White, fontSize = 14.sp),
                cursorBrush = SolidColor(Accent),
                modifier = Modifier.width(250.dp).onFocusChangedCompat { searchFocused = it }
                    .background(Panel, RoundedCornerShape(8.dp))
                    .border(if (searchFocused) 2.dp else 1.dp, if (searchFocused) Accent else Hairline, RoundedCornerShape(8.dp))
                    .padding(horizontal = 12.dp, vertical = 9.dp),
                decorationBox = { inner -> Box { if (search.isBlank()) Text("🔍 Chaîne, pays, émission…", color = Muted, fontSize = 14.sp); inner() } })
            LazyRow(Modifier.weight(1f), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                item { Pill("Tout", scoped.size, category == null) { setCategory(null) } }
                item { Pill(FAVORITES, favoriteCount, category == FAVORITES) { setCategory(FAVORITES) } }
                items(categoryCounts) { (name, count) -> Pill(name, count, category == name) { setCategory(name) } }
            }
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Box(Modifier.size(8.dp).background(Emerald, CircleShape))
                Text(timeLabel(now, timeZone), color = Color.White, fontSize = 14.sp, fontWeight = FontWeight.Bold)
            }
        }

        // Ligne B : filtres langue / pays / horaire + contrôles temporels + paramètres
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Chip("Langue : ${language ?: "Toutes"} ▾", language != null || openPicker == "lang") { openPicker = if (openPicker == "lang") null else "lang" }
            Chip("Pays : ${country ?: "Tous"} ▾", country != null || openPicker == "country") { openPicker = if (openPicker == "country") null else "country" }
            Chip(if (onlyWithGuide) "↺ Avec horaire TV ✓" else "↺ Avec horaire TV", onlyWithGuide) { setOnlyWithGuide(!onlyWithGuide) }
            if (hasFilters) Chip("✕ Réinitialiser", false, danger = true) {
                setLanguage(null); setCountry(null); setCategory(null); setOnlyWithGuide(false); setSearch(""); openPicker = null
            }
            Spacer(Modifier.weight(1f))
            Chip("−1h", false) { scope.launch { hs.animateScrollTo((hs.value - with(density) { (DP_PER_MIN * 60f).toPx() }.toInt()).coerceAtLeast(0)) } }
            Chip("Maintenant", true) { scrollToNow(true) }
            Chip("+1h", false) { scope.launch { hs.animateScrollTo((hs.value + with(density) { (DP_PER_MIN * 60f).toPx() }.toInt()).coerceAtMost(hs.maxValue)) } }
            Chip("⚙ Sources M3U / Paramètres", false, accent = true, onClick = openSettings)
        }
        if (openPicker != null) {
            LazyRow(Modifier.fillMaxWidth().background(Panel, RoundedCornerShape(8.dp)).padding(8.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                if (openPicker == "lang") {
                    item { Chip("Toutes (${pool.size})", language == null) { setLanguage(null); openPicker = null } }
                    items(languages) { (n, c) -> Chip("$n ($c)", language == n) { setLanguage(n); openPicker = null } }
                } else {
                    item { Chip("Tous", country == null) { setCountry(null); openPicker = null } }
                    items(countries) { (n, c) -> Chip("$n ($c)", country == n) { setCountry(n); openPicker = null } }
                }
            }
        }

        // Grille EPG
        Column(Modifier.weight(1f).fillMaxWidth().background(Background, RoundedCornerShape(10.dp)).border(1.dp, Hairline, RoundedCornerShape(10.dp))) {
            Row(Modifier.fillMaxWidth().background(Panel), verticalAlignment = Alignment.CenterVertically) {
                Row(Modifier.width(CHANNEL_COL).padding(horizontal = 12.dp, vertical = 8.dp), horizontalArrangement = Arrangement.SpaceBetween) {
                    Text("Guide Télé", color = Accent, fontWeight = FontWeight.Bold, fontSize = 13.sp)
                    Text("${visible.size} ch.", color = Muted, fontSize = 11.sp)
                }
                Box(Modifier.weight(1f).horizontalScroll(hs)) {
                    Row(Modifier.width(totalWidth)) {
                        repeat(totalMinutes / 30) { i ->
                            Text(timeLabel(timelineStart + i * HALF, timeZone), Modifier.width(DP_PER_MIN * 30f).padding(horizontal = 8.dp, vertical = 8.dp),
                                color = Color(0xFFCBD5E1), fontSize = 12.sp, fontWeight = FontWeight.Bold)
                        }
                    }
                    Box(Modifier.offset(x = xOf(now) - 24.dp).background(Accent, RoundedCornerShape(bottomStart = 4.dp, bottomEnd = 4.dp)).padding(horizontal = 6.dp, vertical = 1.dp)) {
                        Text("MAINT.", color = Background, fontSize = 9.sp, fontWeight = FontWeight.ExtraBold)
                    }
                }
            }
            if (visible.isEmpty()) Text(
                if (!ready) "Synchronisation initiale des chaînes et des horaires TV… Vérifiez les paramètres si le réseau est indisponible."
                else "Aucune chaîne ne correspond aux filtres sélectionnés.", Modifier.padding(16.dp), color = Muted)
            LazyColumn(state = listState) {
                itemsIndexed(visible, key = { _, c -> c.id }) { index, c ->
                    val guide = guideOf(c)
                    val isSel = c.id == selChannel?.id
                    Row(Modifier.fillMaxWidth().height(ROW_HEIGHT).border(0.5.dp, Hairline)) {
                        TvAction(onClick = { play(visible, index) }, onLongClick = { toggleFavorite(c.id) },
                            modifier = Modifier.width(CHANNEL_COL).fillMaxHeight()
                                .then(if (c.id == restoreId) Modifier.focusRequester(rowFocus) else if (index == 0) Modifier.focusRequester(firstFocus) else Modifier),
                            selected = isSel, shape = RoundedCornerShape(0.dp), contentPadding = PaddingValues(horizontal = 10.dp, vertical = 6.dp),
                            onFocus = { if (it) { selId = c.id; selStart = 0L } }) {
                            Text("%03d".format(index + 1), color = if (isSel) Accent else Muted, fontSize = 11.sp, fontWeight = FontWeight.Bold, modifier = Modifier.width(28.dp).align(Alignment.CenterVertically))
                            if (c.logo.isNotBlank()) AsyncImage(c.logo, null, Modifier.size(34.dp).align(Alignment.CenterVertically))
                            Column(Modifier.weight(1f).align(Alignment.CenterVertically)) {
                                Text(c.name, maxLines = 1, overflow = TextOverflow.Ellipsis, color = Color.White, fontSize = 13.sp, fontWeight = FontWeight.Bold)
                                val meta = listOf(c.language, c.country).filter { it.isNotBlank() && it != "Autres" }.joinToString(" • ")
                                if (c.failCount > 0) Text("Flux instable", color = Amber, fontSize = 10.sp)
                                else if (meta.isNotBlank()) Text(meta, maxLines = 1, overflow = TextOverflow.Ellipsis, color = Muted, fontSize = 10.sp)
                            }
                            Text(if (c.favorite) "★" else "", color = Amber, fontSize = 15.sp, modifier = Modifier.align(Alignment.CenterVertically))
                        }
                        Box(Modifier.weight(1f).fillMaxHeight().horizontalScroll(hs)) {
                            Box(Modifier.width(totalWidth).fillMaxHeight()) {
                                val visibleProgs = guide.filter { it.end > timelineStart && it.start < timelineEnd }
                                if (visibleProgs.isEmpty()) Text("Horaire non disponible", Modifier.align(Alignment.CenterStart).padding(start = (xOf(now).value).dp + 12.dp), color = Muted, fontSize = 12.sp)
                                visibleProgs.forEach { p ->
                                    val x = xOf(maxOf(p.start, timelineStart))
                                    val w = (xOf(minOf(p.end, timelineEnd)) - x - 3.dp).coerceAtLeast(46.dp)
                                    val live = p.start <= now && p.end > now
                                    val past = p.end <= now
                                    TvAction(onClick = { play(visible, index) }, onLongClick = { toggleFavorite(c.id) },
                                        modifier = Modifier.offset(x = x).width(w).fillMaxHeight().padding(vertical = 4.dp),
                                        selected = live && isSel && selStart == p.start, shape = RoundedCornerShape(topEnd = 8.dp, bottomEnd = 8.dp),
                                        contentPadding = PaddingValues(0.dp), idleColor = if (live) PanelLight else if (past) Panel.copy(alpha = .6f) else Panel,
                                        onFocus = { if (it) { selId = c.id; selStart = p.start } }) {
                                        Box(Modifier.width(3.dp).fillMaxHeight().background(genreColor(c.category)))
                                        Column(Modifier.weight(1f).padding(horizontal = 8.dp, vertical = 4.dp), verticalArrangement = Arrangement.SpaceBetween) {
                                            Text(p.title, maxLines = 1, overflow = TextOverflow.Ellipsis, fontSize = 12.sp, fontWeight = FontWeight.Bold, color = if (past) Muted else Color.White)
                                            Text("${timeLabel(p.start, timeZone)} – ${timeLabel(p.end, timeZone)}", maxLines = 1, color = Muted, fontSize = 10.sp)
                                            if (live) Box(Modifier.fillMaxWidth().height(2.dp).background(Color(0x22FFFFFF))) {
                                                Box(Modifier.fillMaxWidth(progress(p, now)).fillMaxHeight().background(Accent))
                                            }
                                        }
                                    }
                                }
                                Box(Modifier.offset(x = xOf(now)).width(2.dp).fillMaxHeight().background(Accent.copy(alpha = .85f)))
                            }
                        }
                    }
                }
            }
        }
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text("◄ ► émissions   ▲ ▼ chaînes   OK : regarder   OK long : favori   Retour : réinitialiser les filtres", color = Muted, fontSize = 11.sp)
            Text("${visible.size} chaîne(s) • $withGuideCount avec horaire TV", color = Color(0xFFCBD5E1), fontSize = 11.sp)
        }
    }
}

@UnstableApi
@Composable private fun DetailPanel(
    channel: Channel?, number: Int, program: Program?, now: Long,
    timeZone: String,
    previewChannel: Channel?, previewProgram: Program?, previewPlayer: PreviewPlayer,
    play: () -> Unit, toggleFavorite: () -> Unit
) {
    Row(Modifier.fillMaxWidth().background(Panel, RoundedCornerShape(12.dp)).border(1.dp, Hairline, RoundedCornerShape(12.dp)).padding(horizontal = 14.dp, vertical = 10.dp),
        horizontalArrangement = Arrangement.spacedBy(14.dp), verticalAlignment = Alignment.CenterVertically) {
        if (channel == null) { Text("Sélectionnez une chaîne dans le guide ci-dessous.", color = Muted); return@Row }
        if (previewChannel != null) {
            StreamPreview(previewPlayer, previewChannel, previewProgram, now, timeZone, Modifier.width(224.dp).height(126.dp))
        } else {
            Box(Modifier.width(224.dp).height(126.dp).background(PanelLight, RoundedCornerShape(10.dp)), contentAlignment = Alignment.Center) {
                if (channel.logo.isNotBlank()) AsyncImage(channel.logo, null, Modifier.size(52.dp))
                else Text(channel.name.take(3).uppercase(Locale.ROOT), color = Accent, fontWeight = FontWeight.ExtraBold)
            }
        }
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(3.dp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                Text("%03d".format(number), color = Accent, fontWeight = FontWeight.Bold, fontSize = 12.sp)
                Text(channel.name, color = Color.White, fontWeight = FontWeight.Bold, fontSize = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f, fill = false))
                if (program != null) Text("${timeLabel(program.start, timeZone)} – ${timeLabel(program.end, timeZone)}", color = Color(0xFFCBD5E1), fontSize = 11.sp,
                    modifier = Modifier.background(PanelLight, RoundedCornerShape(4.dp)).padding(horizontal = 6.dp, vertical = 2.dp))
                Badge(channel.category, genreColor(channel.category))
                if (channel.language.isNotBlank() && channel.language != "Autres") Badge(channel.language, Muted)
                if (channel.country.isNotBlank() && channel.country != "Autres") Badge(channel.country, Muted)
            }
            Text(program?.title ?: "Horaire non disponible", color = Color.White, fontWeight = FontWeight.ExtraBold, fontSize = 20.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
            Text(program?.description?.takeIf { it.isNotBlank() }
                ?: if (program == null) "Aucune source EPG ne correspond à cette chaîne pour le moment." else "Aucune description disponible pour cette émission.",
                color = Color(0xFFCBD5E1), fontSize = 12.sp, maxLines = 2, overflow = TextOverflow.Ellipsis)
            if (program != null) {
                val live = program.start <= now && program.end > now
                val status = when {
                    live -> "● En cours de diffusion  ${(progress(program, now) * 100).toInt()}%"
                    program.end <= now -> "Terminé"
                    else -> "À venir dans ${((program.start - now) / 60_000).coerceAtLeast(1)} min"
                }
                Text(status, color = if (live) Emerald else if (program.end <= now) Muted else Amber, fontSize = 11.sp, fontWeight = FontWeight.SemiBold)
                Box(Modifier.fillMaxWidth(.6f).height(4.dp).background(Color(0x1AFFFFFF), CircleShape)) {
                    Box(Modifier.fillMaxWidth(if (live) progress(program, now) else if (program.end <= now) 1f else 0f).fillMaxHeight().background(Accent, CircleShape))
                }
            }
        }
        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            TvAction(play, selected = true) { Text("▶ Regarder", color = Color.White, fontWeight = FontWeight.Bold) }
            TvAction(toggleFavorite) { Text(if (channel.favorite) "★ Dans vos favoris" else "☆ Favori", color = if (channel.favorite) Amber else Color.White) }
        }
    }
}

@Composable private fun Badge(text: String, color: Color) {
    Text(text, color = color, fontSize = 10.sp, fontWeight = FontWeight.SemiBold, maxLines = 1,
        modifier = Modifier.background(color.copy(alpha = .12f), RoundedCornerShape(4.dp)).border(1.dp, color.copy(alpha = .35f), RoundedCornerShape(4.dp)).padding(horizontal = 6.dp, vertical = 2.dp))
}

@Composable private fun Pill(label: String, count: Int, selected: Boolean, onClick: () -> Unit) {
    TvAction(onClick, selected = selected, shape = RoundedCornerShape(50), contentPadding = PaddingValues(horizontal = 14.dp, vertical = 7.dp)) {
        Text(label, color = if (selected) Accent else Color(0xFFCBD5E1), fontSize = 13.sp, fontWeight = FontWeight.SemiBold, maxLines = 1)
        Text("$count", color = if (selected) Accent else Muted, fontSize = 11.sp)
    }
}

@Composable private fun Chip(text: String, selected: Boolean, danger: Boolean = false, accent: Boolean = false, onClick: () -> Unit) {
    TvAction(onClick, selected = selected, contentPadding = PaddingValues(horizontal = 12.dp, vertical = 7.dp),
        idleColor = if (danger) Rose.copy(alpha = .15f) else if (accent) Accent.copy(alpha = .10f) else Panel) {
        Text(text, color = if (danger) Rose else if (accent) Accent else Color.White, fontSize = 12.sp, fontWeight = FontWeight.SemiBold, maxLines = 1)
    }
}

private fun Modifier.onFocusChangedCompat(block: (Boolean) -> Unit): Modifier =
    this.then(Modifier.onFocusChanged { block(it.isFocused) })

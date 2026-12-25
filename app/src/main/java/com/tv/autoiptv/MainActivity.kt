package com.tv.autoiptv

import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.compose.BackHandler
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.widthIn
import androidx.compose.runtime.*
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.media3.common.util.UnstableApi
import androidx.work.WorkManager
import androidx.work.WorkInfo
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleEventObserver
import androidx.lifecycle.compose.LocalLifecycleOwner
import androidx.tv.material3.Text
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.player.ExoPlayerManager
import com.tv.autoiptv.player.StreamHealthTracker
import com.tv.autoiptv.ui.guide.GuideScreen
import com.tv.autoiptv.ui.player.PlayerScreen
import com.tv.autoiptv.ui.settings.SettingsScreen
import com.tv.autoiptv.ui.theme.*
import com.tv.autoiptv.update.Update
import com.tv.autoiptv.update.UpdateChecker
import com.tv.autoiptv.worker.WorkScheduler
import kotlinx.coroutines.*
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.flatMapLatest

@UnstableApi
class MainActivity : ComponentActivity() {
    private val backgrounded = MutableStateFlow(false)
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val app = application as IptvApplication
        setContent { AutoIptvTheme { AppContent(app, backgrounded) } }
    }
    override fun onStart() { super.onStart(); backgrounded.value = false }
    override fun onStop() { backgrounded.value = true; super.onStop() }
}
private val healthScope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

@OptIn(ExperimentalCoroutinesApi::class)
@UnstableApi
@Composable private fun AppContent(app: IptvApplication, backgrounded: MutableStateFlow<Boolean>) {
    val repo = app.repository; val dao = repo.dao
    val scope = rememberCoroutineScope()
    val prefs by app.settings.values.collectAsStateWithLifecycle()
    val channels by remember { dao.channels() }.collectAsStateWithLifecycle(emptyList())
    val inactiveCount by remember { dao.inactiveCount() }.collectAsStateWithLifecycle(0)
    val categories by remember { dao.categories() }.collectAsStateWithLifecycle(emptyList())
    val statuses by remember { dao.statuses() }.collectAsStateWithLifecycle(emptyList())
    val work by remember { WorkManager.getInstance(app).getWorkInfosForUniqueWorkFlow(WorkScheduler.MANUAL) }.collectAsStateWithLifecycle(emptyList())
    val periodicM3u by remember { WorkManager.getInstance(app).getWorkInfosForUniqueWorkFlow("m3u-12h") }.collectAsStateWithLifecycle(emptyList())
    val periodicEpg by remember { WorkManager.getInstance(app).getWorkInfosForUniqueWorkFlow("epg-24h") }.collectAsStateWithLifecycle(emptyList())
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(Unit) { while (true) { now = System.currentTimeMillis(); delay(15_000) } }
    val programsFlow = remember {
        kotlinx.coroutines.flow.flow { while (true) { emit(System.currentTimeMillis() / 1_800_000); delay(30_000) } }
            .distinctUntilChanged().flatMapLatest { slot -> dao.programs(slot * 1_800_000 - 4 * 1_800_000, slot * 1_800_000 + 14 * 1_800_000) }
            .map { list -> list.groupBy { it.source to it.epgId } }
    }
    val programs by programsFlow.collectAsStateWithLifecycle(emptyMap())
    var language by remember { mutableStateOf<String?>(null) }
    var country by remember { mutableStateOf<String?>(null) }
    var category by remember { mutableStateOf<String?>(null) }
    var onlyWithGuide by remember { mutableStateOf(false) }
    var search by remember { mutableStateOf("") }
    var settingsOpen by remember { mutableStateOf(false) }
    var queue by remember { mutableStateOf<List<Channel>>(emptyList()) }
    var index by remember { mutableIntStateOf(-1) }
    var restore by remember { mutableStateOf<String?>(null) }
    val manager = remember { ExoPlayerManager(app, scope, StreamHealthTracker(dao, healthScope)) }
    LaunchedEffect(Unit) { runCatching { repo.checkStreamsIfDue() } }
    DisposableEffect(Unit) { onDispose { manager.release() } }
    fun exitPlayer() { restore = queue.getOrNull(index)?.id; manager.release(); index = -1 }
    val lifecycle = LocalLifecycleOwner.current.lifecycle
    DisposableEffect(lifecycle) {
        val observer = LifecycleEventObserver { _, event ->
            if (event == Lifecycle.Event.ON_STOP && index >= 0) exitPlayer()
        }
        lifecycle.addObserver(observer)
        onDispose { lifecycle.removeObserver(observer) }
    }
    // Direct observation, not lifecycle-gated: release even after onStop.
    val stopped by backgrounded.collectAsState()
    LaunchedEffect(stopped) { if (stopped && index >= 0) exitPlayer() }
    val checker = remember { UpdateChecker(app) }
    var update by remember { mutableStateOf<Update?>(null) }
    var updateMessage by remember { mutableStateOf<String?>(null) }
    var checking by remember { mutableStateOf(false) }
    var updateDismissed by remember { mutableStateOf(false) }
    suspend fun checkUpdate() {
        if (checking) return
        checking = true
        try {
            val found = checker.check()
            update = found
            updateDismissed = false
            updateMessage = if (found == null) "Application à jour."
            else "Nouvelle version ${found.versionName} (code ${found.versionCode}) disponible."
        } catch (e: CancellationException) { throw e }
        catch (e: Exception) { updateMessage = e.message ?: "Vérification impossible" }
        finally { checking = false }
    }
    fun installUpdate() {
        val selected = update ?: return
        if (checking) return
        scope.launch {
            checking = true
            try {
                updateMessage = "Téléchargement de la mise à jour…"
                val apk = checker.download(selected)
                updateMessage = if (checker.install(apk)) "Confirmez l’installation Android." else "Autorisez l’installation, puis réessayez."
            } catch (e: CancellationException) { throw e }
            catch (e: Exception) { updateMessage = e.message ?: "Installation impossible" }
            finally { checking = false }
        }
    }
    LaunchedEffect(Unit) { if (checker.configured) checkUpdate() }
    Box(Modifier.fillMaxSize().background(Background)) {
        val queued = queue.getOrNull(index)
        val c = queued?.let { q -> channels.find { it.id == q.id && it.url == q.url } ?: q }
        if (c != null && !stopped) {
            PlayerScreen(manager, c, programs[(c.epgSource ?: "") to (c.epgId ?: "")].orEmpty(), now,
                zap = { direction -> if (queue.isNotEmpty()) index = (index + direction + queue.size) % queue.size },
                exit = { exitPlayer() }, favorite = { scope.launch { dao.toggleFavorite(c.id) } })
        } else if (settingsOpen) {
            SettingsScreen(prefs, statuses, channels.size,
                inactiveCount, work.any { !it.state.isFinished } || (periodicM3u + periodicEpg).any { it.state == WorkInfo.State.RUNNING },
                save = { app.settings.save(it) }, force = { WorkScheduler.force(app) },
                reset = { scope.launch { dao.resetHealth() } }, back = { settingsOpen = false },
                updateConfigured = checker.configured, update = update, updateMessage = updateMessage,
                checkUpdate = { scope.launch { checkUpdate() } },
                exportBackup = { repo.exportBackup() }, importBackup = { repo.importBackup(it) },
                installUpdate = { installUpdate() })
        } else {
            BackHandler(language != null || country != null || category != null || onlyWithGuide || search.isNotBlank()) {
                language = null; country = null; category = null; onlyWithGuide = false; search = ""
            }
            GuideScreen(
                channels = channels,
                programs = programs,
                now = now,
                hideOffline = prefs.hideOffline,
                previewMuted = prefs.previewMuted,
                previewVolume = prefs.previewVolume,
                previewActive = !stopped,
                ready = statuses.any { it.type == "M3U" && (it.lastSuccess != null || it.error != null) },
                timeZone = prefs.timeZone,
                language = language,
                setLanguage = { language = it },
                country = country,
                setCountry = { country = it },
                category = category,
                setCategory = { category = it },
                onlyWithGuide = onlyWithGuide,
                setOnlyWithGuide = { onlyWithGuide = it },
                search = search,
                setSearch = { search = it },
                restoreId = restore,
                consumeRestore = { restore = null },
                toggleFavorite = { id -> scope.launch { dao.toggleFavorite(id) } },
                play = { list, i -> queue = list; index = i },
                openSettings = { settingsOpen = true }
            )
        }

        val pendingUpdate = update
        if (pendingUpdate != null && !updateDismissed && c == null) {
            UpdatePrompt(
                version = "${pendingUpdate.versionName} (code ${pendingUpdate.versionCode})",
                message = updateMessage,
                busy = checking,
                install = { installUpdate() },
                dismiss = { updateDismissed = true }
            )
        }
    }
}

@Composable
private fun UpdatePrompt(
    version: String,
    message: String?,
    busy: Boolean,
    install: () -> Unit,
    dismiss: () -> Unit
) {
    val focus = remember { FocusRequester() }
    LaunchedEffect(Unit) { runCatching { focus.requestFocus() } }
    BackHandler(onBack = dismiss)
    Box(
        Modifier.fillMaxSize().background(Color(0xCC000000)).padding(24.dp),
        contentAlignment = Alignment.Center
    ) {
        Column(
            Modifier.widthIn(max = 760.dp).background(Panel).border(2.dp, Accent).padding(28.dp),
            verticalArrangement = Arrangement.spacedBy(14.dp)
        ) {
            Text("Mise à jour disponible", fontSize = 28.sp, color = Accent)
            Text("Une nouvelle version d'AutoIPTV ($version) est disponible sur GitHub.", color = Color.White, fontSize = 18.sp)
            Text("Téléchargez et installez la mise à jour automatiquement depuis l'application.", color = Muted, fontSize = 15.sp)
            if (!message.isNullOrBlank()) Text(message, color = if (busy) Accent else Muted, fontSize = 14.sp)
            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                ActionLabel(
                    if (busy) "Téléchargement / installation…" else "Télécharger et installer",
                    Modifier.focusRequester(focus),
                    onClick = { if (!busy) install() }
                )
                ActionLabel("Plus tard", onClick = dismiss)
            }
        }
    }
}

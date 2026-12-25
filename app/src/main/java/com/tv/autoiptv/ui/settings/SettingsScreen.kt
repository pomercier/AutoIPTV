package com.tv.autoiptv.ui.settings

import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.*
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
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
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.tv.material3.Text
import com.tv.autoiptv.BuildConfig
import com.tv.autoiptv.data.local.SyncStatus
import com.tv.autoiptv.data.repository.ChannelDeduplicator
import com.tv.autoiptv.data.repository.DefaultSources
import com.tv.autoiptv.data.repository.Preferences
import com.tv.autoiptv.ui.theme.*
import com.tv.autoiptv.update.Update
import java.text.DateFormat
import java.util.Date
import kotlinx.coroutines.launch

@Composable fun SettingsScreen(
    prefs: Preferences,
    statuses: List<SyncStatus>,
    active: Int,
    hidden: Int,
    syncing: Boolean,
    save: (Preferences) -> Unit,
    force: () -> Unit,
    reset: () -> Unit,
    back: () -> Unit,
    updateConfigured: Boolean,
    update: Update?,
    updateMessage: String?,
    checkUpdate: () -> Unit,
    installUpdate: () -> Unit,
    exportBackup: suspend () -> String,
    importBackup: suspend (String) -> Unit
) {
    var newM3u by remember { mutableStateOf("") }
    var newEpg by remember { mutableStateOf("") }
    var showAllM3u by remember { mutableStateOf(false) }
    var message by remember { mutableStateOf("") }
    val focus = remember { FocusRequester() }
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    var pendingExport by remember { mutableStateOf<String?>(null) }
    val createBackup = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        val data = pendingExport
        pendingExport = null
        if (uri != null && data != null) {
            runCatching {
                context.contentResolver.openOutputStream(uri)?.use { it.write(data.toByteArray(Charsets.UTF_8)) }
                    ?: error("Impossible d'écrire le fichier")
            }.onSuccess { message = "Sauvegarde exportée." }
                .onFailure { message = it.message ?: "Export impossible" }
        }
    }
    val openBackup = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) scope.launch {
            try {
                val text = context.contentResolver.openInputStream(uri)
                    ?.bufferedReader(Charsets.UTF_8)?.use { it.readText() }
                    ?: error("Fichier illisible")
                importBackup(text)
                force()
                message = "Sauvegarde importée : favoris, réglages et santé des chaînes restaurés."
            } catch (e: Exception) {
                message = e.message ?: "Sauvegarde invalide"
            }
        }
    }
    LaunchedEffect(Unit) { focus.requestFocus() }
    BackHandler(onBack = back)

    val m3uList = prefs.cleanM3uUrls
    val epgList = prefs.cleanEpgUrls
    val m3uStatus = statuses.find { it.type == "M3U" }
    val healthStatus = statuses.find { it.type == "HEALTH" }

    Column(
        Modifier.fillMaxSize().padding(28.dp).verticalScroll(rememberScrollState()),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Row(horizontalArrangement = Arrangement.spacedBy(16.dp), verticalAlignment = Alignment.CenterVertically) {
            ActionLabel("← Guide", Modifier.focusRequester(focus), back)
            Text("Paramètres", fontSize = 28.sp, color = Accent)
        }
        Text(
            "$active chaîne(s) actives • $hidden masquée(s) • ${m3uList.size} source(s) M3U • ${epgList.size} source(s) EPG",
            color = Muted
        )
        if (message.isNotEmpty()) Text(message, color = Accent, fontSize = 15.sp)
        healthStatus?.let { st ->
            val time = st.lastSuccess?.let { DateFormat.getDateTimeInstance().format(Date(it)) } ?: "jamais"
            Text(
                "Vérification des chaînes : $time" + (st.error?.takeIf { it.isNotBlank() }?.let { " • $it" } ?: ""),
                color = if (st.error != null && st.lastSuccess == null) Color(0xFFFFC58B) else Muted,
                fontSize = 12.sp
            )
        }

        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            ActionLabel(if (syncing) "Synchronisation en cours…" else "Forcer la mise à jour maintenant", onClick = force)
            ActionLabel("Réinitialiser les chaînes masquées", onClick = reset)
            ActionLabel("Hors ligne masquées : " + if (prefs.hideOffline) "OUI" else "NON") {
                save(prefs.copy(hideOffline = !prefs.hideOffline))
            }
        }

        // --- SECTION PLAYLISTS M3U ---
        Spacer(Modifier.height(4.dp))
        val m3uTime = m3uStatus?.lastSuccess?.let { DateFormat.getDateTimeInstance().format(Date(it)) } ?: "jamais"
        Text("Playlists M3U (${m3uList.size} actives • synchro : $m3uTime)", fontSize = 20.sp, color = Accent)
        if (!m3uStatus?.error.isNullOrBlank()) {
            Text("Note synchro M3U : ${m3uStatus?.error}", color = Color(0xFFFFC58B), fontSize = 13.sp)
        }

        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.Bottom) {
            Box(Modifier.weight(1f)) {
                UrlField("Ajouter une source M3U (nombre illimité, doublons éliminés automatiquement)", newM3u) { newM3u = it }
            }
            ActionLabel("+ Ajouter M3U") {
                val candidate = newM3u.trim()
                if (candidate.isEmpty()) {
                    message = "Entrez une URL M3U à ajouter."
                } else {
                    val canon = ChannelDeduplicator.canonicalUrl(candidate)
                    if (m3uList.any { ChannelDeduplicator.canonicalUrl(it) == canon }) {
                        message = "Cette source M3U est déjà présente (doublon ignoré)."
                    } else {
                        message = runCatching {
                            save(prefs.copy(m3uUrls = listOf(candidate) + m3uList))
                            newM3u = ""
                            force()
                            "Source M3U ajoutée et synchronisation lancée."
                        }.getOrElse { it.message ?: "URL M3U invalide" }
                    }
                }
            }
        }

        Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            ActionLabel("Tout (${DefaultSources.m3uUrls.size} FR+EN+CA+US)") {
                runCatching { save(prefs.copy(m3uUrls = DefaultSources.m3uUrls)); force(); message = "Toutes les sources par défaut restaurées." }
            }
            ActionLabel("Canada + Français (${DefaultSources.canadaFrenchM3uUrls.size})") {
                runCatching { save(prefs.copy(m3uUrls = DefaultSources.canadaFrenchM3uUrls)); force(); message = "Sources Canada + Français sélectionnées." }
            }
            ActionLabel("Léger (${DefaultSources.lightNorthAmericaM3uUrls.size})") {
                runCatching { save(prefs.copy(m3uUrls = DefaultSources.lightNorthAmericaM3uUrls)); force(); message = "Sources légères sélectionnées." }
            }
            if (m3uList.size > 10) {
                ActionLabel(if (showAllM3u) "Réduire la liste" else "Voir les ${m3uList.size} sources") {
                    showAllM3u = !showAllM3u
                }
            }
        }

        val displayedM3u = if (showAllM3u) m3uList else m3uList.take(10)
        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            displayedM3u.forEachIndexed { idx, url ->
                Row(
                    Modifier.fillMaxWidth().background(Panel).padding(horizontal = 12.dp, vertical = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Text("${idx + 1}.", color = Muted, fontSize = 13.sp, modifier = Modifier.width(34.dp))
                    Text(url, color = Color.White, fontSize = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis, modifier = Modifier.weight(1f))
                    if (m3uList.size > 1) {
                        ActionLabel("Supprimer") {
                            val updated = m3uList.filterNot { it == url }
                            message = runCatching { save(prefs.copy(m3uUrls = updated)); "Source M3U supprimée." }
                                .getOrElse { it.message ?: "Erreur" }
                        }
                    }
                }
            }
            if (!showAllM3u && m3uList.size > 10) {
                Text("… et ${m3uList.size - 10} autre(s) source(s) M3U active(s).", color = Muted, fontSize = 13.sp)
            }
        }

        // --- SECTION SOURCES EPG (GUIDE TV) ---
        Spacer(Modifier.height(6.dp))
        Text("Sources EPG / Horaire des émissions (${epgList.size} actives)", fontSize = 20.sp, color = Accent)

        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp), verticalAlignment = Alignment.Bottom) {
            Box(Modifier.weight(1f)) {
                UrlField("Ajouter une source EPG XMLTV (.xml ou .xml.gz)", newEpg) { newEpg = it }
            }
            ActionLabel("+ Ajouter EPG") {
                val candidate = newEpg.trim()
                if (candidate.isEmpty()) {
                    message = "Entrez une URL EPG à ajouter."
                } else {
                    val canon = ChannelDeduplicator.canonicalUrl(candidate)
                    if (epgList.any { ChannelDeduplicator.canonicalUrl(it) == canon }) {
                        message = "Cette source EPG est déjà présente."
                    } else {
                        message = runCatching {
                            save(prefs.copy(epgUrls = epgList + candidate))
                            newEpg = ""
                            force()
                            "Source EPG ajoutée et synchronisation lancée."
                        }.getOrElse { it.message ?: "URL EPG invalide" }
                    }
                }
            }
            ActionLabel("EPG par défaut (${DefaultSources.epgUrls.size})") {
                runCatching { save(prefs.copy(epgUrls = DefaultSources.epgUrls)); force(); message = "Sources EPG par défaut restaurées." }
            }
        }

        Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
            epgList.forEach { url ->
                val st = statuses.find { it.type == "EPG:$url" }
                val time = st?.lastSuccess?.let { DateFormat.getDateTimeInstance().format(Date(it)) } ?: "en attente"
                val shortName = url.substringAfterLast('/')
                Row(
                    Modifier.fillMaxWidth().background(Panel).padding(horizontal = 12.dp, vertical = 8.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(10.dp)
                ) {
                    Column(Modifier.weight(1f)) {
                        Text(shortName, color = Color.White, fontSize = 14.sp, maxLines = 1, overflow = TextOverflow.Ellipsis)
                        Text(
                            "$url • $time" + (st?.error?.let { " • $it" } ?: ""),
                            color = if (st?.error != null) Color(0xFFFFC58B) else Muted,
                            fontSize = 12.sp, maxLines = 1, overflow = TextOverflow.Ellipsis
                        )
                    }
                    ActionLabel("Supprimer") {
                        message = runCatching { save(prefs.copy(epgUrls = epgList.filterNot { it == url })); "Source EPG supprimée." }
                            .getOrElse { it.message ?: "Erreur" }
                    }
                }
            }
        }

        // --- SECTION APERÇU VIDÉO ---
        Spacer(Modifier.height(6.dp))
        Text("Aperçu vidéo du guide", fontSize = 20.sp, color = Accent)
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            ActionLabel(if (prefs.previewMuted) "Son de l'aperçu : COUPÉ" else "Son de l'aperçu : ACTIVÉ (${prefs.previewVolume} %)") {
                save(prefs.copy(previewMuted = !prefs.previewMuted))
            }
            ActionLabel("Aperçu −10 %") {
                save(prefs.copy(previewVolume = (prefs.previewVolume - 10).coerceIn(0, 100)))
            }
            ActionLabel("Aperçu +10 %") {
                save(prefs.copy(previewVolume = (prefs.previewVolume + 10).coerceIn(0, 100)))
            }
        }
        Text("Le réglage s'applique uniquement à l'aperçu; la lecture plein écran garde le volume système.", color = Muted, fontSize = 12.sp)

        // --- SECTION FUSEAU HORAIRE ---
        Spacer(Modifier.height(6.dp))
        Text("Fuseau horaire du guide", fontSize = 20.sp, color = Accent)
        val tzOptions = listOf(
            "auto" to "Automatique (système)",
            "America/Toronto" to "Est Canada (America/Toronto, DST auto)",
            "America/New_York" to "Est US (America/New_York, DST auto)",
            "UTC-05:00" to "GMT-5 / Heure de l'Est fixe (UTC-05:00)",
            "America/Halifax" to "Atlantique (America/Halifax)",
            "America/Winnipeg" to "Centre (America/Winnipeg)",
            "America/Edmonton" to "Montagnes (America/Edmonton)",
            "America/Vancouver" to "Pacifique (America/Vancouver)",
            "UTC" to "UTC",
            "Europe/Paris" to "Europe/Paris"
        )
        val tzLabel = tzOptions.firstOrNull { it.first == prefs.timeZone }?.second ?: prefs.timeZone
        Text("Actuel : $tzLabel", color = Muted, fontSize = 13.sp)
        Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
            tzOptions.forEach { (id, label) ->
                val selected = prefs.timeZone == id
                ActionLabel((if (selected) "✓ " else "") + label) { save(prefs.copy(timeZone = id)) }
            }
        }
        Text("Les heures du guide sont affichées dans ce fuseau (pas l'heure d'origine du pays de la chaîne).", color = Muted, fontSize = 12.sp)

        // --- SECTION LANGUE ---
        Spacer(Modifier.height(6.dp))
        Text("Langue de l'application / App language", fontSize = 20.sp, color = Accent)
        val langOptions = listOf("auto" to "Automatique (système)", "en" to "English (default fallback)", "fr" to "Français")
        val langLabel = langOptions.firstOrNull { it.first == prefs.language }?.second ?: prefs.language
        Text("Actuelle : $langLabel", color = Muted, fontSize = 13.sp)
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            langOptions.forEach { (id, label) ->
                val selected = prefs.language == id
                ActionLabel((if (selected) "✓ " else "") + label) { save(prefs.copy(language = id)); message = if (id == "fr") "Langue mise à jour." else "Language updated." }
            }
        }
        Text("Automatique : langue du système; en cas de doute, l'anglais est utilisé / System language; English by default when uncertain.", color = Muted, fontSize = 12.sp)

        // --- SECTION SAUVEGARDE ---
        Spacer(Modifier.height(6.dp))
        Text("Sauvegarde et restauration", fontSize = 20.sp, color = Accent)
        Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            ActionLabel("Exporter sauvegarde") {
                scope.launch {
                    try {
                        pendingExport = exportBackup()
                        createBackup.launch("autoiptv-sauvegarde.txt")
                    } catch (e: Exception) {
                        message = e.message ?: "Export impossible"
                    }
                }
            }
            ActionLabel("Importer sauvegarde") { openBackup.launch(arrayOf("text/plain", "*/*")) }
        }
        Text("Format texte compatible PC : sources, préférences, favoris et état de santé des flux.", color = Muted, fontSize = 12.sp)

        // --- SECTION APPLICATION ---
        Spacer(Modifier.height(6.dp))
        Text("Application", fontSize = 20.sp, color = Accent)
        Text("Version installée : ${BuildConfig.VERSION_NAME} (${BuildConfig.VERSION_CODE})", color = Muted, fontSize = 14.sp)
        if (updateConfigured) {
            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                ActionLabel("Vérifier la mise à jour APK", onClick = checkUpdate)
                if (update != null) ActionLabel("Télécharger et installer ${update.versionName}", onClick = installUpdate)
            }
            if (updateMessage != null) Text(updateMessage, color = Muted)
            Text("Vérification automatique au démarrage via GitHub Releases.", color = Muted, fontSize = 12.sp)
        } else Text("Mises à jour APK : manifeste non configuré.", color = Muted)
        Text("Aucun compte • Aucune télémétrie • Sources publiques modifiables", color = Muted)
    }
}

@Composable private fun UrlField(label: String, value: String, change: (String) -> Unit) {
    var focused by remember { mutableStateOf(false) }
    Column(verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Text(label, color = Muted, fontSize = 13.sp)
        BasicTextField(
            value, change, singleLine = true,
            textStyle = TextStyle(color = Color.White, fontSize = 16.sp),
            cursorBrush = SolidColor(Accent),
            modifier = Modifier.fillMaxWidth().onFocusChanged { focused = it.isFocused }
                .background(Panel).border(2.dp, if (focused) Accent else Color.Transparent).padding(12.dp)
        )
    }
}

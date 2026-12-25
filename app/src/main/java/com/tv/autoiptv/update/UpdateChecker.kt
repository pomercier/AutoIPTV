package com.tv.autoiptv.update

import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.provider.Settings
import androidx.core.content.FileProvider
import com.tv.autoiptv.BuildConfig
import com.tv.autoiptv.data.remote.Network
import com.tv.autoiptv.data.remote.LimitedInput
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.json.JSONObject
import java.io.File
import java.security.MessageDigest

data class Update(val versionCode: Long, val versionName: String, val url: String, val sha256: String)
class UpdateChecker(private val context: Context) {
    val configured get() = BuildConfig.UPDATE_MANIFEST_URL.isNotBlank()
    suspend fun check(): Update? = withContext(Dispatchers.IO) {
        if (!configured) return@withContext null
        Network.syncClient.newCall(Network.request(BuildConfig.UPDATE_MANIFEST_URL)).execute().use { r ->
            check(r.isSuccessful && r.request.url.isHttps) { "Manifeste inaccessible" }
            val body = r.body ?: error("Manifeste vide")
            val obj = JSONObject(LimitedInput(body.byteStream(), 64 * 1024L).reader().readText())
            val update = Update(
                obj.getLong("versionCode"),
                obj.optString("versionName", obj.getLong("versionCode").toString()),
                obj.getString("apkUrl"),
                obj.getString("sha256").lowercase()
            )
            require(update.url.startsWith("https://") && update.sha256.matches(Regex("[a-f0-9]{64}"))) { "Manifeste invalide" }
            update.takeIf { it.versionCode > BuildConfig.VERSION_CODE }
        }
    }
    @Suppress("DEPRECATION")
    suspend fun download(update: Update): File = withContext(Dispatchers.IO) {
        val dir = File(context.cacheDir, "updates").apply { mkdirs() }
        val tmp = File(dir, "download-pending.apk"); val apk = File(dir, "update.apk")
        try {
            val digest = MessageDigest.getInstance("SHA-256")
            Network.syncClient.newCall(Network.request(update.url)).execute().use { r ->
                check(r.isSuccessful && r.request.url.isHttps) { "Téléchargement APK impossible" }
                val body = r.body ?: error("APK vide")
                LimitedInput(body.byteStream(), 200L * 1024 * 1024).use { input ->
                    tmp.outputStream().use { output ->
                        val buf = ByteArray(64 * 1024)
                        while (true) { val n = input.read(buf); if (n < 0) break; digest.update(buf, 0, n); output.write(buf, 0, n) }
                    }
                }
            }
            check(digest.digest().joinToString("") { "%02x".format(it) } == update.sha256) { "SHA-256 incorrect" }
            val pm = context.packageManager
            val current = pm.getPackageInfo(context.packageName, PackageManager.GET_SIGNING_CERTIFICATES)
            val candidate = pm.getPackageArchiveInfo(tmp.absolutePath, PackageManager.GET_SIGNING_CERTIFICATES) ?: error("APK illisible")
            check(candidate.packageName == context.packageName && candidate.longVersionCode == update.versionCode && candidate.longVersionCode > current.longVersionCode) { "Identité/version APK incorrecte" }
            check(candidate.signingInfo?.apkContentsSigners?.toSet() == current.signingInfo?.apkContentsSigners?.toSet() && candidate.signingInfo?.apkContentsSigners?.isNotEmpty() == true) { "Signature APK différente" }
            check(tmp.renameTo(apk)) { "Impossible de finaliser le téléchargement" }
            apk
        } finally { tmp.delete() }
    }
    fun install(apk: File): Boolean {
        if (!context.packageManager.canRequestPackageInstalls()) {
            context.startActivity(Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:${context.packageName}")).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            return false
        }
        val uri = FileProvider.getUriForFile(context, "${context.packageName}.files", apk)
        context.startActivity(Intent(Intent.ACTION_VIEW).setDataAndType(uri, "application/vnd.android.package-archive")
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK))
        return true
    }
}

package com.tv.autoiptv.worker

import android.content.Context
import androidx.work.*
import com.tv.autoiptv.IptvApplication
import kotlinx.coroutines.CancellationException
import java.util.concurrent.TimeUnit

class SyncM3uWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result = try {
        (applicationContext as IptvApplication).repository.syncM3u()
        WorkScheduler.enqueueHealth(applicationContext)
        Result.success()
    } catch (e: CancellationException) { throw e } catch (_: Exception) { if (runAttemptCount < 4) Result.retry() else Result.failure() }
}
class SyncEpgWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result = try {
        (applicationContext as IptvApplication).repository.syncEpg(); Result.success()
    } catch (e: CancellationException) { throw e } catch (_: Exception) { if (runAttemptCount < 4) Result.retry() else Result.failure() }
}
class HealthCheckWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {
    override suspend fun doWork(): Result = try {
        (applicationContext as IptvApplication).repository.checkStreams(); Result.success()
    } catch (e: CancellationException) { throw e } catch (_: Exception) { if (runAttemptCount < 2) Result.retry() else Result.failure() }
}
object WorkScheduler {
    const val MANUAL = "sync-now"
    const val HEALTH = "health-check"
    private val constraints = Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build()
    fun schedule(context: Context) {
        val wm = WorkManager.getInstance(context)
        wm.enqueueUniquePeriodicWork("m3u-12h", ExistingPeriodicWorkPolicy.KEEP,
            PeriodicWorkRequestBuilder<SyncM3uWorker>(12, TimeUnit.HOURS).setConstraints(constraints).build())
        wm.enqueueUniquePeriodicWork("epg-24h", ExistingPeriodicWorkPolicy.KEEP,
            PeriodicWorkRequestBuilder<SyncEpgWorker>(24, TimeUnit.HOURS).setConstraints(constraints).build())
        wm.enqueueUniquePeriodicWork("health-6h", ExistingPeriodicWorkPolicy.KEEP,
            PeriodicWorkRequestBuilder<HealthCheckWorker>(6, TimeUnit.HOURS).setConstraints(constraints).build())
    }
    fun enqueueHealth(context: Context) {
        WorkManager.getInstance(context).enqueueUniqueWork(HEALTH, ExistingWorkPolicy.KEEP,
            OneTimeWorkRequestBuilder<HealthCheckWorker>().setConstraints(constraints).build())
    }
    fun force(context: Context) {
        val wm = WorkManager.getInstance(context)
        // Run M3U and EPG in parallel; M3U worker enqueues health after channels are saved.
        wm.enqueueUniqueWork("$MANUAL-m3u", ExistingWorkPolicy.REPLACE,
            OneTimeWorkRequestBuilder<SyncM3uWorker>().setConstraints(constraints).build())
        wm.enqueueUniqueWork("$MANUAL-epg", ExistingWorkPolicy.REPLACE,
            OneTimeWorkRequestBuilder<SyncEpgWorker>().setConstraints(constraints).build())
    }

    fun ensureInitialSync(context: Context) {
        val prefs = context.getSharedPreferences("autoiptv", Context.MODE_PRIVATE)
        if (prefs.getBoolean("initialSyncRequested", false)) return
        prefs.edit().putBoolean("initialSyncRequested", true).apply()
        force(context)
    }
}

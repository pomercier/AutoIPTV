package com.tv.autoiptv

import android.graphics.ImageFormat
import android.media.ImageReader
import android.net.Uri
import android.os.Handler
import android.os.HandlerThread
import androidx.media3.common.util.UnstableApi
import androidx.room.Room
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tv.autoiptv.data.local.Channel
import com.tv.autoiptv.data.local.IptvDatabase
import com.tv.autoiptv.player.ExoPlayerManager
import com.tv.autoiptv.player.StreamHealthTracker
import kotlinx.coroutines.*
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.util.concurrent.atomic.AtomicInteger

@RunWith(AndroidJUnit4::class)
@UnstableApi
class PlaybackDeviceTest {
    @Test fun rendersVideoAndRecoversAfterRapidReplacement() = runBlocking {
        val instrumentation = InstrumentationRegistry.getInstrumentation()
        val context = instrumentation.targetContext
        val file = File(context.cacheDir, "autoiptv-instrumented-fixture.mp4")
        instrumentation.context.assets.open("playback_fixture.mp4").use { input -> file.outputStream().use { input.copyTo(it) } }
        val database = Room.inMemoryDatabaseBuilder(context, IptvDatabase::class.java).build()
        val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main)
        val writes = CoroutineScope(SupervisorJob() + Dispatchers.IO)
        val good = Channel("test-good", "Test vidéo", "", "", "Test", Uri.fromFile(file).toString(), failCount = 2)
        val bad = good.copy(id = "test-bad", url = Uri.fromFile(File(context.cacheDir, "missing-autoiptv-test.mp4")).toString(), failCount = 0)
        database.dao().putChannels(listOf(good, bad))
        val manager = ExoPlayerManager(context, scope, StreamHealthTracker(database.dao(), writes))
        val imageThread = HandlerThread("video-test-consumer").apply { start() }
        val frames = AtomicInteger()
        // PRIVATE images can be received without a CPU copy; drain the queue continuously.
        val reader = ImageReader.newInstance(320, 180, ImageFormat.PRIVATE, 3)
        reader.setOnImageAvailableListener({ r -> r.acquireLatestImage()?.use { frames.incrementAndGet() } }, Handler(imageThread.looper))
        try {
            withContext(Dispatchers.Main) {
                val old = manager.open(bad) { it.setVideoSurface(reader.surface); it.volume = 0f }
                val newSession = manager.open(good) { it.setVideoSurface(reader.surface); it.volume = 0f }
                assertNotNull(newSession)
                if (old != null) manager.release(old)
            }
            withTimeout(8000) {
                while (manager.state.value.message != null || frames.get() < 3) delay(50)
            }
            withTimeout(7000) {
                while (database.dao().channel(good.id)?.failCount != 0) delay(100)
            }
            assertEquals(0, database.dao().channel(bad.id)?.failCount)
            assertTrue(frames.get() >= 3)
        } finally {
            withContext(Dispatchers.Main) { manager.release() }
            scope.cancel(); writes.cancel(); reader.close(); imageThread.quitSafely()
            database.close(); file.delete()
        }
    }
}

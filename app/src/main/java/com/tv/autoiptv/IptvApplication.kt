package com.tv.autoiptv

import android.app.Application
import androidx.room.Room
import com.tv.autoiptv.data.local.IptvDatabase
import com.tv.autoiptv.data.repository.IptvRepository
import com.tv.autoiptv.data.repository.Settings
import com.tv.autoiptv.worker.WorkScheduler

class IptvApplication : Application() {
    val settings by lazy { Settings(this) }
    val repository by lazy {
        IptvRepository(
            Room.databaseBuilder(this, IptvDatabase::class.java, "autoiptv.db")
                .fallbackToDestructiveMigration()
                .build(),
            settings
        )
    }
    override fun onCreate() { super.onCreate(); WorkScheduler.schedule(this); WorkScheduler.ensureInitialSync(this) }
}

package com.tv.autoiptv.data.local

import androidx.room.*

@Entity(indices = [Index("category"), Index("country"), Index("language"), Index("epgSource", "epgId")])
data class Channel(
    @PrimaryKey val id: String, val name: String, val tvgId: String, val logo: String,
    val category: String, val url: String, val userAgent: String = "", val referrer: String = "",
    val mimeType: String = "", val favorite: Boolean = false, val failCount: Int = 0,
    val lastFailedAt: Long? = null, val active: Boolean = true, val epgSource: String? = null,
    val epgId: String? = null, val country: String = "", val language: String = ""
)
@Entity data class Category(@PrimaryKey val name: String)
@Entity(primaryKeys = ["source", "generation", "id", "normalized"])
data class EpgAlias(val source: String, val generation: String, val id: String, val normalized: String)
@Entity(primaryKeys = ["source", "generation", "epgId", "start"], indices = [Index("source", "generation", "epgId", "end"), Index("end")])
data class Program(val source: String, val generation: String, val epgId: String, val start: Long, val end: Long, val title: String, val description: String = "")
@Entity data class EpgFeed(@PrimaryKey val source: String, val generation: String)
@Entity data class SyncStatus(@PrimaryKey val type: String, val lastSuccess: Long? = null, val error: String? = null)


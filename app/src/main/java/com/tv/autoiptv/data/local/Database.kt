package com.tv.autoiptv.data.local

import androidx.room.*
import kotlinx.coroutines.flow.Flow

@Dao interface IptvDao {
    @Query("SELECT * FROM Channel WHERE active=1 ORDER BY name COLLATE NOCASE") fun channels(): Flow<List<Channel>>
    @Query("SELECT * FROM Channel") suspend fun allChannels(): List<Channel>
    @Query("SELECT * FROM Channel WHERE id=:id") suspend fun channel(id: String): Channel?
    @Query("SELECT * FROM Category ORDER BY name COLLATE NOCASE") fun categories(): Flow<List<Category>>
    @Insert(onConflict = OnConflictStrategy.REPLACE) suspend fun putChannels(rows: List<Channel>)
    @Insert(onConflict = OnConflictStrategy.REPLACE) suspend fun putCategories(rows: List<Category>)
    @Query("DELETE FROM Category") suspend fun clearCategories()
    @Query("UPDATE Channel SET active=0") suspend fun deactivateChannels()
    @Query("UPDATE Channel SET favorite=NOT favorite WHERE id=:id") suspend fun toggleFavorite(id: String)
    @Query("UPDATE Channel SET failCount=failCount+1,lastFailedAt=:now,active=CASE WHEN failCount+1>=2 THEN 0 ELSE active END WHERE id=:id AND url=:url") suspend fun fail(id: String, url: String, now: Long)
    @Query("UPDATE Channel SET failCount=:count,lastFailedAt=CASE WHEN :count=0 THEN NULL ELSE :now END,active=CASE WHEN :count=0 THEN 1 WHEN :count>=2 THEN 0 ELSE active END WHERE id=:id AND url=:url") suspend fun setHealth(id: String, url: String, count: Int, now: Long)
    @Query("UPDATE Channel SET favorite=:favorite,failCount=:count,lastFailedAt=:lastFailedAt,active=CASE WHEN :count>=2 THEN 0 WHEN active=1 THEN 1 WHEN failCount>=2 THEN 1 ELSE active END WHERE (id=:id AND url=:url) OR url=:url") suspend fun applyBackupState(id: String, url: String, favorite: Boolean, count: Int, lastFailedAt: Long?)
    @Query("UPDATE Channel SET failCount=0,active=1 WHERE id=:id AND url=:url") suspend fun success(id: String, url: String)
    @Query("UPDATE Channel SET failCount=0,lastFailedAt=NULL,active=CASE WHEN failCount>=2 THEN 1 ELSE active END") suspend fun resetHealth()
    @Query("UPDATE Channel SET failCount=0,lastFailedAt=NULL WHERE id IN (:ids)") suspend fun clearHealth(ids: List<String>)
    @Query("SELECT COUNT(*) FROM Channel WHERE active=0 AND failCount>=2") fun inactiveCount(): Flow<Int>
    @Query("UPDATE Channel SET epgSource=:source,epgId=:epgId WHERE id=:id") suspend fun link(id: String, source: String?, epgId: String?)
    @Insert(onConflict = OnConflictStrategy.REPLACE) suspend fun putAliases(rows: List<EpgAlias>)
    @Insert(onConflict = OnConflictStrategy.REPLACE) suspend fun putPrograms(rows: List<Program>)
    @Insert(onConflict = OnConflictStrategy.REPLACE) suspend fun putFeed(feed: EpgFeed)
    @Query("SELECT EpgAlias.* FROM EpgAlias JOIN EpgFeed ON EpgAlias.source=EpgFeed.source AND EpgAlias.generation=EpgFeed.generation") suspend fun aliases(): List<EpgAlias>
    @Query("DELETE FROM Program WHERE source=:source AND generation!=:generation") suspend fun prunePrograms(source: String, generation: String)
    @Query("DELETE FROM EpgAlias WHERE source=:source AND generation!=:generation") suspend fun pruneAliases(source: String, generation: String)
    @Query("DELETE FROM Program WHERE source=:source AND generation=:generation") suspend fun discardPrograms(source: String, generation: String)
    @Query("DELETE FROM EpgAlias WHERE source=:source AND generation=:generation") suspend fun discardAliases(source: String, generation: String)
    @Query("DELETE FROM Program WHERE end<:cutoff") suspend fun purge(cutoff: Long)
    @Query("SELECT Program.* FROM Program JOIN EpgFeed ON Program.source=EpgFeed.source AND Program.generation=EpgFeed.generation WHERE Program.end>:start AND Program.start<:end AND EXISTS(SELECT 1 FROM Channel WHERE Channel.active=1 AND Channel.epgSource=Program.source AND Channel.epgId=Program.epgId) ORDER BY Program.start")
    fun programs(start: Long, end: Long): Flow<List<Program>>
    @Query("SELECT * FROM EpgFeed") suspend fun feeds(): List<EpgFeed>
    @Query("DELETE FROM EpgFeed WHERE source=:source") suspend fun deleteFeed(source: String)
    @Insert(onConflict = OnConflictStrategy.REPLACE) suspend fun putStatus(status: SyncStatus)
    @Query("SELECT * FROM SyncStatus") fun statuses(): Flow<List<SyncStatus>>
    @Query("SELECT * FROM SyncStatus WHERE type=:type") suspend fun status(type: String): SyncStatus?
}
@Database(entities = [Channel::class, Category::class, EpgAlias::class, Program::class, EpgFeed::class, SyncStatus::class], version = 2, exportSchema = false)
abstract class IptvDatabase : RoomDatabase() { abstract fun dao(): IptvDao }

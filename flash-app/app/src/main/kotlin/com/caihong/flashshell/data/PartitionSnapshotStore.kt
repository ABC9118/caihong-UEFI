package com.caihong.flashshell.data

import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * 分区快照持久缓存（批1；PLAN-01 §1）。
 *
 * 慢的根因：LivePartitionSource.readPartitionSnapshot 每次全量跑
 * by-name 142 节点枚举 + root 域大小 + 六张 GPT sgdisk --print + NTFS 签名探测，
 * 首页/分区表页/部署页/搜索各自触发。
 *
 * 本对象只持久化 live 快照本体（[LivePartitionSource.PartitionSnapshot]），
 * 上层读数（HomeReading/PartitionReading）的进程内缓存口径不变。
 *
 * 行为约定：
 * · 冷启动：先回持久快照（秒开），后台照常刷新替换（stale-while-revalidate）。
 * · 手动刷新：各页刷新按钮触发全量重探，成功才覆盖快照。
 * · 事务失效：缩容/分区事务提交后 invalidate()，下次进页自动重探
 *   （这是唯一自动失效条件；其余情况只由用户手动刷新）。
 * · 快照过期不报错：UI 如实显示缓存时间，刷新按钮常驻。
 *
 * 落盘：filesDir/partition-snapshot.json（单文件，原子替换写）。
 * 纯 JVM 编解码部分可单测；文件 IO 由调用方注入 File。
 */
object PartitionSnapshotStore {

    /** 快照时间戳（UTC 毫秒）。 */
    data class Stamped(
        val snapshot: LivePartitionSource.PartitionSnapshot,
        val atMillis: Long,
    )

    /** 进程内单例：冷启动即回，重进零等待（跨文件写入口共享）。 */
    @Volatile
    var latest: Stamped? = null

    /** 事务失效标记：置位后下次读取强制重探（批2 事务提交后调用）。 */
    @Volatile
    var invalidated: Boolean = false

    /** 读快照：内存优先；内存缺失时回落持久文件（冷启动路径）。 */
    fun load(file: File): Stamped? {
        latest?.let { return it }
        val persisted = decode(file) ?: return null
        latest = persisted
        return persisted
    }

    /**
     * 全量重探并覆盖快照。live 读取失败（空快照）不覆盖持久缓存，
     * 保留上一次真实数据（如实：旧快照好于空数据）。
     */
    fun refresh(file: File): Stamped? {
        val snapshot = LivePartitionSource.readPartitionSnapshot()
        if (snapshot.entries.isEmpty()) return latest
        val stamped = Stamped(snapshot, System.currentTimeMillis())
        latest = stamped
        encode(file, stamped)
        invalidated = false
        return stamped
    }

    /** 事务失效：清内存+清文件，下次读取强制重探。 */
    fun invalidate(file: File) {
        latest = null
        invalidated = true
        runCatching { if (file.isFile) file.delete() }
    }

    // ---- 纯编解码（JVM 可测） ----

    fun encode(file: File, stamped: Stamped) {
        val tmp = File(file.parentFile, file.name + ".tmp")
        tmp.writeText(toJson(stamped).toString())
        if (!tmp.renameTo(file)) {
            tmp.copyTo(file, overwrite = true)
            tmp.delete()
        }
    }

    fun decode(file: File): Stamped? {
        if (!file.isFile) return null
        return runCatching { fromJson(JSONObject(file.readText())) }.getOrNull()
    }

    fun toJson(stamped: Stamped): JSONObject = JSONObject().apply {
        put("at_ms", stamped.atMillis)
        put("entries", JSONArray().apply {
            stamped.snapshot.entries.forEach { e ->
                put(JSONObject().apply {
                    put("alias", e.alias)
                    put("target", e.target)
                    put("size_bytes", e.sizeBytes)
                    put("type_code", e.typeCode)
                    e.gptStartSector?.let { put("gpt_start", it) }
                    e.gptEndSector?.let { put("gpt_end", it) }
                    e.sectorBytes?.let { put("sector_bytes", it) }
                    e.filesystem?.let { put("filesystem", it) }
                })
            }
        })
        put("tables", JSONArray().apply {
            stamped.snapshot.tables.forEach { t ->
                put(JSONObject().apply {
                    put("disk_name", t.diskName)
                    put("disk_size_text", t.diskSizeText)
                    put("sector_size_text", t.sectorSizeText)
                    put("total_entries", t.totalEntries)
                    put("free_tail_text", t.freeTailText)
                    put("total_sectors", t.totalSectors)
                    put("sector_bytes", t.sectorBytes)
                    put("first_usable_sector", t.firstUsableSector)
                    put("last_usable_sector", t.lastUsableSector)
                    put("free_sectors", t.freeSectors)
                    put("entries", JSONArray().apply {
                        t.entries.forEach { g ->
                            put(JSONObject().apply {
                                put("index", g.index)
                                put("start_sector", g.startSector)
                                put("end_sector", g.endSector)
                                put("size_text", g.sizeText)
                                put("code", g.code)
                                put("name", g.name)
                            })
                        }
                    })
                })
            }
        })
    }

    fun fromJson(obj: JSONObject): Stamped? = runCatching {
        val at = obj.getLong("at_ms")
        val entriesArr = obj.getJSONArray("entries")
        val entries = (0 until entriesArr.length()).map { i ->
            val o = entriesArr.getJSONObject(i)
            LivePartitionSource.ByNameEntry(
                alias = o.getString("alias"),
                target = o.getString("target"),
                sizeBytes = o.getLong("size_bytes"),
                typeCode = o.optString("type_code", ""),
                gptStartSector = if (o.has("gpt_start")) o.getLong("gpt_start") else null,
                gptEndSector = if (o.has("gpt_end")) o.getLong("gpt_end") else null,
                sectorBytes = if (o.has("sector_bytes")) o.getLong("sector_bytes") else null,
                filesystem = if (o.has("filesystem")) o.getString("filesystem") else null,
            )
        }
        val tablesArr = obj.getJSONArray("tables")
        val tables = (0 until tablesArr.length()).map { i ->
            val t = tablesArr.getJSONObject(i)
            val gEntriesArr = t.getJSONArray("entries")
            LivePartitionSource.GptSummary(
                diskSizeText = t.getString("disk_size_text"),
                sectorSizeText = t.getString("sector_size_text"),
                totalEntries = t.getInt("total_entries"),
                freeTailText = t.getString("free_tail_text"),
                entries = (0 until gEntriesArr.length()).map { j ->
                    val g = gEntriesArr.getJSONObject(j)
                    LivePartitionSource.GptEntry(
                        index = g.getInt("index"),
                        startSector = g.getLong("start_sector"),
                        endSector = g.getLong("end_sector"),
                        sizeText = g.getString("size_text"),
                        code = g.getString("code"),
                        name = g.getString("name"),
                    )
                },
                diskName = t.getString("disk_name"),
                totalSectors = t.getLong("total_sectors"),
                sectorBytes = t.getLong("sector_bytes"),
                firstUsableSector = t.getLong("first_usable_sector"),
                lastUsableSector = t.getLong("last_usable_sector"),
                freeSectors = t.getLong("free_sectors"),
            )
        }
        Stamped(LivePartitionSource.PartitionSnapshot(entries, tables), at)
    }.getOrNull()
}

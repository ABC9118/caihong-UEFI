package com.caihong.flashshell.data

import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * 缩容/分区事务日志（批1 建档，批2 缩容事务写入）。
 *
 * 部署页组 B 门控的第二信号：journal 存在且阶段完整 = 本机已执行过缩容分区。
 * 第一信号=分区表布局（[DeployGate]），两信号任一命中即开放，冲突以分区表为准。
 *
 * 落盘：filesDir/shrink-journal.json（单文件，原子替换写）。
 * 阶段序（批2 事务口径，PLAN-02 §3）：
 * probe_ok → shrink_start → resize_returned → volume_verified →
 * gpt_backup → gpt_write → gpt_committed → done
 */
object ShrinkJournal {

    /** 事务完成阶段（GPT 主备双写+回读校验通过）。 */
    const val STAGE_DONE = "done"

    /** 单阶段记录：名称 + UTC 毫秒时间戳。 */
    data class Stage(val name: String, val atMillis: Long)

    data class Journal(
        val targetBytes: Long,
        val stages: List<Stage>,
        val updatedAtMillis: Long,
    ) {
        /** 事务完整=最终阶段 done 存在。 */
        val complete: Boolean get() = stages.any { it.name == STAGE_DONE }

        fun toJson(): JSONObject = JSONObject().apply {
            put("target_bytes", targetBytes)
            put("updated_at_ms", updatedAtMillis)
            put("stages", JSONArray().apply {
                stages.forEach { stage ->
                    put(JSONObject().apply {
                        put("name", stage.name)
                        put("at_ms", stage.atMillis)
                    })
                }
            })
        }

        companion object {
            /** 解码；格式非法/字段缺失 = null（调用方按无 journal 处理）。 */
            fun fromJson(obj: JSONObject): Journal? = runCatching {
                val target = obj.getLong("target_bytes")
                val updated = obj.getLong("updated_at_ms")
                val arr = obj.getJSONArray("stages")
                val stages = (0 until arr.length()).map { i ->
                    val o = arr.getJSONObject(i)
                    Stage(o.getString("name"), o.getLong("at_ms"))
                }
                Journal(target, stages, updated)
            }.getOrNull()
        }
    }

    /** 读 journal；文件缺失/损坏 = null。 */
    fun load(file: File): Journal? {
        if (!file.isFile) return null
        return runCatching { Journal.fromJson(JSONObject(file.readText())) }.getOrNull()
    }

    /** 原子替换写（临时文件 + rename）；失败抛 IOException，调用方如实报告。 */
    fun save(file: File, journal: Journal) {
        val tmp = File(file.parentFile, file.name + ".tmp")
        tmp.writeText(journal.toJson().toString())
        if (!tmp.renameTo(file)) {
            // rename 失败（跨卷/占用）时退回直接写。
            tmp.copyTo(file, overwrite = true)
            tmp.delete()
        }
    }

    /** 追加阶段（不存在则创建；已存在同名阶段=更新时间戳）。 */
    fun recordStage(file: File, stageName: String, targetBytes: Long): Journal {
        val now = System.currentTimeMillis()
        val current = load(file)
        val stages = current?.stages.orEmpty().filterNot { it.name == stageName } +
            Stage(stageName, now)
        val journal = Journal(
            targetBytes = if (current != null) current.targetBytes else targetBytes,
            stages = stages,
            updatedAtMillis = now,
        )
        save(file, journal)
        return journal
    }
}

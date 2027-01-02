package com.caihong.flashshell.ui.flash

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import com.caihong.flashshell.engine.NativeToolbox
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.designsystem.AtlasPage
import com.caihong.flashshell.ui.designsystem.AtlasSectionLabel
import io.github.neoruaa.glasmio.core.GlasmioTheme
import io.github.neoruaa.glasmio.core.LocalGlassColors
import io.github.neoruaa.glasmio.ui.GlasmioButton
import io.github.neoruaa.glasmio.ui.GlasmioCard
import io.github.neoruaa.glasmio.ui.GlasmioCardTitle
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import kotlin.math.roundToLong

private const val GIB = 1073741824L
private const val WINDOWS_DISK_GUID = "23E38A40-49D6-7D76-A436-D3E752F1A4F6"
private const val SECTOR = 4096L

/** sgdisk --print 里的一行（只保留 userdata 及其后的条目）。 */
data class GptPart(val index: Int, val start: Long, val end: Long, val code: String, val name: String) {
    val bytes: Long get() = (end - start + 1) * SECTOR
}

/** 未分配窗口（扇区闭区间）。 */
data class Gap(val start: Long, val end: Long) {
    val bytes: Long get() = (end - start + 1) * SECTOR
}

private data class DiskModel(val parts: List<GptPart>, val gaps: List<Gap>, val lastUsable: Long)

private fun parseSgdisk(text: String, userdataIndex: Int): DiskModel {
    val re = Regex("^\\s*(\\d+)\\s+(\\d+)\\s+(\\d+)\\s+[\\d.]+\\s*\\S+\\s+([0-9A-Fa-f]{4})\\s*(.*)$")
    var lastUsable = 0L
    Regex("last usable sector is (\\d+)").find(text)?.let { lastUsable = it.groupValues[1].toLong() }
    val all = text.lineSequence().mapNotNull { m ->
        val g = re.find(m) ?: return@mapNotNull null
        GptPart(g.groupValues[1].toInt(), g.groupValues[2].toLong(), g.groupValues[3].toLong(),
            g.groupValues[4], g.groupValues[5].trim())
    }.filter { it.index >= userdataIndex }.sortedBy { it.start }.toList()
    val start = all.firstOrNull { it.index == userdataIndex }?.end?.plus(1) ?: 0L
    val gaps = mutableListOf<Gap>()
    var cur = start
    for (p in all.sortedBy { it.start }) {
        if (p.start > cur) gaps += Gap(cur, p.start - 1)
        if (p.end + 1 > cur) cur = p.end + 1
    }
    if (lastUsable > cur) gaps += Gap(cur, lastUsable)
    return DiskModel(all, gaps, lastUsable)
}

/**
 * 分区管理（DiskGenius 式的精简版）：只显示 userdata 及其后的分区与未分配空间，
 * 支持删除分区、在未分配空间里新建分区（选类型/大小）。
 * 所有改动走 sgdisk(GPT) + parted(BLKPG，让内核立刻看到新节点)；改前自动 sgdisk --backup。
 */
@Composable
fun PartitionManagerScreen(onBack: () -> Unit) {
    val context = LocalContext.current
    val scope = rememberCoroutineScope()
    val tools = remember { NativeToolbox.ensure(context) }
    val disk = "/dev/block/sda"

    var model by remember { mutableStateOf<DiskModel?>(null) }
    var error by remember { mutableStateOf<String?>(null) }
    var busy by remember { mutableStateOf(false) }
    var msg by remember { mutableStateOf<String?>(null) }
    var pendingDelete by remember { mutableStateOf<GptPart?>(null) }

    // 新建分区表单
    var gapIndex by remember { mutableStateOf(0) }
    var typeCode by remember { mutableStateOf("0700") }
    var typeName by remember { mutableStateOf("windows") }
    var sizeGib by remember { mutableLongStateOf(1L) }

    fun reload() {
        scope.launch {
            busy = true
            val m = withContext(Dispatchers.IO) {
                val r = RootExec.run(RootCommand.SgdiskPrintTool(tools.sgdisk, disk))
                if (r is RootResult.Ok) parseSgdisk(r.stdout, 14) else null
            }
            model = m
            error = if (m == null) "读取分区表失败" else null
            busy = false
        }
    }

    LaunchedEffect(Unit) { reload() }

    fun refreshKernel(index: Int, name: String, fs: String, start: Long, end: Long) {
        val parted = "/data/local/tmp/tools/parted"
        RootExec.run(RootCommand.PartedRemove(parted, disk, index))
        RootExec.run(RootCommand.PartedMkPart(parted, disk, name, fs, start, end))
    }

    fun deletePart(p: GptPart) {
        scope.launch {
            busy = true
            pendingDelete = null
            val r = withContext(Dispatchers.IO) {
                RootExec.run(RootCommand.SgdiskBackupGpt(tools.sgdisk, disk, "/data/local/tmp/gpt-before-del-$p.index.bin"))
                val d = RootExec.run(RootCommand.PartedRemove("/data/local/tmp/tools/parted", disk, p.index))
                if (d !is RootResult.Ok) return@withContext "删除失败：${describe(d)}"
                RootExec.run(RootCommand.SgdiskSetDiskGuid(tools.sgdisk, disk, WINDOWS_DISK_GUID))
                null
            }
            msg = r ?: "已删除分区 ${p.index}（${p.name}）"
            busy = false
            reload()
        }
    }

    fun createPart() {
        val gap = model?.gaps?.getOrNull(gapIndex) ?: return
        val wantSectors = (sizeGib * GIB / SECTOR).coerceAtLeast(256L)
        val end = (gap.start + wantSectors - 1).coerceAtMost(gap.end)
        val nextIndex = ((model?.parts?.maxOfOrNull { it.index } ?: 14) + 1)
        val fs = when (typeCode) { "EF00" -> "fat32"; "8300" -> "ext4"; else -> "ntfs" }
        scope.launch {
            busy = true
            val r = withContext(Dispatchers.IO) {
                RootExec.run(RootCommand.SgdiskBackupGpt(tools.sgdisk, disk, "/data/local/tmp/gpt-before-new.bin"))
                val c = RootExec.run(
                    RootCommand.CreateGptPartition(
                        sgdiskPath = tools.sgdisk, diskPath = disk, partitionNumber = nextIndex,
                        firstLba = gap.start, lastLba = end, typeCode = typeCode,
                        partitionName = typeName.ifBlank { "part" },
                    ),
                )
                if (c !is RootResult.Ok) return@withContext "新建失败：${describe(c)}"
                refreshKernel(nextIndex, typeName.ifBlank { "part" }, fs, gap.start, end)
                RootExec.run(RootCommand.SgdiskSetDiskGuid(tools.sgdisk, disk, WINDOWS_DISK_GUID))
                null
            }
            msg = r ?: "已新建分区 $nextIndex（${typeName}，${sizeGib} GiB）"
            busy = false
            reload()
        }
    }

    AtlasPage(title = "分区管理", subtitle = "userdata 之后的 GPT 分区与未分配空间") {
        item(key = "pm-msg") {
            msg?.let {
                Text(it, style = GlasmioTheme.typography.bodyMedium, modifier = Modifier.padding(bottom = 6.dp))
            }
            error?.let {
                Text(it, style = GlasmioTheme.typography.bodyMedium, color = LocalGlassColors.current.secondaryContent)
            }
        }

        item(key = "pm-list-label") { AtlasSectionLabel(text = "分区（userdata 及之后）") }
        item(key = "pm-list") {
            GlasmioCard {
                GlasmioCardTitle(title = "磁盘布局")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    val m = model
                    if (m == null) {
                        Text(if (busy) "正在读取…" else "未读取到分区表", style = GlasmioTheme.typography.bodySmall)
                    } else {
                        m.parts.forEach { p ->
                            Row(Modifier.fillMaxWidth().padding(vertical = 4.dp), verticalAlignment = Alignment.CenterVertically) {
                                Column(Modifier.weight(1f)) {
                                    Text(
                                        "${p.index}  ${p.name.ifBlank { "(无名称)" }}  ·  ${p.code}",
                                        style = GlasmioTheme.typography.bodyMedium,
                                        fontWeight = FontWeight.SemiBold,
                                    )
                                    Text(
                                        "${"%.1f".format(p.bytes / GIB.toDouble())} GiB  ·  扇区 ${p.start}–${p.end}",
                                        style = GlasmioTheme.typography.bodySmall,
                                        color = LocalGlassColors.current.secondaryContent,
                                    )
                                }
                                if (p.index >= 15) {
                                    GlasmioButton(
                                        onClick = { pendingDelete = p },
                                        enabled = !busy,
                                    ) { Text("删除") }
                                }
                            }
                        }
                        Spacer(Modifier.height(6.dp))
                        m.gaps.forEachIndexed { i, g ->
                            Text(
                                "未分配 #$i：${"%.1f".format(g.bytes / GIB.toDouble())} GiB（扇区 ${g.start}–${g.end}）",
                                style = GlasmioTheme.typography.bodySmall,
                                color = LocalGlassColors.current.secondaryContent,
                            )
                        }
                    }
                }
            }
        }

        pendingDelete?.let { p ->
            item(key = "pm-confirm") {
                GlasmioCard {
                    GlasmioCardTitle(title = "确认删除分区 ${p.index}（${p.name}）？")
                    Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                        Text(
                            "删除会清掉该分区上的所有数据（GPT 会先备份到 /data/local/tmp/gpt-before-del-${p.index}.bin）。",
                            style = GlasmioTheme.typography.bodySmall,
                        )
                        Spacer(Modifier.height(8.dp))
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            GlasmioButton(onClick = { deletePart(p) }, enabled = !busy) { Text("确认删除") }
                            GlasmioButton(onClick = { pendingDelete = null }) { Text("取消") }
                        }
                    }
                }
            }
        }

        item(key = "pm-new-label") { AtlasSectionLabel(text = "在未分配空间里新建分区") }
        item(key = "pm-new") {
            GlasmioCard {
                GlasmioCardTitle(title = "新建分区")
                Column(Modifier.padding(start = 16.dp, end = 16.dp, top = 40.dp, bottom = 16.dp)) {
                    val m = model
                    val gaps = m?.gaps.orEmpty()
                    if (gaps.isEmpty()) {
                        Text("没有可用的未分配空间", style = GlasmioTheme.typography.bodySmall)
                    } else {
                        Text(
                            "未分配 #$gapIndex：${"%.1f".format(gaps[gapIndex.coerceIn(0, gaps.size - 1)].bytes / GIB.toDouble())} GiB",
                            style = GlasmioTheme.typography.bodyMedium,
                        )
                        if (gaps.size > 1) {
                            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                                GlasmioButton(onClick = { gapIndex = (gapIndex + 1) % gaps.size }) { Text("换一段") }
                            }
                        }
                        Spacer(Modifier.height(8.dp))
                        Text("类型", style = GlasmioTheme.typography.bodySmall, color = LocalGlassColors.current.secondaryContent)
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            listOf("0700" to "Basic Data", "EF00" to "ESP", "0C01" to "MSR", "8300" to "Linux").forEach { (code, label) ->
                                GlasmioButton(onClick = { typeCode = code; if (typeName.isBlank()) typeName = label }) {
                                    Text(if (typeCode == code) "• $label" else label)
                                }
                            }
                        }
                        Spacer(Modifier.height(8.dp))
                        val maxGib = (gaps[gapIndex.coerceIn(0, gaps.size - 1)].bytes / GIB).coerceAtLeast(1L)
                        if (sizeGib > maxGib) sizeGib = maxGib
                        Text(
                            "大小：$sizeGib GiB（上限 $maxGib GiB）",
                            style = GlasmioTheme.typography.bodyMedium,
                            fontWeight = FontWeight.Bold,
                        )
                        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                            GlasmioButton(onClick = { if (sizeGib > 1) sizeGib = (sizeGib - 1).coerceAtLeast(1) }) { Text("-1") }
                            GlasmioButton(onClick = { if (sizeGib < maxGib) sizeGib += 1 }) { Text("+1") }
                            GlasmioButton(onClick = { sizeGib = maxGib }) { Text("填满") }
                        }
                        Spacer(Modifier.height(6.dp))
                        OutlinedTextField(
                            value = typeName,
                            onValueChange = { typeName = it },
                            label = { Text("分区名（GPT name）") },
                            singleLine = true,
                            modifier = Modifier.fillMaxWidth(),
                        )
                        Spacer(Modifier.height(8.dp))
                        GlasmioButton(
                            onClick = { createPart() },
                            enabled = !busy,
                            modifier = Modifier.fillMaxWidth(),
                        ) { Text(if (busy) "处理中…" else "新建分区") }
                    }
                }
            }
        }

        item(key = "pm-rollback") {
            GlasmioButton(
                onClick = {
                    busy = true
                    scope.launch {
                        val r = withContext(Dispatchers.IO) {
                            RootExec.run(RootCommand.RestoreGptTable(tools.sgdisk, disk, "/data/local/tmp/gpt-before-new.bin"))
                        }
                        msg = if (r is RootResult.Ok) "已从 gpt-before-new.bin 回滚分区表（重启后生效）" else "回滚失败：${describe(r)}"
                        busy = false
                        reload()
                    }
                },
                enabled = !busy,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("回滚上一次 GPT（gpt-before-new.bin）") }
        }

        item(key = "pm-refresh") {
            GlasmioButton(onClick = { reload() }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
                Text(if (busy) "刷新中…" else "刷新分区表")
            }
        }
    }
}

private fun describe(r: RootResult): String = when (r) {
    is RootResult.Failed -> r.message
    is RootResult.Denied -> r.message
    is RootResult.Ok -> "exit ${r.exitCode}"
}

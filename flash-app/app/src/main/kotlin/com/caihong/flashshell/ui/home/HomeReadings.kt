package com.caihong.flashshell.ui.home

import android.content.Context
import android.os.BatteryManager
import android.os.Build
import android.os.StatFs
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import com.caihong.flashshell.data.BuildPropSource
import com.caihong.flashshell.data.MountableVolumeKind
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionSnapshotStore
import com.caihong.flashshell.data.PartitionByName
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.data.PartRole
import com.caihong.flashshell.data.VolumeUsage
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import com.caihong.flashshell.ui.files.FilesystemUsageRepository
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import java.io.File

/**
 * 首页读数单源组装（批 B：读数单源化裁定——五屏同口径消费面批 C/D/E 接同一组装函数；
 * fixup15：构成条角色维度+三 OS 安装状态）。
 *
 * 口径（延续批 1 裁定）：
 * · 型号=ro.vendor.product.oem（原厂值，世界可读通道）；系统版本=ro.build.display.id；
 * · /data=StatFs live（零权限）；Android 版本=Build.VERSION.RELEASE；
 * · GPT 数字=fixture 几何+live proc/sysfs/root-proc 尺寸按分区序号对齐替换（名称/类型码沿用
 *   fixture 如实标注——live 通道无类型信息）；
 * · ESP/Windows「已用」由 FilesystemUsageRepository 异步补齐（复用文件页只读挂载
 *   会话 + df -B1）；基线组装为 null，挂载/读取失败保持 null，UI 如实「暂不可读」，
 *   绝不拿分区大小冒充；
 * · 构成条=HomeMath.roleDonutSegments 角色维度（小分区/super/userdata/ESP/Windows/
 *   Linux/macOS/其他）；当前只确认“发现对应分区”，不凭分区存在声称系统已安装。
 * · root 状态=ProbeState.rootOk（RootGate 探针共享态）。
 */
data class HomeReading(
    val model: String?,
    val systemVersion: String?,
    val androidRelease: String,
    val securityPatch: String?,
    val kernelVersion: String?,
    val abi: String,
    val batteryPercent: Int?,
    val charging: Boolean,
    val dataAvailBytes: Long?,
    val dataTotalBytes: Long?,
    val rootOk: Boolean,
    val diskTotalBytes: Long,
    val gptAllocatedBytes: Long,
    val gptFreeBytes: Long,
    val partitionCount: Int,
    val tailFreeBytes: Long,
    val roleSegments: List<HomeMath.DonutSegment>,
    /** 首页分区总览=单分区独立色段（完整 by-name 列表，不含六个整盘节点）。 */
    val partitionSegments: List<HomeMath.DonutSegment>,
    val espBytes: Long,
    val windowsBytes: Long,
    val espUsedBytes: Long?,
    val windowsUsedBytes: Long?,
    val windowsPartitionDetected: Boolean,
    val windowsInstalled: Boolean,
    val linuxPartitionDetected: Boolean,
    val macosPartitionDetected: Boolean,
    val channel: LivePartitionSource.PartitionSource,
    val diag: LivePartitionSource.LiveDiagnostic,
)

/**
 * 首页读数进程内缓存（批 3：重进秒开）。重进（refreshKey=0）即时落上一次真实读数，
 * 后台照常刷新替换（stale-while-revalidate）；手动刷新（refreshKey>0）保留加载态。
 * 只缓存展示结果，不改读取管道、通道口径与「暂不可读」的如实约定。
 */
object HomeReadingCache {
    @Volatile
    var latest: HomeReading? = null
        private set

    fun update(reading: HomeReading) {
        latest = reading
    }
}

/**
 * 首页读数（refreshKey 递增触发重读；组装期=null=加载态；重进先落缓存）。
 * 批1 缓存层：底层分区快照改走 [PartitionSnapshotStore] 持久缓存——
 * 冷启动即回上次真实快照，手动刷新（refreshKey>0）才全量重探，
 * 事务失效（store.invalidated）后下次进页自动重探。
 */
@Composable
fun rememberHomeReading(refreshKey: Int = 0): HomeReading? {
    val context = LocalContext.current.applicationContext
    var base by remember(refreshKey) {
        mutableStateOf<HomeReading?>(if (refreshKey == 0) HomeReadingCache.latest else null)
    }
    var usage by remember(refreshKey) {
        mutableStateOf(
            if (refreshKey == 0) FilesystemUsageRepository.latestUsage
            else emptyMap<MountableVolumeKind, VolumeUsage>()
        )
    }
    LaunchedEffect(refreshKey) {
        val snapshotFile = File(context.filesDir, "partition-snapshot.json")
        val fresh = withContext(Dispatchers.IO) {
            assembleHomeReading(
                context,
                snapshot = PartitionSnapshotStore.load(snapshotFile)?.snapshot,
                file = snapshotFile,
                forceRefresh = refreshKey > 0 || PartitionSnapshotStore.invalidated,
            )
        }
        HomeReadingCache.update(fresh)
        base = fresh
    }
    // 容量读数与主读数分离：ntfs-3g 首挂可能数秒，不阻塞首页基础信息落地。
    LaunchedEffect(refreshKey) {
        usage = withContext(Dispatchers.IO) { FilesystemUsageRepository.readEspAndWindowsUsage() }
    }
    val loaded = base
    return remember(loaded, usage) {
        loaded?.copy(
            espUsedBytes = usage[MountableVolumeKind.Esp]?.usedBytes,
            windowsUsedBytes = usage[MountableVolumeKind.Windows]?.usedBytes,
        )
    }
}

private fun assembleHomeReading(
    context: Context,
    snapshot: LivePartitionSource.PartitionSnapshot? = null,
    file: File? = null,
    forceRefresh: Boolean = false,
): HomeReading {
    val dataStat = runCatching { StatFs("/data") }.getOrNull()
    val battery = context.getSystemService(BatteryManager::class.java)
    val batteryPercent = battery
        ?.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
        ?.takeIf { it in 0..100 }
    // 批1 缓存层：快照优先；无快照或强制刷新（手动/事务失效）才全量重探并落盘。
    val resolved = when {
        snapshot != null && !forceRefresh -> snapshot
        else -> {
            val fresh = LivePartitionSource.readPartitionSnapshot()
            if (file != null && fresh.entries.isNotEmpty()) {
                PartitionSnapshotStore.encode(file, PartitionSnapshotStore.Stamped(fresh, System.currentTimeMillis()))
                PartitionSnapshotStore.latest = PartitionSnapshotStore.Stamped(fresh, System.currentTimeMillis())
            }
            fresh
        }
    }
    val byNameEntries = resolved.entries
    val byNameAvailable = byNameEntries.isNotEmpty()
    val allByNameRows = if (byNameAvailable) PartitionByName.rows(byNameEntries) else emptyList()
    val (liveRows, fallbackChannel) = if (byNameAvailable) {
        emptyList<LivePartitionSource.ProcRow>() to LivePartitionSource.PartitionSource.ByName
    } else {
        LivePartitionSource.sdaPartitionsWithFallback()
    }
    val alignedFixture = HomeMath.alignLiveSizes(PartitionFixture.PARTITIONS, liveRows)
    val partitionRows = if (byNameAvailable) {
        PartitionByName.partitionRows(byNameEntries)
    } else {
        alignedFixture
    }
    val tailFree = if (byNameAvailable) {
        0L
    } else {
        PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong() * PartitionFixture.SECTOR_BYTES
    }
    val diskTotal = if (byNameAvailable) {
        PartitionByName.primaryDiskBytes(byNameEntries)
    } else {
        PartitionFixture.TOTAL_BYTES
    }
    val allocated = diskTotal - tailFree
    fun detected(role: PartRole): Boolean =
        partitionRows.any { HomeMath.partRole(it.byName, it.name, it.typeCode) == role }
    val physicalRows = partitionRows.distinctBy { it.physicalTarget }
    val espRows = physicalRows.filter(HomeMath::isEspPartition)
    val windowsRows = physicalRows.filter(HomeMath::isWindowsDataPartition)
    val espBytes = espRows.sumOf { it.sizeBytes.coerceAtLeast(0L) }
    val windowsBytes = windowsRows.sumOf { it.sizeBytes.coerceAtLeast(0L) }
    val windowsInstalled = espRows.isNotEmpty() &&
        windowsRows.any(HomeMath::isNtfsVerified)
    return HomeReading(
        model = rootOemModel() ?: BuildPropSource.oemModel(),
        systemVersion = BuildPropSource.systemVersionId(),
        androidRelease = Build.VERSION.RELEASE,
        securityPatch = Build.VERSION.SECURITY_PATCH.takeIf { it.isNotBlank() },
        kernelVersion = System.getProperty("os.version")
            ?.trim()
            ?.substringBefore('-')
            ?.takeIf { it.isNotBlank() },
        abi = Build.SUPPORTED_ABIS.firstOrNull() ?: "—",
        batteryPercent = batteryPercent,
        charging = battery?.isCharging == true,
        dataAvailBytes = dataStat?.availableBytes,
        dataTotalBytes = dataStat?.totalBytes,
        rootOk = ProbeState.rootOk,
        diskTotalBytes = diskTotal,
        gptAllocatedBytes = allocated,
        gptFreeBytes = tailFree,
        partitionCount = if (byNameAvailable) allByNameRows.size else alignedFixture.size,
        tailFreeBytes = tailFree,
        roleSegments = HomeMath.roleDonutSegments(partitionRows),
        partitionSegments = HomeMath.partitionSegments(partitionRows),
        espBytes = espBytes,
        windowsBytes = windowsBytes,
        espUsedBytes = null,
        windowsUsedBytes = null,
        windowsPartitionDetected = windowsRows.isNotEmpty(),
        windowsInstalled = windowsInstalled,
        linuxPartitionDetected = detected(PartRole.Linux),
        macosPartitionDetected = detected(PartRole.Macos),
        channel = if (byNameAvailable) {
            LivePartitionSource.PartitionSource.ByName
        } else {
            fallbackChannel
        },
        diag = LivePartitionSource.diagnose(resolved),
    )
}

/**
 * OEM 型号码 root 通道补读（真机实证口径）：app 进程属性区 ro.vendor.product.oem
 * 不可见（run-as getprop 返回空，shell 视角=OPD2404），root shell getprop 是唯一
 * 权威路径；root 通道失败/空→回落 BuildPropSource 属性反射，再回落 null（UI 如实「—」）。
 */
private fun rootOemModel(): String? = when (val r = RootExec.run(RootCommand.GetpropOem)) {
    is RootResult.Ok -> r.stdout.trim().takeIf { it.isNotBlank() && it != "null" }
    else -> null
}

/** 盘总量格式化（首页卡与 donut 中心共用口径）。 */
fun formatDisk(bytes: Long): String = PartitionMath.formatGiB(bytes)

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
import com.caihong.flashshell.data.HomeMath
import com.caihong.flashshell.data.LivePartitionSource
import com.caihong.flashshell.data.PartitionFixture
import com.caihong.flashshell.data.PartitionMath
import com.caihong.flashshell.data.PartRole
import com.caihong.flashshell.engine.ProbeState
import com.caihong.flashshell.engine.RootCommand
import com.caihong.flashshell.engine.RootExec
import com.caihong.flashshell.engine.RootResult
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * 首页读数单源组装（批 B：读数单源化裁定——五屏同口径消费面批 C/D/E 接同一组装函数；
 * fixup15：构成条角色维度+三 OS 安装状态）。
 *
 * 口径（延续批 1 裁定）：
 * · 型号=ro.vendor.product.oem（原厂值，世界可读通道）；系统版本=ro.build.display.id；
 * · /data=StatFs live（零权限）；Android 版本=Build.VERSION.RELEASE；
 * · GPT 数字=fixture 几何+live proc/sysfs/root-proc 尺寸按分区序号对齐替换（名称/类型码沿用
 *   fixture 如实标注——live 通道无类型信息）；
 * · ESP/Windows「已用」保持 null，直到真实文件系统只读读取器接入；绝不拿分区大小冒充；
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
    val espBytes: Long,
    val windowsBytes: Long,
    val espUsedBytes: Long?,
    val windowsUsedBytes: Long?,
    val windowsPartitionDetected: Boolean,
    val linuxPartitionDetected: Boolean,
    val macosPartitionDetected: Boolean,
    val channel: LivePartitionSource.PartitionSource,
    val diag: LivePartitionSource.LiveDiagnostic,
)

/** 首页读数（refreshKey 递增触发重读；组装期=null=加载态）。 */
@Composable
fun rememberHomeReading(refreshKey: Int = 0): HomeReading? {
    val context = LocalContext.current
    var reading by remember(refreshKey) { mutableStateOf<HomeReading?>(null) }
    LaunchedEffect(refreshKey) {
        reading = withContext(Dispatchers.IO) { assembleHomeReading(context) }
    }
    return reading
}

private fun assembleHomeReading(context: Context): HomeReading {
    val dataStat = runCatching { StatFs("/data") }.getOrNull()
    val battery = context.getSystemService(BatteryManager::class.java)
    val batteryPercent = battery
        ?.getIntProperty(BatteryManager.BATTERY_PROPERTY_CAPACITY)
        ?.takeIf { it in 0..100 }
    val (liveRows, channel) = LivePartitionSource.sdaPartitionsWithFallback()
    val aligned = HomeMath.alignLiveSizes(PartitionFixture.PARTITIONS, liveRows)
    val tailFree = PartitionFixture.DISK_FREE_TAIL_SECTORS.toLong() * PartitionFixture.SECTOR_BYTES
    val allocated = PartitionFixture.TOTAL_BYTES - tailFree
    val byIndex = PartitionFixture.PARTITIONS.associateBy { it.index }
    val roleSums = mutableMapOf<PartRole, Long>()
    aligned.forEach { row ->
        val role = HomeMath.partRole(row.byName, row.name, row.typeCode)
        roleSums[role] = (roleSums[role] ?: 0L) + row.sizeBytes
    }
    fun detected(role: PartRole): Boolean = (roleSums[role] ?: 0L) > 0L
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
        diskTotalBytes = PartitionFixture.TOTAL_BYTES,
        gptAllocatedBytes = allocated,
        gptFreeBytes = tailFree,
        partitionCount = aligned.size,
        tailFreeBytes = tailFree,
        roleSegments = HomeMath.roleDonutSegments(aligned),
        espBytes = byIndex[15]?.sizeBytes ?: 0L,
        windowsBytes = byIndex[17]?.sizeBytes ?: 0L,
        espUsedBytes = null,
        windowsUsedBytes = null,
        windowsPartitionDetected = aligned.any { row ->
            row.typeCode.equals("0700", ignoreCase = true) ||
                row.byName.equals("windows", ignoreCase = true) ||
                row.name.equals("windows", ignoreCase = true)
        },
        linuxPartitionDetected = detected(PartRole.Linux),
        macosPartitionDetected = detected(PartRole.Macos),
        channel = channel,
        diag = LivePartitionSource.diagnose(),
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

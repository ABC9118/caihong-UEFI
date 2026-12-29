package com.caihong.flashshell.data

enum class PartitionKind(val label: String) {
    Bootloader("引导加载器分区"),
    Boot("Android 启动分区"),
    Firmware("设备固件分区"),
    Modem("基带与通信固件"),
    Security("安全与密钥分区"),
    System("Android 系统分区"),
    Userdata("Android 用户数据分区"),
    Windows("Windows 分区"),
    Recovery("恢复与启动画面"),
    Logging("日志与转储分区"),
    DeviceConfig("设备配置与校准分区"),
    Reserved("厂商预留分区"),
    Other("OEM / 未分类 GPT 分区"),
}

data class PartitionMeaning(
    val kind: PartitionKind,
    val typeLabel: String,
    val description: String,
)

/**
 * GPT 分区语义目录。
 *
 * `sgdisk` 的 4 位 Code 对 Axxx/FFFF 只给原始编码；设备真正的用途通常由 GPT 名称表达。
 * 本目录只翻译已能由名称或标准 GPT Code 明确判断的语义，其余保留“未分类”，不猜测。
 */
object PartitionCatalog {
    private data class Entry(val kind: PartitionKind, val description: String)

    private fun e(kind: PartitionKind, description: String) = Entry(kind, description)

    private val entries = mapOf(
        "ssd" to e(PartitionKind.DeviceConfig, "设备标识与 SSD 信息分区"),
        "persist" to e(PartitionKind.DeviceConfig, "持久化校准与设备参数保护区"),
        "misc" to e(PartitionKind.Recovery, "启动控制与恢复指令小分区"),
        "keystore" to e(PartitionKind.Security, "旧式密钥存储分区"),
        "frp" to e(PartitionKind.Security, "恢复出厂保护状态分区"),
        "metadata" to e(PartitionKind.System, "Android 元数据、加密与恢复状态分区"),
        "rawdump" to e(PartitionKind.Logging, "调试与原始转储分区"),
        "splash_odm" to e(PartitionKind.Recovery, "ODM 开机画面与品牌资源"),
        "super" to e(PartitionKind.System, "动态分区容器，承载 system/vendor/product 等逻辑分区"),
        "userdata" to e(PartitionKind.Userdata, "Android 用户数据与 /data，挂载时由 dm 加密层保护"),
        "esp" to e(PartitionKind.Windows, "UEFI 系统分区（FAT），存放 Windows 引导器"),
        "msr" to e(PartitionKind.Windows, "Microsoft Reserved，Windows 管理预留"),
        "windows" to e(PartitionKind.Windows, "Windows NTFS 系统与数据分区"),
        "vbmeta_system" to e(PartitionKind.Boot, "system 分区的 Android 验证启动元数据"),
        "vbmeta_vendor" to e(PartitionKind.Boot, "vendor 分区的 Android 验证启动元数据"),
        "vbmeta" to e(PartitionKind.Boot, "Android 验证启动（AVB）元数据"),
        "boot" to e(PartitionKind.Boot, "Android 内核与 ramdisk 启动镜像"),
        "init_boot" to e(PartitionKind.Boot, "Android 通用 ramdisk 启动镜像"),
        "vendor_boot" to e(PartitionKind.Boot, "供应商 ramdisk 与设备树启动镜像"),
        "dtbo" to e(PartitionKind.Boot, "设备树叠加层（DTBO）"),
        "recovery" to e(PartitionKind.Recovery, "Recovery 恢复环境镜像"),
        "splash" to e(PartitionKind.Recovery, "A/B 槽开机画面分区"),
        "uefi" to e(PartitionKind.Bootloader, "UEFI 固件镜像分区"),
        "xbl" to e(PartitionKind.Bootloader, "高通 XBL 主引导固件"),
        "xbl_config" to e(PartitionKind.Bootloader, "高通 XBL 引导配置"),
        "abl" to e(PartitionKind.Bootloader, "Android Bootloader（ABL）"),
        "aop" to e(PartitionKind.Firmware, "Always-On Processor 固件"),
        "aop_config" to e(PartitionKind.Firmware, "Always-On Processor 配置"),
        "tz" to e(PartitionKind.Security, "TrustZone 安全世界固件"),
        "hyp" to e(PartitionKind.Firmware, "Hypervisor 虚拟化固件"),
        "modem" to e(PartitionKind.Modem, "蜂窝基带固件"),
        "bluetooth" to e(PartitionKind.Modem, "蓝牙固件"),
        "mdtpsecapp" to e(PartitionKind.Modem, "高通安全应用固件（MDTP）"),
        "mdtp" to e(PartitionKind.Modem, "高通调制解调器测试与诊断固件"),
        "dsp" to e(PartitionKind.Firmware, "DSP 音频与信号处理固件"),
        "keymaster" to e(PartitionKind.Security, "Keymaster 硬件密钥服务固件"),
        "devcfg" to e(PartitionKind.Security, "设备配置与安全启动固件"),
        "qupfw" to e(PartitionKind.Firmware, "Qualcomm 可编程固件"),
        "uefisecapp" to e(PartitionKind.Security, "UEFI Secure App 安全固件"),
        "imagefv" to e(PartitionKind.Firmware, "UEFI 固件卷（FV）镜像"),
        "shrm" to e(PartitionKind.Firmware, "System Hardware Resource Manager 固件"),
        "vm_bootsys" to e(PartitionKind.System, "虚拟化系统镜像与引导资源"),
        "cpucp" to e(PartitionKind.Firmware, "CPUCP 电源与性能控制固件"),
        "cpucp_dtb" to e(PartitionKind.Firmware, "CPUCP 设备树配置"),
        "featenabler" to e(PartitionKind.Security, "功能使能与许可状态分区"),
        "qmcs" to e(PartitionKind.Security, "Qualcomm 安全配置与可执行数据"),
        "qweslicstore" to e(PartitionKind.Security, "可选功能许可存储分区"),
        "oplus_sec" to e(PartitionKind.Security, "OPLUS 安全固件与校验数据"),
        "xbl_ramdump" to e(PartitionKind.Logging, "XBL 崩溃转储分区"),
        "rticmpdata" to e(PartitionKind.Security, "运行时完整性组件数据"),
        "pvmfw" to e(PartitionKind.Security, "Protected VM Firmware"),
        "spuservice" to e(PartitionKind.Security, "安全处理单元服务固件"),
        "multiimgqti" to e(PartitionKind.Firmware, "QTI 多镜像固件集合"),
        "multiimgoem" to e(PartitionKind.Firmware, "OEM 多镜像固件集合"),
        "devinfo" to e(PartitionKind.Security, "设备状态与解锁信息，敏感且不可随意改写"),
        "dip" to e(PartitionKind.DeviceConfig, "设备初始化与诊断保留数据"),
        "limits" to e(PartitionKind.DeviceConfig, "硬件资源限制配置"),
        "limits_cdsp" to e(PartitionKind.DeviceConfig, "CDSP 硬件资源限制配置"),
        "toolsfv" to e(PartitionKind.Firmware, "UEFI 工具固件卷"),
        "logfs" to e(PartitionKind.Logging, "系统日志文件系统"),
        "logdump" to e(PartitionKind.Logging, "系统日志转储分区"),
        "storsec" to e(PartitionKind.Security, "存储安全状态分区"),
        "uefivarstore" to e(PartitionKind.Firmware, "UEFI 变量存储"),
        "secdata" to e(PartitionKind.Security, "安全数据状态分区"),
        "vm_data" to e(PartitionKind.System, "虚拟机数据分区"),
        "vm_persist" to e(PartitionKind.System, "虚拟机持久化配置"),
        "mdcompress" to e(PartitionKind.Logging, "内存与调试压缩数据分区"),
        "connsec" to e(PartitionKind.Security, "连接与通信安全状态"),
        "tzsc" to e(PartitionKind.Security, "TrustZone 安全配置与服务"),
        "spunvm" to e(PartitionKind.Security, "Secure Processor 非易失内存镜像"),
        "rtice" to e(PartitionKind.Security, "Runtime Integrity Check Engine 数据"),
        "xbl_sc_test_mode" to e(PartitionKind.Security, "XBL 安全测试模式标志与数据"),
        "xbl_sc_logs" to e(PartitionKind.Logging, "XBL 安全组件日志"),
        "dpm" to e(PartitionKind.Security, "设备策略与保护管理数据"),
        "apdp" to e(PartitionKind.DeviceConfig, "持久化调试策略配置"),
        "apdpb" to e(PartitionKind.DeviceConfig, "B 槽持久化调试策略配置"),
        "apdp_full" to e(PartitionKind.DeviceConfig, "完整持久化调试策略配置"),
        "cdt" to e(PartitionKind.DeviceConfig, "原始设备配置表（CDT）"),
        "ddr" to e(PartitionKind.DeviceConfig, "DDR 内存参数配置"),
        "engineering_cdt" to e(PartitionKind.DeviceConfig, "工程设备配置表（CDT）"),
        "ocdt" to e(PartitionKind.DeviceConfig, "订单设备配置表（OCDT）"),
        "dinfo" to e(PartitionKind.DeviceConfig, "设备制造与识别信息"),
        "driver" to e(PartitionKind.Reserved, "厂商驱动与诊断预留镜像"),
        "param" to e(PartitionKind.DeviceConfig, "启动与 modem 参数字段"),
        "preisp_otp" to e(PartitionKind.DeviceConfig, "ISP 一次性可编程校准数据"),
        "preisp_dt" to e(PartitionKind.DeviceConfig, "ISP 设备树数据"),
        "preisp_dt_bk" to e(PartitionKind.DeviceConfig, "ISP 设备树备份"),
        "nonmodemst1" to e(PartitionKind.DeviceConfig, "非 modem 持久化校准状态 1"),
        "nonmodemst2" to e(PartitionKind.DeviceConfig, "非 modem 持久化校准状态 2"),
        "align_to_128k_1" to e(PartitionKind.Reserved, "128 KiB 分区表对齐预留"),
        "align_to_128k_2" to e(PartitionKind.Reserved, "128 KiB 分区表对齐预留"),
        "last_parti" to e(PartitionKind.Reserved, "磁盘尾部占位分区，具体用途由厂商布局决定"),
    )

    fun meaning(name: String, aliases: List<String>, typeCode: String): PartitionMeaning {
        val candidate = (listOf(name) + aliases).map(::canonical).distinct()
        val entry = candidate.firstNotNullOfOrNull(::lookup)
            ?: if (typeCode.isBlank()) {
                e(PartitionKind.Other, "通过 /dev/block/by-name 暴露的设备分区，具体用途尚未收录")
            } else {
                e(PartitionKind.Other, "未收录的 GPT 分区，保留原始名称供核对")
            }
        return PartitionMeaning(
            kind = entry.kind,
            typeLabel = if (entry.kind == PartitionKind.Other) {
                fallbackTypeLabel(typeCode)
            } else {
                entry.kind.label
            },
            description = entry.description,
        )
    }

    fun typeLabel(name: String, aliases: List<String>, typeCode: String): String =
        meaning(name, aliases, typeCode).typeLabel

    private fun lookup(key: String): Entry? {
        entries[key]?.let { return it }
        if (key.startsWith("oplusreserve")) {
            return e(PartitionKind.Reserved, "OPLUS 厂商预留存储，具体内容按预留编号区分")
        }
        return null
    }

    private fun canonical(raw: String): String {
        val lower = raw.lowercase().replace('-', '_')
        return lower.replace(Regex("_[ab]$"), "")
    }

    private fun fallbackTypeLabel(code: String): String = when (code.uppercase()) {
        "" -> "by-name 分区"
        "EF00" -> "EFI 系统分区（ESP）"
        "0700" -> "Microsoft 基本数据分区"
        "0C01" -> "Microsoft Reserved（MSR）"
        "2700" -> "Windows Recovery 分区"
        "A03A" -> "Android 用户数据分区"
        "FFFF" -> "OEM / 未映射 GPT 类型"
        else -> if (code.startsWith("A", ignoreCase = true)) {
            "Android / OEM 专用类型"
        } else {
            "其他 GPT 类型"
        }
    }
}

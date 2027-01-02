package com.caihong.flashshell.engine

import java.io.OutputStream
import java.util.concurrent.TimeUnit

/**
 * Root 执行通道（0.1 新增，用户 2026-12-27 指示「root 权限获取的测试」）。
 *
 * 安全架构（gen P2 守卫逐项断言）：
 * · 本文件是全工程**唯一**进程执行点（ProcessBuilder 仅此处出现）；
 * · 命令白名单 sealed：root 检查、GPT/proc/by-name 只读探针、OEM 只读属性，以及从
 *   by-name 块节点读取并流式写出镜像的备份命令——白名单外命令编译期不可达；
 * · 调用点：管理模式探针页按钮 onClick + 冷启动入口闸（RootGate，用户 2026-12-27 裁定
 *   「拿到 Root 才能进入 App」）；KernelSU/Magisk 系统授权框始终是人闸（首次允许后记住）；
 * · 分区侧无写/刷/重启/挂载语义；备份只读取块节点，目标文件写入 MediaStore；
 * · 文本探针超时 10s；备份按分区大小连续流式传输。无 su/授权拒绝=降级结果，不抛异常。
 */
sealed class RootCommand(val argv: List<String>) {
    /** root 授权测试：su -c id（读探针；触发 KernelSU/Magisk 授权框=人闸）。 */
    object SuId : RootCommand(listOf("su", "-c", "id"))

    /** GPT 只读解析：sgdisk --print /dev/block/sda（读探针；sda=本盘实测口径）。 */
    object SgdiskPrint : RootCommand(listOf("su", "-c", "sgdisk --print /dev/block/sda"))

    /** 任意物理磁盘的 GPT 只读解析；路径经构造器白名单守卫，禁止 shell 元字符。 */
    data class SgdiskPrintDisk(val diskPath: String) : RootCommand(
        listOf("su", "-c", "sgdisk --print $diskPath"),
    ) {
        init {
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported block device path: $diskPath" }
        }
    }

    /** by-name 目录只读枚举；直接目录 API 不可用时由 root 通道取符号链接清单。 */
    object ListBlockByName : RootCommand(listOf("su", "-c", "ls -l /dev/block/by-name"))

    /** 只扫描可挂载卷相关别名，输出 alias|target|bytes|fstype。 */
    data class DiscoverMountableVolumes(val aliases: List<String>) : RootCommand(
        listOf("su", "-c", discoverVolumesScript(aliases)),
    ) {
        init {
            require(aliases.isNotEmpty()) { "no volume aliases" }
            require(aliases.all(BY_NAME_RE::matches)) { "unsupported volume alias" }
        }
    }

    /** 只读挂载分区；挂载点固定，不接受调用方传入。批 9：deviceName=发现期解析的
     *  块设备名（如 mmcblk0p58）；by-name 符号链接不可挂载时回退直连
     *  /dev/block/<deviceName>，两路都无块节点则响亮失败（exit 4）。 */
    data class MountVolume(
        val alias: String,
        val fsType: String,
        val deviceName: String? = null,
    ) : RootCommand(
        listOf("su", "-c", mountVolumeScript(alias, fsType, deviceName)),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
            require(fsType.lowercase() in MOUNT_FS_TYPES) { "unsupported filesystem: $fsType" }
            require(deviceName == null || DEVICE_NAME_RE.matches(deviceName)) {
                "unsupported device name: $deviceName"
            }
        }
    }

    /** 卸载应用内挂载的分区。 */
    data class UnmountVolume(val alias: String) : RootCommand(
        listOf("su", "-c", unmountVolumeScript(alias)),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /** 已挂载卷的真实容量：df -P -k 读挂载点（KiB，解析处换算字节）；toybox df
     *  不支持 -B，路径由挂载点派生，不接受调用方传入。 */
    data class ReadVolumeUsage(val alias: String) : RootCommand(
        listOf("su", "-c", "df -P -k ${shQuote(volumeMountPoint(alias))}"),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /** UEFI 启动项只读枚举：efivars 的 BootOrder + Boot####；无 UEFI 运行时的
     *  设备回 NOEFIVARS，UI 如实回落，零写入。 */
    data object ReadUefiBootEntries : RootCommand(
        listOf("su", "-c", uefiBootEntriesScript()),
    )

    /** 清理进程重启前遗留的应用内挂载点。 */
    object CleanupStaleVolumeMounts : RootCommand(
        listOf(
            "su",
            "-c",
            "for d in /data/local/tmp/caihong-mounts/*; do " +
                "[ -e \"\$d\" ] || continue; " +
                "umount \"\$d\" 2>/dev/null || umount -l \"\$d\" 2>/dev/null; " +
                "rmdir \"\$d\" 2>/dev/null; done; echo OK",
        ),
    )

    /** 列出绝对目录；输出 d|bytes|mtime|path，路径使用 shell 单引号保护。 */
    data class ListDirectory(val path: String) : RootCommand(
        listOf("su", "-c", listDirectoryScript(path)),
    ) {
        init {
            requireCleanAbsolutePath(path)
        }
    }

    /** 复制到 Android 用户存储；来源可位于只读挂载卷。 */
    data class CopyPaths(val sources: List<String>, val destinationDir: String) : RootCommand(
        listOf("su", "-c", copyScript(sources, destinationDir)),
    ) {
        init {
            require(sources.isNotEmpty()) { "no copy source" }
            sources.forEach(::requireCleanAbsolutePath)
            requireCleanAbsolutePath(destinationDir)
            requireWritableUserPath(destinationDir)
        }
    }

    /** 批 9：从只读卷/系统分区复制到用户存储。cp -a 保留来源卷 root 属主，落到
     *  共享存储后应用自身不可读；此命令 cp -R 后按 PrepareShare 同款口径修
     *  属主/权限/SELinux 标签，保证复制结果立即可用。 */
    data class CopyPathsFromVolume(
        val sources: List<String>,
        val destinationDir: String,
        val appUid: Int,
    ) : RootCommand(
        listOf("su", "-c", copyFromVolumeScript(sources, destinationDir, appUid)),
    ) {
        init {
            require(sources.isNotEmpty()) { "no copy source" }
            sources.forEach {
                requireCleanAbsolutePath(it)
                require(it != "/" && !it.endsWith("/")) { "invalid copy source: $it" }
            }
            requireCleanAbsolutePath(destinationDir)
            requireWritableUserPath(destinationDir)
            require(appUid > 0) { "invalid app uid" }
        }
    }

    /** 在 Android 用户存储内移动文件。 */
    data class MovePaths(val sources: List<String>, val destinationDir: String) : RootCommand(
        listOf("su", "-c", moveScript(sources, destinationDir)),
    ) {
        init {
            require(sources.isNotEmpty()) { "no move source" }
            sources.forEach {
                requireCleanAbsolutePath(it)
                requireWritableUserPath(it)
            }
            requireCleanAbsolutePath(destinationDir)
            requireWritableUserPath(destinationDir)
        }
    }

    /** 删除 Android 用户存储内的项目；拒绝删除根目录或越出用户存储。 */
    data class DeletePaths(val paths: List<String>) : RootCommand(
        listOf("su", "-c", "rm -rf " + paths.joinToString(" ") { shQuote(it) }),
    ) {
        init {
            require(paths.isNotEmpty()) { "no delete target" }
            paths.forEach {
                requireCleanAbsolutePath(it)
                requireWritableUserPath(it)
                require(it != USER_STORAGE_ROOT) { "refuse to delete user storage root" }
            }
        }
    }

    /** 在 Android 用户存储内重命名项目。 */
    data class RenamePath(val from: String, val to: String) : RootCommand(
        listOf("su", "-c", "mv " + shQuote(from) + " " + shQuote(to)),
    ) {
        init {
            requireCleanAbsolutePath(from)
            requireCleanAbsolutePath(to)
            requireWritableUserPath(from)
            requireWritableUserPath(to)
            require(from != USER_STORAGE_ROOT && to != USER_STORAGE_ROOT) {
                "refuse to rename user storage root"
            }
        }
    }

    /** 在 Android 用户存储内创建目录。 */
    data class CreateDirectory(val path: String) : RootCommand(
        listOf("su", "-c", "mkdir " + shQuote(path)),
    ) {
        init {
            requireCleanAbsolutePath(path)
            requireWritableUserPath(path)
            require(path != USER_STORAGE_ROOT) { "user storage root already exists" }
        }
    }

    /**
     * 在 root 域内一次读取全部 by-name 目标的大小。App 域通常无法读
     * /sys/class/block/<target>/size，因此不能在解析 stdout 后再由 App 补读。
     * 输出为每行 `<target>\t<bytes>`；同一 target 只输出一次。
     * Android mksh 的整数算术是 32 位，必须先走 blockdev，避免 >2GiB 分区溢出。
     */
    object ReadBlockSizes : RootCommand(
        listOf(
            "su",
            "-c",
            "seen='|'; for f in /dev/block/by-name/*; do " +
                "t=\$(readlink -f \"\$f\" 2>/dev/null || readlink \"\$f\" 2>/dev/null); " +
                "b=\${t##*/}; " +
                "[ -n \"\$b\" ] || continue; " +
                "case \"\$seen\" in *\"|\$b|\"*) continue;; esac; " +
                "seen=\"\${seen}\${b}|\"; " +
                "n=\$(blockdev --getsize64 \"\$t\" 2>/dev/null); " +
                "if [ -z \"\$n\" ] || [ \"\$n\" -le 0 ] 2>/dev/null; then " +
                "s=\$(cat \"/sys/class/block/\$b/size\" 2>/dev/null); " +
                "if [ -n \"\$s\" ] && [ \"\$s\" -gt 0 ] 2>/dev/null; then " +
                "n=\$(printf '%s' \"\$s\" | awk '{printf \"%.0f\", \$1*512}'); fi; fi; " +
                "[ -n \"\$n\" ] && printf '%s\t%s\n' \"\$b\" \"\$n\"; done",
        ),
    )

    /** 只读 Windows 卷的 NTFS 签名：读取偏移 3 字节处的 8 字节 OEM ID。 */
    data class ReadFsSignature(val alias: String) : RootCommand(
        listOf(
            "su",
            "-c",
            "dd if=/dev/block/by-name/$alias bs=1 skip=3 count=8 2>/dev/null",
        ),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /**
     * 单个 by-name 分区的原始镜像备份：dd 只读块节点并经 stdout 交给 App 的 SAF 输出流。
     * 节点名由根白名单限制，不允许路径分隔符或 shell 元字符。
     */
    data class BackupByName(val alias: String) : RootCommand(
        listOf("su", "-c", "dd if=/dev/block/by-name/$alias bs=4M"),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /**
     * 直写备份到应用内浏览器选定的文件路径（批 7）：dd of= 直写（替代旧 SAF
     * 流出口），路径 shell 引用、禁换行；体积校验与半成品清理由调用方负责。
     */
    data class BackupByNameTo(val alias: String, val destPath: String) : RootCommand(
        listOf(
            "su", "-c",
            "dd if=/dev/block/by-name/$alias bs=4M of=${shQuote(destPath)} conv=sparse",
        ),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
            require(destPath.none { it == '\n' || it == '\r' }) { "invalid backup destination" }
        }
    }

    /**
     * B2：整盘 GPT 分区表导出为回滚安全网（sgdisk --backup）。重分区/格式化前置步骤；
     * 产物写 backupPath（应用私有目录），root 写出后属主交 appUid 供 app 回读/恢复。
     * diskPath 走磁盘白名单守卫；backupPath 禁换行。回滚用 [RestoreGptTable]。
     */
    data class BackupGptTable(
        val sgdiskPath: String,
        val diskPath: String,
        val backupPath: String,
        val appUid: Int,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --backup=${shQuote(backupPath)} ${shQuote(diskPath)} && " +
                "chown $appUid:$appUid ${shQuote(backupPath)} && " +
                "chmod 600 ${shQuote(backupPath)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
            require(backupPath.none { it == '\n' || it == '\r' }) { "invalid backup path" }
            require(appUid > 0) { "invalid app uid" }
        }
    }

    /** B2：从 [BackupGptTable] 产物回滚 GPT（sgdisk --load-backup）。重分区事故恢复用。 */
    data class RestoreGptTable(
        val sgdiskPath: String,
        val diskPath: String,
        val backupPath: String,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --load-backup=${shQuote(backupPath)} ${shQuote(diskPath)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
            require(backupPath.none { it == '\n' || it == '\r' }) { "invalid backup path" }
        }
    }

    /**
     * B2：把 by-name 分区格式化为 FAT32（ESP 口径）。先释放应用内挂载点与设备路径上
     * 的任何挂载（格式化需独占块设备），再 mkfs.fat -F 32；成功后 blkid 回读文件系统
     * 类型输出 `OK:<type>`。工程首批分区写入命令——调用方（UI）负责范围收窄（仅 ESP）
     * 与人闸确认；GPT 分区结构不动，仅重建分区内文件系统。
     */
    data class FormatVolumeFat32(
        val mkfsPath: String,
        val alias: String,
        val deviceName: String? = null,
    ) : RootCommand(
        listOf("su", "-c", formatFat32Script(mkfsPath, alias, deviceName)),
    ) {
        init {
            requireCleanAbsolutePath(mkfsPath)
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
            require(deviceName == null || DEVICE_NAME_RE.matches(deviceName)) {
                "unsupported device name: $deviceName"
            }
        }
    }

    /**
     * 分享预处理（批 7）：把源文件复制到应用缓存目录并把属主交给应用 uid
     * （FileProvider 方可读取）；uid 为进程自身 applicationInfo.uid。
     */
    data class PrepareShare(val srcPath: String, val destPath: String, val appUid: Int) : RootCommand(
        listOf(
            "su", "-c",
            "mkdir -p ${shQuote(destPath.substringBeforeLast('/'))} && " +
                "cp ${shQuote(srcPath)} ${shQuote(destPath)} && " +
                "chown $appUid:$appUid ${shQuote(destPath)} && " +
                "chmod 644 ${shQuote(destPath)}",
        ),
    ) {
        init {
            require(appUid > 0) { "invalid app uid" }
            require(srcPath.none { it == '\n' || it == '\r' }) { "invalid source path" }
            require(destPath.none { it == '\n' || it == '\r' }) { "invalid destination path" }
        }
    }

    /** 分区尺寸只读后备：部分 ROM 阻止 app 域直接读取 proc 时由已授权 root 读同一文件。 */
    object ReadProcPartitions : RootCommand(listOf("su", "-c", "cat /proc/partitions"))

    /**
     * B2 缩容 probe：只读 userdata 块设备前 8KiB（主/备超级块区域），输出十六进制。
     * 节点名走 by-name 白名单；只读，零写入。App 侧解析超级块判断是否可缩容。
     */
    object ProbeUserdataSuperblock : RootCommand(
        listOf("su", "-c", "dd if=/dev/block/by-name/userdata bs=8192 count=1 2>/dev/null | od -A n -t x1 -v | tr -d ' \\n'"),
    )

    /**
     * 批2 补全：按块设备路径只读前 8KiB（十六进制）。userdata 有 dm 加密映射时
     * 明文超级块只能经 dm 节点读取（raw 分区读出的是密文，magic 不匹配）。
     */
    data class ProbeBlockPrefix(val devicePath: String) : RootCommand(
        listOf(
            "su", "-c",
            "dd if=$devicePath bs=8192 count=1 2>/dev/null | od -A n -t x1 -v | tr -d ' \\n'",
        ),
    ) {
        init {
            require(BLOCK_DEVICE_RE.matches(devicePath)) { "unsupported block device path: $devicePath" }
        }
    }

    /** 批2 补全：按块设备路径只读单个 4096 块（F2FS 检查点），输出十六进制。 */
    data class ReadBlockAt(val devicePath: String, val blockIndex: Long) : RootCommand(
        listOf(
            "su", "-c",
            "dd if=$devicePath bs=4096 skip=$blockIndex count=1 2>/dev/null | " +
                "od -A n -t x1 -v | tr -d ' \\n'",
        ),
    ) {
        init {
            require(BLOCK_DEVICE_RE.matches(devicePath)) { "unsupported block device path: $devicePath" }
            require(blockIndex >= 0) { "invalid block index" }
        }
    }

    /**
     * 批2 补全：只读 userdata 单个 4096 块（F2FS 检查点），输出十六进制。
     * App 侧解析检查点头部的 user/valid 计数，取真实已用量算安全下界。
     */
    data class ReadUserdataBlock(val blockIndex: Long) : RootCommand(
        listOf(
            "su", "-c",
            "dd if=/dev/block/by-name/userdata bs=4096 skip=$blockIndex count=1 2>/dev/null | " +
                "od -A n -t x1 -v | tr -d ' \\n'",
        ),
    ) {
        init {
            require(blockIndex >= 0) { "invalid block index" }
        }
    }

    /** 批2 补全：解析 by-name 别名到真实块节点（如 /dev/block/sda58）。 */
    data class ResolveByName(val alias: String) : RootCommand(
        listOf(
            "su", "-c",
            "readlink -f /dev/block/by-name/$alias 2>/dev/null || readlink /dev/block/by-name/$alias",
        ),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /** 批2 补全：用内置 sgdisk 读单盘 GPT（路径白名单守卫，输出供 GPT 解析器解析）。 */
    data class SgdiskPrintTool(val sgdiskPath: String, val diskPath: String) : RootCommand(
        listOf("su", "-c", "${shQuote(sgdiskPath)} --print ${shQuote(diskPath)}"),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
        }
    }

    /** 批2 补全：读取单个 GPT 条目详情（取唯一 GUID，GPT 改写时保留）。 */
    data class SgdiskPartitionInfo(
        val sgdiskPath: String,
        val diskPath: String,
        val partitionNumber: Int,
    ) : RootCommand(
        listOf("su", "-c", "${shQuote(sgdiskPath)} --info=$partitionNumber ${shQuote(diskPath)}"),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
            require(partitionNumber in 1..128) { "invalid partition number" }
        }
    }

    /** 批2 护栏：只读系统属性（ro.boot.slot_suffix / flash.locked / vbmeta.device_state 等）。 */
    data class Getprop(val name: String) : RootCommand(
        listOf("su", "-c", "getprop $name"),
    ) {
        init {
            require(name.matches(Regex("^[A-Za-z0-9_.-]{1,64}$"))) { "unsupported prop name: $name" }
        }
    }

    /** 批2 护栏：列出 by-name 别名对应块设备的 holder（/sys/class/block/<dev>/holders）。 */
    data class ReadBlockHolders(val alias: String) : RootCommand(
        listOf(
            "su", "-c",
            "t=\$(readlink -f /dev/block/by-name/$alias 2>/dev/null || readlink /dev/block/by-name/$alias); " +
                "b=\${t##*/}; " +
                "[ -n \"\$b\" ] || exit 3; " +
                "ls /sys/class/block/\$b/holders 2>/dev/null",
        ),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /**
     * 合体 boot（批4）：把 boot 分区整份 dd 到应用私有目录，属主交 appUid 供 app 解析/
     * 备份/修补。只允许 boot_a/boot_b——其它 by-name 不开放整份导出。
     */
    data class DumpBootToFile(val alias: String, val destPath: String, val appUid: Int) : RootCommand(
        listOf(
            "su", "-c",
            "dd if=/dev/block/by-name/$alias of=${shQuote(destPath)} bs=4M && " +
                "chown $appUid:$appUid ${shQuote(destPath)} && " +
                "chmod 600 ${shQuote(destPath)}",
        ),
    ) {
        init {
            require(BOOT_ALIAS_RE.matches(alias)) { "unsupported boot node: $alias" }
            require(destPath.none { it == '\n' || it == '\r' }) { "invalid dump destination" }
            require(appUid > 0) { "invalid app uid" }
        }
    }

    /**
     * 批4：把用户存储/挂载卷里的文件导入应用私有目录（root 复制后移交属主），
     * 供引擎按文件路径读取（系统文件选择器已弃用，文件由应用内文件浏览器选定）。
     */
    data class ImportToAppDir(val srcPath: String, val destPath: String, val appUid: Int) : RootCommand(
        listOf(
            "su", "-c",
            "cp ${shQuote(srcPath)} ${shQuote(destPath)} && " +
                "chown $appUid:$appUid ${shQuote(destPath)} && " +
                "chmod 600 ${shQuote(destPath)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(srcPath)
            require(srcPath != "/" && !srcPath.endsWith("/")) { "invalid import source: $srcPath" }
            requireCleanAbsolutePath(destPath)
            require(destPath.startsWith("/data/user/") || destPath.startsWith("/data/data/")) {
                "imports are limited to the app private dir: $destPath"
            }
            require(appUid > 0) { "invalid app uid" }
        }
    }

    /** 合体 boot（批4）：把修补后的镜像写回 boot 分区（bs=4M + fsync），只允许 boot_a/boot_b。 */
    data class WriteBootFromFile(val alias: String, val srcPath: String) : RootCommand(
        listOf(
            "su", "-c",
            "dd if=${shQuote(srcPath)} of=/dev/block/by-name/$alias bs=4M conv=fsync && sync",
        ),
    ) {
        init {
            require(BOOT_ALIAS_RE.matches(alias)) { "unsupported boot node: $alias" }
            require(srcPath.none { it == '\n' || it == '\r' }) { "invalid write source" }
        }
    }

    /** 批2 护栏：只读 by-name 分区的 sha256（引导分区摘要核对）。 */
    data class Sha256ByName(val alias: String) : RootCommand(
        listOf("su", "-c", "sha256sum /dev/block/by-name/$alias 2>/dev/null"),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
        }
    }

    /**
     * 批2 护栏：只读 OTA 快照状态。真机实测 /metadata/ota 恒有 `snapshots` 目录与
     * `state` 文件（正常也可能为空），所以判据是：state 文件字节数 + snapshots
     * 目录条目。输出形如 `__OK__` / `state_size=N` / snapshots 条目… / `__END__`；
     * 目录不可读 = `__NO_DIR__`。
     */
    object ReadOtaSnapshotDir : RootCommand(
        listOf(
            "su", "-c",
            "if [ -d /metadata/ota ]; then echo __OK__; " +
                "echo state_size=\$(stat -c %s /metadata/ota/state 2>/dev/null || echo 0); " +
                "ls -A /metadata/ota/snapshots 2>/dev/null; echo __END__; " +
                "else echo __NO_DIR__; fi",
        ),
    )

    /**
     * 批3 驱动投放：把应用私有目录生成的文件复制到应用内挂载卷（如 Windows NTFS）的
     * 目标路径；仅允许写入 /data/local/tmp/caihong-mounts/ 之下，自动建父目录。
     */
    data class CopyToVolume(val srcPath: String, val destPath: String) : RootCommand(
        listOf(
            "su", "-c",
            "mkdir -p ${shQuote(destPath.substringBeforeLast('/'))} && " +
                "cp ${shQuote(srcPath)} ${shQuote(destPath)} && chmod 644 ${shQuote(destPath)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(srcPath)
            requireCleanAbsolutePath(destPath)
            require(destPath.startsWith("$VOLUME_MOUNT_ROOT/")) {
                "volume writes are limited to $VOLUME_MOUNT_ROOT: $destPath"
            }
            require(srcPath != destPath) { "source and destination are identical" }
        }
    }

    /**
     * 批3：在未分配空间里创建新 GPT 分区（Windows NTFS / 恢复分区）。
     * 只追加新条目，不动既有分区；主备双写由 sgdisk 保证。
     */
    data class CreateGptPartition(
        val sgdiskPath: String,
        val diskPath: String,
        val partitionNumber: Int,
        val firstLba: Long,
        val lastLba: Long,
        val typeCode: String = "0700",
        val partitionName: String = "Windows",
        val uniqueGuid: String? = null,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --new=$partitionNumber:$firstLba:$lastLba " +
                "--typecode=$partitionNumber:$typeCode " +
                "--change-name=$partitionNumber:${shQuote(partitionName)} " +
                (uniqueGuid?.let { "--partition-guid=$partitionNumber:$it " } ?: "") +
                shQuote(diskPath),
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
            require(partitionNumber in 1..128) { "invalid partition number" }
            require(firstLba > 0 && lastLba >= firstLba) { "invalid LBA range" }
            require(typeCode.matches(Regex("^[0-9A-Fa-f]{4}$"))) { "invalid type code: $typeCode" }
            require(partitionName.length in 1..36 &&
                partitionName.all { it.isLetterOrDigit() || it == '_' || it == '-' || it == '.' }) {
                "invalid partition name: $partitionName"
            }
            require(uniqueGuid == null ||
                uniqueGuid.matches(Regex("^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$"))) {
                "invalid partition guid: $uniqueGuid"
            }
        }
    }

    /**
     * 批3：改写已有 GPT 分区的唯一 GUID（BCD 不改路线的配套：新 Windows 分区继承旧
     * Windows 分区 GUID 之前，先把旧分区的 GUID 换成新的避免冲突）。
     */
    data class SetPartitionGuid(
        val sgdiskPath: String,
        val diskPath: String,
        val partitionNumber: Int,
        val uniqueGuid: String,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --partition-guid=$partitionNumber:$uniqueGuid ${shQuote(diskPath)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
            require(partitionNumber in 1..128) { "invalid partition number" }
            require(uniqueGuid.matches(Regex("^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$"))) {
                "invalid partition guid: $uniqueGuid"
            }
        }
    }

    /** 批3：ESP 等 FAT 分区可写挂载（vfat，回落自动探测）。 */
    data class MountVolumeWritableFat(
        val alias: String,
        val deviceName: String? = null,
    ) : RootCommand(
        listOf("su", "-c", mountWritableFatScript(alias, deviceName)),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
            require(deviceName == null || DEVICE_NAME_RE.matches(deviceName)) {
                "unsupported device name: $deviceName"
            }
        }
    }

    /**
     * 批3：mkntfs 快速格式化 by-name 分区为 NTFS（Windows 系统盘）。
     * deviceName 是设备节点名（如 mmcblk0p59）——刚建的分区还没进 by-name，用它兜底。
     */
    data class FormatVolumeNtfs(
        val mkntfsPath: String,
        val alias: String,
        val deviceName: String? = null,
        val label: String = "Windows",
    ) : RootCommand(
        listOf("su", "-c", formatNtfsScript(mkntfsPath, alias, deviceName, label)),
    ) {
        init {
            requireCleanAbsolutePath(mkntfsPath)
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
            require(deviceName == null || DEVICE_NAME_RE.matches(deviceName)) {
                "unsupported device name: $deviceName"
            }
            require(label.matches(Regex("^[A-Za-z0-9_-]{1,16}$"))) { "invalid volume label: $label" }
        }
    }

    /** 批3：把用户存储里的 ISO 以只读 loop 挂载到应用内挂载根目录下。 */
    data class MountIsoReadOnly(val isoPath: String, val mountDir: String) : RootCommand(
        listOf(
            "su", "-c",
            "mkdir -p ${shQuote(mountDir)} && mount -o loop,ro ${shQuote(isoPath)} ${shQuote(mountDir)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(isoPath)
            requireCleanAbsolutePath(mountDir)
            require(mountDir.startsWith("$VOLUME_MOUNT_ROOT/")) {
                "iso mounts are limited to $VOLUME_MOUNT_ROOT: $mountDir"
            }
        }
    }

    /** 批3：卸载并删除应用内挂载根目录下的挂载点。 */
    data class UnmountAndCleanup(val mountDir: String) : RootCommand(
        listOf(
            "su", "-c",
            "umount ${shQuote(mountDir)} 2>/dev/null || umount -l ${shQuote(mountDir)} 2>/dev/null; " +
                "rmdir ${shQuote(mountDir)} 2>/dev/null; echo OK",
        ),
    ) {
        init {
            requireCleanAbsolutePath(mountDir)
            require(mountDir.startsWith("$VOLUME_MOUNT_ROOT/")) {
                "cleanup is limited to $VOLUME_MOUNT_ROOT: $mountDir"
            }
        }
    }

    /**
     * 批3：把 Windows 分区以可写方式挂载到应用内挂载根（wimlib 应用目标与驱动投放）。
     * ntfs3 内核模块优先，回落 ntfs；两路都不行则响亮失败。
     */
    data class MountVolumeWritable(
        val alias: String,
        val deviceName: String? = null,
    ) : RootCommand(
        listOf("su", "-c", mountWritableScript(alias, deviceName)),
    ) {
        init {
            require(BY_NAME_RE.matches(alias)) { "unsupported by-name node: $alias" }
            require(deviceName == null || DEVICE_NAME_RE.matches(deviceName)) {
                "unsupported device name: $deviceName"
            }
        }
    }

    /** 批3：wimlib-imagex apply 把 install.wim 的第 N 个映像解包到已挂载的 Windows 目录。 */
    data class ApplyWimImage(
        val wimlibPath: String,
        val wimPath: String,
        val imageNumber: Int,
        val targetDir: String,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(wimlibPath)} apply ${shQuote(wimPath)} $imageNumber ${shQuote(targetDir)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(wimlibPath)
            requireCleanAbsolutePath(wimPath)
            requireCleanAbsolutePath(targetDir)
            require(imageNumber in 1..99) { "invalid WIM image number" }
        }
    }

    /**
     * B2 缩容执行：调用内置 pad-f2fs-online-shrink 二进制（assets/tools 推送后授权）。
     * 参数 = <挂载点或文件> <目标块数> <期望块设备节点>；成功输出 JSON {"ok":true,...}。
     * 高风险写操作——调用方（ShrinkTransaction）负责前置校验与人闸确认。
     */
    data class ExecuteF2fsShrink(
        val toolPath: String,
        val target: String,
        val blocks: Long,
        val deviceNode: String,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(toolPath)} ${shQuote(target)} $blocks ${shQuote(deviceNode)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(toolPath)
            requireCleanAbsolutePath(target)
            require(blocks > 0) { "invalid block count" }
            require(DISK_PATH_RE.matches(deviceNode) || BY_NAME_RE.matches(deviceNode)) {
                "unsupported device node: $deviceNode"
            }
        }
    }

    /**
     * B2 GPT 改写：sgdisk 删后重建 userdata 条目到新尺寸（首扇区不动、尾扇区缩小），
     * 并回写类型码、分区名与唯一 GUID（`--new` 会丢这三项，丢失后 by-name 映射与
     * 引用 GUID 的配置在重启后失配）。主备双写由 sgdisk 保证。
     * 高风险写操作——调用方负责 GPT 备份、动态解析与人闸确认。
     */
    data class ResizeGptPartition(
        val sgdiskPath: String,
        val diskPath: String,
        val partitionNumber: Int,
        val newFirstLba: Long,
        val newLastLba: Long,
        val typeCode: String,
        val partitionName: String,
        val uniqueGuid: String? = null,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --delete=$partitionNumber ${shQuote(diskPath)} && " +
                "${shQuote(sgdiskPath)} --new=$partitionNumber:$newFirstLba:$newLastLba " +
                "--typecode=$partitionNumber:$typeCode " +
                "--change-name=$partitionNumber:${shQuote(partitionName)} " +
                (uniqueGuid?.let { "--partition-guid=$partitionNumber:$it " } ?: "") +
                shQuote(diskPath),
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(diskPath)) { "unsupported disk path: $diskPath" }
            require(partitionNumber in 1..128) { "invalid partition number" }
            require(newFirstLba > 0 && newLastLba >= newFirstLba) { "invalid LBA range" }
            require(typeCode.matches(Regex("^[0-9A-Fa-f]{4}$"))) { "invalid type code: $typeCode" }
            require(partitionName.length in 1..36 &&
                partitionName.all { it.isLetterOrDigit() || it == '_' || it == '-' || it == '.' }) {
                "invalid partition name: $partitionName"
            }
            require(uniqueGuid == null ||
                uniqueGuid.matches(Regex("^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$"))) {
                "invalid partition guid: $uniqueGuid"
            }
        }
    }

    /**
     * OEM 型号码只读：getprop ro.vendor.product.oem（OPD2401/2403/2404 族硬件版本码，
     * 同设备不同版本/国版外版区分口径）。单串命令形态（su -c 后整体作为命令串，跨 su
     * 实现语义精确）。真机实证（2026-12-27 OPD2513）：app 进程属性区该键不可见
     * （run-as getprop 返回空，shell 视角=OPD2404）——root 通道是唯一权威读取路径。
     */
    /**
     * 分区管理（DiskGenius 式）：libparted 走 BLKPG ioctl 增删分区。内核在 userdata 被 dm 占着时
     * 不接受 BLKRRPART（EBUSY），只有 parted 这条路能让新分区立刻出现在 /dev/block/sdaN。
     */
    data class PartedRemove(val partedPath: String, val disk: String, val number: Int) : RootCommand(
        listOf("su", "-c", "${shQuote(partedPath)} -s ${shQuote(disk)} rm $number"),
    ) {
        init {
            requireCleanAbsolutePath(partedPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
            require(number in 1..128) { "invalid partition number: $number" }
        }
    }

    data class PartedMkPart(
        val partedPath: String,
        val disk: String,
        val name: String,
        val fs: String,
        val startSector: Long,
        val endSector: Long,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(partedPath)} -s ${shQuote(disk)} unit s mkpart ${shQuote(name)} $fs $startSector $endSector",
        ),
    ) {
        init {
            requireCleanAbsolutePath(partedPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
            require(name.matches(Regex("^[A-Za-z0-9_.-]{1,36}$"))) { "invalid partition name: $name" }
            require(fs in listOf("ntfs", "fat32", "ext4", "linux-swap")) { "invalid fs: $fs" }
            require(startSector > 0 && endSector >= startSector) { "invalid LBA range" }
        }
    }

    /** ntfs-3g（FUSE）挂载：这台机器内核没有 ntfs/ntfs3，这是唯一读写 NTFS 的办法。 */
    data class Ntfs3gMount(val device: String, val mountDir: String, val writable: Boolean = true) : RootCommand(
        listOf(
            "su", "-c",
            "mkdir -p ${shQuote(mountDir)} && /system_ext/bin/ntfs-3g " +
                (if (writable) "-o big_writes " else "-o ro ") +
                "${shQuote(device)} ${shQuote(mountDir)}",
        ),
    ) {
        init {
            require(BLOCK_DEVICE_RE.matches(device)) { "unsupported block device: $device" }
            requireCleanAbsolutePath(mountDir)
            require(mountDir.startsWith("/data/local/tmp/") || mountDir.startsWith("/mnt/")) {
                "mount dir not allowed: $mountDir"
            }
        }
    }

    /**
     * 从 Windows ISO（UDF）里抽出 sources/install.wim（7zz 控制台，aarch64）。
     * 7zz 的 stdout 直接重定向到文件：`7zz x -so <iso> sources/install.wim > out`。
     */
    data class ExtractWimFromIso(val sevenZipPath: String, val isoPath: String, val outPath: String) : RootCommand(
        listOf(
            "su", "-c",
            "mkdir -p ${shQuote(outPath.substringBeforeLast('/'))} && " +
                "${shQuote(sevenZipPath)} x -so ${shQuote(isoPath)} sources/install.wim > ${shQuote(outPath)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sevenZipPath)
            requireCleanAbsolutePath(isoPath)
            requireCleanAbsolutePath(outPath)
            require(isoPath.endsWith(".iso", ignoreCase = true)) { "not an iso: $isoPath" }
        }
    }

    /** ntfsfix -d 清脏位（ntfs-3g 拒绝对脏卷 rw 挂载）。 */
    data class NtfsFix(val device: String) : RootCommand(
        listOf("su", "-c", "/system_ext/bin/ntfsfix -d ${shQuote(device)}"),
    ) {
        init {
            require(BLOCK_DEVICE_RE.matches(device)) { "unsupported block device: $device" }
        }
    }

    /** 卸载任意挂载点。 */
    data class UmountPath(val mountDir: String) : RootCommand(
        listOf("su", "-c", "umount ${shQuote(mountDir)} 2>/dev/null; umount -l ${shQuote(mountDir)} 2>/dev/null; echo OK"),
    ) {
        init {
            requireCleanAbsolutePath(mountDir)
            require(mountDir.startsWith("/data/local/tmp/") || mountDir.startsWith("/mnt/")) {
                "umount dir not allowed: $mountDir"
            }
        }
    }

    /** sgdisk --disk-guid：parted 重写 GPT 会换掉磁盘 GUID（BCD 的 device 会对不上）→ 改回原值。 */
    data class SgdiskSetDiskGuid(val sgdiskPath: String, val disk: String, val guid: String) : RootCommand(
        listOf("su", "-c", "${shQuote(sgdiskPath)} --disk-guid=$guid ${shQuote(disk)}"),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
            require(guid.matches(Regex("^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$"))) {
                "invalid disk guid: $guid"
            }
        }
    }

    /** sgdisk --backup 整盘 GPT 快照（分区管理改动前自动做；父目录不存在时先建）。 */
    data class SgdiskBackupGpt(val sgdiskPath: String, val disk: String, val destPath: String) : RootCommand(
        listOf(
            "su", "-c",
            "mkdir -p ${shQuote(destPath.substringBeforeLast('/'))} && " +
                "${shQuote(sgdiskPath)} --backup=${shQuote(destPath)} ${shQuote(disk)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
            require(destPath.none { it == '\n' || it == '\r' }) { "invalid backup path" }
            require(destPath.substringBeforeLast('/').isNotEmpty()) { "invalid backup path: $destPath" }
        }
    }

    /** sgdisk --change-name：改 GPT 分区名。 */
    data class SgdiskSetName(
        val sgdiskPath: String,
        val disk: String,
        val partitionNumber: Int,
        val name: String,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --change-name=$partitionNumber:${shQuote(name)} ${shQuote(disk)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
            require(partitionNumber in 1..128) { "invalid partition number: $partitionNumber" }
            require(name.matches(Regex("^[A-Za-z0-9_.-]{1,36}$"))) { "invalid partition name: $name" }
        }
    }

    /** sgdisk --typecode：改 GPT 分区类型代码（不做内核刷新）。 */
    data class SgdiskSetTypeCode(
        val sgdiskPath: String,
        val disk: String,
        val partitionNumber: Int,
        val typeCode: String,
    ) : RootCommand(
        listOf(
            "su", "-c",
            "${shQuote(sgdiskPath)} --typecode=$partitionNumber:$typeCode ${shQuote(disk)}",
        ),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
            require(partitionNumber in 1..128) { "invalid partition number: $partitionNumber" }
            require(typeCode.matches(Regex("^[0-9A-Fa-f]{4}$"))) { "invalid type code: $typeCode" }
        }
    }

    /** sgdisk --verify：事务收尾校验 GPT（失败即回滚）。 */
    data class SgdiskVerify(val sgdiskPath: String, val disk: String) : RootCommand(
        listOf("su", "-c", "${shQuote(sgdiskPath)} --verify ${shQuote(disk)}"),
    ) {
        init {
            requireCleanAbsolutePath(sgdiskPath)
            require(DISK_PATH_RE.matches(disk)) { "unsupported disk path: $disk" }
        }
    }

    object GetpropOem : RootCommand(listOf("su", "-c", "getprop ro.vendor.product.oem"))

    private companion object {
        val DISK_PATH_RE = Regex("^/dev/block/(sd[a-z]+|mmcblk\\d+|nvme\\d+n\\d+)$")
        val BY_NAME_RE = Regex("^[A-Za-z0-9_.-]{1,128}$")
        val BOOT_ALIAS_RE = Regex("^boot_[ab]$")
        val BLOCK_DEVICE_RE = Regex(
            "^/dev/block/(dm-\\d+|by-name/[A-Za-z0-9_.-]{1,128}|sd[a-z]+\\d+|" +
                "mmcblk\\d+(p\\d+)?|nvme\\d+n\\d+(p\\d+)?)$",
        )
    }
}

private const val USER_STORAGE_ROOT = "/storage/emulated/0"
private const val VOLUME_MOUNT_ROOT = "/data/local/tmp/caihong-mounts"
private val MOUNT_FS_TYPES = setOf("vfat", "ntfs", "ext4", "exfat")
private val DEVICE_NAME_RE = Regex("^[A-Za-z0-9_.-]{1,128}$")

private fun volumeMountPoint(alias: String): String = "$VOLUME_MOUNT_ROOT/$alias"

private fun shQuote(value: String): String =
    "'" + value.replace("'", "'\\''") + "'"

private fun requireCleanAbsolutePath(path: String) {
    require(path.startsWith("/")) { "path must be absolute: $path" }
    require('\u0000' !in path) { "path contains NUL" }
    require(path.length <= 4096) { "path too long" }
    require(path.split('/').none { it == ".." || it == "." }) {
        "path must not contain dot segments: $path"
    }
}

private fun requireWritableUserPath(path: String) {
    require(path == USER_STORAGE_ROOT || path.startsWith("$USER_STORAGE_ROOT/")) {
        "writes are limited to $USER_STORAGE_ROOT: $path"
    }
}

private fun discoverVolumesScript(aliases: List<String>): String {
    // mksh arithmetic is 32-bit on Android; blockdev returns the full 64-bit byte count.
    val aliasList = aliases.joinToString(" ") { shQuote(it) }
    return "for a in $aliasList; do " +
        "f=\"/dev/block/by-name/\$a\"; [ -e \"\$f\" ] || continue; " +
        "t=\$(readlink -f \"\$f\" 2>/dev/null || readlink \"\$f\" 2>/dev/null); b=\${t##*/}; " +
        "n=\$(blockdev --getsize64 \"\$t\" 2>/dev/null); " +
        "if [ -z \"\$n\" ] || [ \"\$n\" -le 0 ] 2>/dev/null; then " +
        "s=\$(cat \"/sys/class/block/\$b/size\" 2>/dev/null); " +
        "if [ -n \"\$s\" ] && [ \"\$s\" -gt 0 ] 2>/dev/null; then " +
        "n=\$(printf '%s' \"\$s\" | awk '{printf \"%.0f\", \$1*512}'); fi; fi; " +
        "ty=\$(blkid -s TYPE -o value \"\$f\" 2>/dev/null); " +
        "printf '%s|%s|%s|%s\\n' \"\$a\" \"\$b\" \"\$n\" \"\$ty\"; done"
}

private fun mountVolumeScript(alias: String, fsType: String, deviceName: String?): String {
    val fs = fsType.lowercase()
    val byName = "/dev/block/by-name/$alias"
    val mountPoint = volumeMountPoint(alias)
    // 批 8：显式 fs 优先、自动探测兜底（toybox mount -o ro）；失败诊断进 stdout
    // （RootExec.run 合并 stderr），UI 通知条可显示原因——旧口径失败静默。
    val command = when (fs) {
        "vfat", "exfat" -> "mount -t ${shQuote(fs)} -o ro \$dev \"\$d\" 2>/dev/null || " +
            "mount -o ro \$dev \"\$d\""
        // NTFS 内核模块优先（ntfs3 → ntfs）；ntfs-3g 是 FUSE 用户态程序，原生
        // Android 不存在，只作末位兜底。
        "ntfs" -> "mount -t ntfs3 -o ro \$dev \"\$d\" 2>/dev/null || " +
            "mount -t ntfs -o ro \$dev \"\$d\" 2>/dev/null || " +
            "ntfs-3g -o ro \$dev \"\$d\""
        "ext4" -> "mount -t ext4 -o ro,noload \$dev \"\$d\" 2>/dev/null || " +
            "mount -t ext4 -o ro \$dev \"\$d\""
        else -> "exit 2"
    }
    // 批 9：by-name 符号链接不可用时回退发现期解析的直连设备路径；失败分支追加
    // 内核 fs 支持注记与 blkid 类型——ESP 类失败下一次真机测试即可定位根因。
    val fallback = deviceName
        ?.takeIf { DEVICE_NAME_RE.matches(it) }
        ?.let { "[ -b \"\$dev\" ] || dev=${shQuote("/dev/block/$it")}; " }
        .orEmpty()
    return "d=${shQuote(mountPoint)}; " +
        "dev=${shQuote(byName)}; " +
        fallback +
        "[ -b \"\$dev\" ] || { echo \"no block node for $alias\"; exit 4; }; " +
        "mkdir -p \"\$d\" || { echo \"cannot create mount point\"; exit 1; }; " +
        "umount \"\$d\" 2>/dev/null; " +
        "$command; rc=\$?; " +
        "if [ \$rc -ne 0 ]; then rmdir \"\$d\" 2>/dev/null; " +
        "grep -q ${shQuote(fs)} /proc/filesystems 2>/dev/null || " +
        "echo \"note: kernel lists no $fs support\"; " +
        "echo \"blkid: \$(blkid -s TYPE -o value \"\$dev\" 2>/dev/null)\"; " +
        "echo \"mount failed (exit \$rc): $fs \$dev\"; exit \$rc; fi; " +
        "grep -q \" \$d \" /proc/mounts || { " +
        "umount \"\$d\" 2>/dev/null; rmdir \"\$d\" 2>/dev/null; " +
        "echo \"mounted but not visible in /proc/mounts\"; exit 3; }; echo OK"
}

private fun unmountVolumeScript(alias: String): String {
    val mountPoint = volumeMountPoint(alias)
    return "d=${shQuote(mountPoint)}; " +
        "umount \"\$d\" 2>/dev/null || umount -l \"\$d\" 2>/dev/null; rc=\$?; " +
        "rmdir \"\$d\" 2>/dev/null; exit \$rc"
}

private fun mountWritableScript(alias: String, deviceName: String?): String {
    val fs = "ntfs"
    val byName = "/dev/block/by-name/$alias"
    val mountPoint = volumeMountPoint(alias)
    val fallback = deviceName
        ?.takeIf { DEVICE_NAME_RE.matches(it) }
        ?.let { "[ -b \"\$dev\" ] || dev=${shQuote("/dev/block/$it")}; " }
        .orEmpty()
    return "d=${shQuote(mountPoint)}; " +
        "dev=${shQuote(byName)}; " +
        fallback +
        "[ -b \"\$dev\" ] || { echo \"no block node for $alias\"; exit 4; }; " +
        "mkdir -p \"\$d\" || { echo \"cannot create mount point\"; exit 1; }; " +
        "umount \"\$d\" 2>/dev/null; " +
        "mount -t ntfs3 -o rw \$dev \"\$d\" 2>/dev/null || mount -t $fs -o rw \$dev \"\$d\" 2>/dev/null; rc=\$?; " +
        "if [ \$rc -ne 0 ]; then rmdir \"\$d\" 2>/dev/null; " +
        "grep -q \" \$d \" /proc/mounts && { echo \"mounted read-only only\"; umount \"\$d\"; rmdir \"\$d\"; exit 5; }; " +
        "echo \"writable ntfs mount failed (exit \$rc)\"; exit \$rc; fi; " +
        "grep -q \" \$d \" /proc/mounts || { umount \"\$d\" 2>/dev/null; rmdir \"\$d\" 2>/dev/null; " +
        "echo \"mounted but not visible in /proc/mounts\"; exit 3; }; echo OK"
}

private fun mountWritableFatScript(alias: String, deviceName: String?): String {
    val byName = "/dev/block/by-name/$alias"
    val mountPoint = volumeMountPoint(alias)
    val fallback = deviceName
        ?.takeIf { DEVICE_NAME_RE.matches(it) }
        ?.let { "[ -b \"\$dev\" ] || dev=${shQuote("/dev/block/$it")}; " }
        .orEmpty()
    return "d=${shQuote(mountPoint)}; " +
        "dev=${shQuote(byName)}; " +
        fallback +
        "[ -b \"\$dev\" ] || { echo \"no block node for $alias\"; exit 4; }; " +
        "mkdir -p \"\$d\" || { echo \"cannot create mount point\"; exit 1; }; " +
        "umount \"\$d\" 2>/dev/null; " +
        "mount -t vfat -o rw \$dev \"\$d\" 2>/dev/null || mount -o rw \$dev \"\$d\" 2>/dev/null; rc=\$?; " +
        "if [ \$rc -ne 0 ]; then rmdir \"\$d\" 2>/dev/null; " +
        "echo \"writable vfat mount failed (exit \$rc)\"; exit \$rc; fi; " +
        "grep -q \" \$d \" /proc/mounts || { umount \"\$d\" 2>/dev/null; rmdir \"\$d\" 2>/dev/null; " +
        "echo \"mounted but not visible in /proc/mounts\"; exit 3; }; echo OK"
}

/**
 * B2 FAT32 格式化脚本：by-name 节点优先、发现期设备名回退（同 mountVolumeScript 口径）；
 * 格式化前释放应用内挂载点与设备上的任何挂载；mkfs.fat -F 32 强制 FAT32（ESP 口径）；
 * 成功回读 blkid 类型输出 `OK:<type>`，失败响亮退出（诊断进 stdout 供 UI 通知条显示）。
 */
private fun formatNtfsScript(mkfsPath: String, alias: String, deviceName: String?, label: String): String {
    val clean = deviceName?.takeIf { DEVICE_NAME_RE.matches(it) }
        ?: return "${shQuote(mkfsPath)} -f -L $label /dev/block/by-name/$alias"
    val byName = "/dev/block/by-name/$alias"
    return "dev=${shQuote(byName)}; " +
        "[ -b \"\$dev\" ] || dev=${shQuote("/dev/block/$clean")}; " +
        "[ -b \"\$dev\" ] || { echo \"no block node for $alias\"; exit 4; }; " +
        "${shQuote(mkfsPath)} -f -L ${shQuote(label)} \"\$dev\""
}

private fun formatFat32Script(mkfsPath: String, alias: String, deviceName: String?): String {
    val byName = "/dev/block/by-name/$alias"
    val mountPoint = volumeMountPoint(alias)
    val fallback = deviceName
        ?.takeIf { DEVICE_NAME_RE.matches(it) }
        ?.let { "[ -b \"\$dev\" ] || dev=${shQuote("/dev/block/$it")}; " }
        .orEmpty()
    return "dev=${shQuote(byName)}; " +
        fallback +
        "[ -b \"\$dev\" ] || { echo \"no block node for $alias\"; exit 4; }; " +
        "umount ${shQuote(mountPoint)} 2>/dev/null; " +
        "umount \"\$dev\" 2>/dev/null; " +
        "${shQuote(mkfsPath)} -F 32 \"\$dev\"; rc=\$?; " +
        "if [ \$rc -ne 0 ]; then echo \"mkfs.fat failed (exit \$rc)\"; exit \$rc; fi; " +
        "ty=\$(blkid -s TYPE -o value \"\$dev\" 2>/dev/null); " +
        "echo \"OK:\$ty\""
}

/** UEFI 启动项只读脚本：逐变量输出 ===<label> 节头 + 文件原始内容（首 4 字节为
 *  属性头，解析处跳过）。efivars 数据为 ASCII/小整数，<0x80 字节经 readText 一一
 *  解码，NUL 保留为 \u0000；启动项名 UTF-16LE，去 \u0000 即可读。 */
private fun uefiBootEntriesScript(): String =
    "d=/sys/firmware/efi/efivars; " +
        "[ -d \"\$d\" ] || { echo NOEFIVARS; exit 0; }; " +
        "for f in \"\$d\"/BootOrder \"\$d\"/Boot[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]; do " +
        "[ -e \"\$f\" ] || continue; " +
        "printf '===%s\\n' \"\$(basename \"\$f\")\"; " +
        "cat \"\$f\" 2>/dev/null; " +
        "printf '\\n'; done"

private fun listDirectoryScript(path: String): String =
    "find -L ${shQuote(path)} -mindepth 1 -maxdepth 1 -print0 2>/dev/null | " +
        "while IFS= read -r -d '' p; do " +
        "if [ -d \"\$p\" ]; then k=d; else k=f; fi; " +
        "s=\$(stat -c %s \"\$p\" 2>/dev/null); m=\$(stat -c %Y \"\$p\" 2>/dev/null); " +
        "[ -n \"\$s\" ] || s=0; [ -n \"\$m\" ] || m=0; " +
        "printf '%s|%s|%s|%s\\n' \"\$k\" \"\$s\" \"\$m\" \"\$p\"; done"

private fun copyScript(sources: List<String>, destinationDir: String): String =
    "cp -a " + (sources + destinationDir).joinToString(" ") { shQuote(it) }

private fun moveScript(sources: List<String>, destinationDir: String): String =
    "mv " + (sources + destinationDir).joinToString(" ") { shQuote(it) }

/** 批 9：只读卷复制出卷——cp -R 不保留来源属性，随后逐项修属主/权限/SELinux
 *  标签（root 直写共享存储的默认产物应用不可读；PrepareShare 同款修复口径）。
 *  修复步骤尽力而为（2>/dev/null），仅 cp 退出码决定成败。 */
private fun copyFromVolumeScript(
    sources: List<String>,
    destinationDir: String,
    appUid: Int,
): String {
    val fixups = sources.joinToString(" ") { source ->
        val dest = "$destinationDir/${source.substringAfterLast('/')}"
        "d=${shQuote(dest)}; " +
            "chown -R $appUid:$appUid \"\$d\" 2>/dev/null; " +
            "find \"\$d\" -type d -exec chmod 755 {} + 2>/dev/null; " +
            "find \"\$d\" -type f -exec chmod 644 {} + 2>/dev/null; " +
            "restorecon -R \"\$d\" 2>/dev/null; "
    }
    return "cp -R " + (sources + destinationDir).joinToString(" ") { shQuote(it) } +
        " || exit \$?; " + fixups + "echo OK"
}

sealed class RootResult {
    /** 退出码 0：stdout 全量。 */
    data class Ok(val stdout: String, val exitCode: Int) : RootResult()

    /** 无 su/环境异常（未授权前也可能落此）：降级显示，不报错上屏。 */
    data class Denied(val message: String) : RootResult()

    /** 执行错误/非零退出/超时（含授权被拒）。 */
    data class Failed(val message: String) : RootResult()
}

object RootExec {
    private const val TIMEOUT_SECONDS = 10L

    /**
     * su 解析候选（真机实证驱动，2026-12-27 OPD2513/SDK 37）：应用进程 exec("su") 报
     * ENOENT（error=2）而 adb shell which su=/system/bin/su、KernelSU（ksu/ksud）在位——
     * 定制 ROM 应用进程 PATH 解析面与 shell 域异构。候选=先 PATH 解析，再绝对路径
     * （KernelSU/Magisk su 挂载点位置异构全覆盖）；启动异常（ENOENT 等）换下一候选，
     * 执行成功但非零退出短路返回 Failed（su 存在但命令失败，换候选无意义）。
     */
    private val SU_CANDIDATES = listOf("su", "/system/bin/su", "/system/xbin/su", "/sbin/su")

    fun run(command: RootCommand, timeoutSeconds: Long = TIMEOUT_SECONDS): RootResult {
        // 命令白名单 argv 首元素恒为 "su"（gen P2 守卫不变：唯一执行点，白名单外编译期不可达）
        val rest = command.argv.drop(1)
        var lastMessage: String? = null
        for (candidate in SU_CANDIDATES) {
            try {
                val process =
                    ProcessBuilder(listOf(candidate) + rest).redirectErrorStream(true).start()
                val out = process.inputStream.bufferedReader().readText()
                if (!process.waitFor(timeoutSeconds, TimeUnit.SECONDS)) {
                    process.destroyForcibly()
                    return RootResult.Failed("timeout ${timeoutSeconds}s (su=$candidate)")
                }
                val code = process.exitValue()
                if (code == 0) return RootResult.Ok(out, code)
                return RootResult.Failed("exit=$code: ${out.take(200)} (su=$candidate)")
            } catch (e: Exception) {
                lastMessage = "${e.message} (su=$candidate)"
            }
        }
        return RootResult.Denied(lastMessage ?: "root unavailable")
    }

    /**
     * dd 的 stdout 是原始二进制，不能和现有文本探针共用 redirectErrorStream。
     * stderr 单独并发排空，stdout 直接流入调用方输出流，避免把大分区缓存进内存。
     */
    fun backup(command: RootCommand.BackupByName, output: OutputStream): RootResult {
        val rest = command.argv.drop(1)
        var lastMessage: String? = null
        for (candidate in SU_CANDIDATES) {
            var started: Process? = null
            try {
                val process = ProcessBuilder(listOf(candidate) + rest).start()
                started = process
                val errors = StringBuilder()
                val errorReader = Thread {
                    runCatching {
                        process.errorStream.bufferedReader().useLines { lines ->
                            lines.forEach { line ->
                                if (errors.length < 400) errors.append(line).append('\n')
                            }
                        }
                    }
                }.apply {
                    isDaemon = true
                    start()
                }
                process.inputStream.use { input -> input.copyTo(output, 1 shl 20) }
                val code = process.waitFor()
                errorReader.join()
                if (code == 0) return RootResult.Ok("", code)
                return RootResult.Failed(
                    "exit=$code: ${errors.toString().trim().take(200)} (su=$candidate)",
                )
            } catch (e: Exception) {
                started?.destroyForcibly()
                lastMessage = "${e.message} (su=$candidate)"
            }
        }
        return RootResult.Denied(lastMessage ?: "root unavailable")
    }
}

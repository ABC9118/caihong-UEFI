package com.caihong.flashshell.engine

import android.content.Context
import com.caihong.flashshell.data.BootRequestPage
import com.caihong.flashshell.data.CombinedBootPatcher
import com.caihong.flashshell.data.ShrinkGuardrails
import java.io.File
import java.io.RandomAccessFile
import java.security.MessageDigest

/**
 * 合体 boot 修补编排（部署页组 A「合体 boot 修补」）：读活动槽 boot 分区（或用户文件）
 * → [CombinedBootPatcher] 计划 → 写回 boot 分区 → sha256 回读校验。
 *
 * 数据流全部走文件，不把 192 MiB 镜像读进内存：
 *   work/source-<alias>.img    活动槽 dd 出来的原厂镜像（同时充当备份）
 *   work/patched-<alias>.img   打完补丁、要写回的镜像
 *   boot-backups/<alias>-<ts>.img  写盘成功后的原厂备份（供 `dd` 手改或下次重打）
 */
class CombinedBootTransaction(private val context: Context) {

    private val workDir = File(context.filesDir, "boot-patch").apply { mkdirs() }
    private val backupDir = File(context.filesDir, "boot-backups").apply { mkdirs() }

    data class Snapshot(
        val alias: String,
        val source: File,
        val layout: CombinedBootPatcher.Layout,
        val sha256: String,
        val fromDevice: Boolean,
    )

    sealed class Inspect {
        data class Ok(val snapshot: Snapshot) : Inspect()
        data class Failed(val message: String) : Inspect()
    }

    sealed class Result {
        data class Done(
            val alias: String,
            val newKernelSize: Long,
            val seq: Long,
            val sha256: String,
            val backup: File?,
        ) : Result()

        data class Failed(val stage: String, val message: String) : Result()
    }

    /** 活动槽（ro.boot.slot_suffix → a/b）；读不到返回 null。 */
    fun activeSlot(): String? {
        val raw = (RootExec.run(RootCommand.Getprop("ro.boot.slot_suffix")) as? RootResult.Ok)?.stdout
        return ShrinkGuardrails.normalizeSlot(raw)
    }

    /** 活动槽的 boot 分区别名（boot_a / boot_b）。 */
    fun activeBootAlias(): String? = activeSlot()?.let { "boot_$it" }

    /** dd 活动槽 boot 分区到应用私有目录并解析布局（阻塞，调用方须在 IO 线程）。 */
    fun inspectDevice(alias: String): Inspect {
        val dest = File(workDir, "source-$alias.img")
        dest.delete()
        val dump = RootExec.run(
            RootCommand.DumpBootToFile(alias, dest.absolutePath, context.applicationInfo.uid),
            timeoutSeconds = IO_TIMEOUT_SECONDS,
        )
        if (dump !is RootResult.Ok) return Inspect.Failed("读取 $alias 失败：${describe(dump)}")
        if (!dest.exists() || dest.length() == 0L) return Inspect.Failed("读取 $alias 后未找到镜像文件")
        return snapshotOf(alias, dest, fromDevice = true)
    }

    /** 用用户自带的 boot 镜像作为修补源（复制到私有目录再解析）。 */
    fun inspectFile(alias: String, file: File): Inspect {
        if (!file.exists()) return Inspect.Failed("文件不存在：${file.name}")
        val dest = File(workDir, "source-$alias.img")
        try {
            file.copyTo(dest, overwrite = true)
        } catch (e: Exception) {
            return Inspect.Failed("复制 ${file.name} 失败：${e.message}")
        }
        return snapshotOf(alias, dest, fromDevice = false)
    }

    private fun snapshotOf(alias: String, file: File, fromDevice: Boolean): Inspect {
        val layout = try {
            CombinedBootPatcher.inspect(readerOf(file), file.length())
        } catch (e: CombinedBootPatcher.InvalidBoot) {
            return Inspect.Failed(e.message ?: "不是可修补的 boot 镜像")
        } catch (e: Exception) {
            return Inspect.Failed("解析 boot 镜像失败：${e.message}")
        }
        return Inspect.Ok(Snapshot(alias, file, layout, sha256Hex(file), fromDevice))
    }

    /**
     * 打补丁并写回 boot 分区。target=0 默认 Android（选择器仍可按请求页切 UEFI），
     * 1 = 新镜像默认进 UEFI；fd 是用户自选的 4 MiB UEFI 固件（不再内置）。
     * 阻塞，调用方须在 IO 线程。
     */
    fun apply(snapshot: Snapshot, target: Int, fd: ByteArray): Result {
        val alias = snapshot.alias
        val out = File(workDir, "patched-$alias.img")
        val plan = try {
            snapshot.source.copyTo(out, overwrite = true)
            val existingPage = readAt(out, snapshot.layout.reqFile, CombinedBootPatcher.PAGE)
            CombinedBootPatcher.plan(
                layout = snapshot.layout,
                fd = fd,
                shim = loadAsset("caihong-bootshim.bin"),
                selector = loadAsset("caihong-selector.bin"),
                target = target,
                existingRequestPage = existingPage,
            )
        } catch (e: CombinedBootPatcher.InvalidBoot) {
            return Result.Failed("plan", e.message ?: "合体计划失败")
        } catch (e: Exception) {
            return Result.Failed("plan", "合体计划异常：${e.message}")
        }

        try {
            RandomAccessFile(out, "rw").use { raf ->
                for (patch in plan.patches) {
                    raf.seek(patch.offset)
                    raf.write(patch.bytes)
                }
                raf.fd.sync()
            }
        } catch (e: Exception) {
            return Result.Failed("patch", "写补丁失败：${e.message}")
        }

        // 回读自检：布局放大到新 kernel_size，请求页记录可仲裁且 target 一致。
        val verify = try {
            val layout = CombinedBootPatcher.inspect(readerOf(out), out.length())
            val rec = BootRequestPage.decode(readAt(out, plan.reqFile, CombinedBootPatcher.PAGE))
            Triple(layout, rec, sha256Hex(out))
        } catch (e: Exception) {
            return Result.Failed("verify", "补丁回读自检失败：${e.message}")
        }
        val (layout, record, localSha) = verify
        if (layout.kernelSize != plan.newKernelSize) {
            return Result.Failed("verify", "kernel_size 回读 ${layout.kernelSize} != ${plan.newKernelSize}")
        }
        if (record == null || record.target != target || record.seq != plan.seq) {
            return Result.Failed("verify", "请求页回读不符（记录不可仲裁或 target/seq 不符）")
        }

        val write = RootExec.run(
            RootCommand.WriteBootFromFile(alias, out.absolutePath),
            timeoutSeconds = IO_TIMEOUT_SECONDS,
        )
        if (write !is RootResult.Ok) return Result.Failed("write", "写入 $alias 失败：${describe(write)}")

        val deviceSha = (RootExec.run(RootCommand.Sha256ByName(alias), timeoutSeconds = IO_TIMEOUT_SECONDS) as? RootResult.Ok)
            ?.stdout?.trim()?.substringBefore(' ')
        if (deviceSha != localSha) {
            return Result.Failed("readback", "回读摘要不符：设备=${deviceSha ?: "?"} 本地=$localSha")
        }

        val backup = File(backupDir, "$alias-${System.currentTimeMillis()}.img")
        val kept = if (snapshot.fromDevice && snapshot.source.renameTo(backup)) {
            backup
        } else {
            runCatching { snapshot.source.copyTo(backup, overwrite = true) }.getOrNull()
        }
        out.delete()
        return Result.Done(alias, plan.newKernelSize, plan.seq, localSha, kept)
    }

    /** 清理暂存镜像（备份保留在 boot-backups/）。 */
    fun clearStaged() {
        workDir.listFiles()?.forEach { it.delete() }
    }

    private companion object {
        /** 192 MiB 分区的 dd / sha256sum 需要的时间远大于探针命令的 10s。 */
        const val IO_TIMEOUT_SECONDS = 180L
    }

    private fun loadAsset(name: String): ByteArray =
        context.assets.open("boot/$name").use { it.readBytes() }

    private fun readerOf(file: File) = CombinedBootPatcher.Reader { offset, length ->
        RandomAccessFile(file, "r").use { raf ->
            val total = raf.length()
            if (offset < 0 || offset >= total) return@Reader ByteArray(0)
            val len = minOf(length.toLong(), total - offset).toInt()
            val buf = ByteArray(len)
            raf.seek(offset)
            raf.readFully(buf)
            buf
        }
    }

    private fun readAt(file: File, offset: Long, length: Int): ByteArray =
        readerOf(file).read(offset, length)

    private fun sha256Hex(file: File): String {
        val digest = MessageDigest.getInstance("SHA-256")
        file.inputStream().use { input ->
            val buf = ByteArray(1 shl 20)
            while (true) {
                val n = input.read(buf)
                if (n <= 0) break
                digest.update(buf, 0, n)
            }
        }
        return digest.digest().joinToString("") { "%02x".format(it) }
    }

    private fun describe(result: RootResult): String = when (result) {
        is RootResult.Failed -> result.message
        is RootResult.Denied -> result.message
        is RootResult.Ok -> "exit ${result.exitCode}"
    }
}

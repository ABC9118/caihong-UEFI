package com.caihong.flashshell.data

import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest

/**
 * 合体 boot 修补（tools/combined-boot/combine_caihong_boot.py 的 Kotlin 移植）。
 *
 * 原厂 boot 镜像（header_version=4，header_size=1584，kernel 段是原始 arm64 Image）
 * 一字节不改内核与 AVB，只在零填充区追加：
 *
 *   PAGE+span+0x00000  请求页 4 KiB（CHSB2 v2 记录，见 [BootRequestPage]）
 *   PAGE+span+0x10000  选择器槽 64 KiB
 *   PAGE+span+0x20000  Mu BootShim（112 B）
 *   PAGE+span+0x20000+shim  UEFI FD（4 MiB 原始）
 *
 * 并放大 boot 头的 kernel_size、把 Image code1（PAGE+4）改成跳到选择器的 B。
 * span = Image 头 image_size（内核内存跨度），载荷落在 BSS 之外。
 *
 * 本对象只做解析与“写什么/写到哪”的计划（[Patch]），所有 I/O 由调用方
 * （引擎用 RandomAccessFile）完成，因此可在 JVM 单测里跑合成镜像。
 */
object CombinedBootPatcher {

    const val PAGE = 4096
    const val FOOTER_BYTES = 64
    const val SEL_SLOT = 0x10000
    const val FD_SIZE = 0x400000
    const val FD_BASE = 0xA7100000L
    const val HEADER_SIZE = 1584
    const val HEADER_VERSION = 4
    const val GENERATION_BYTES = 16

    /** 请求页 + 选择器槽 + FD 的最小占用；BootShim 挤在选择器槽和 FD 之间。 */
    const val MIN_PAYLOAD_BYTES = 2 * SEL_SLOT + FD_SIZE

    class InvalidBoot(message: String) : Exception(message)

    /** 随机读抽象：引擎实现为 RandomAccessFile，单测实现为内存数组。 */
    fun interface Reader {
        fun read(offset: Long, length: Int): ByteArray
    }

    data class Layout(
        val size: Long,
        val kernelSize: Long,
        val span: Long,
        val stext: Long,
        val code1: Int,
        val vbmetaOffset: Long,
        val vbmetaSize: Long,
        val reqFile: Long,
        val selFile: Long,
        val shimFile: Long,
        val payloadAvailable: Long,
    ) {
        val requestSector: Long get() = reqFile / 512
        val selLoadKrel: Long get() = span + SEL_SLOT
    }

    /** 待写入的一区块：文件偏移 + 字节。 */
    class Patch(val offset: Long, val bytes: ByteArray)

    class Plan(
        val patches: List<Patch>,
        val newKernelSize: Long,
        val reqFile: Long,
        val selFile: Long,
        val shimFile: Long,
        val fdFile: Long,
        val payloadEnd: Long,
        val target: Int,
        val seq: Long,
        val generation: ByteArray,
    )

    private fun fail(message: String): Nothing = throw InvalidBoot(message)

    private fun alignUp(value: Long, page: Long): Long = ((value + page - 1) / page) * page

    fun sha256(bytes: ByteArray): ByteArray =
        MessageDigest.getInstance("SHA-256").digest(bytes)

    fun sha256Hex(bytes: ByteArray): String =
        sha256(bytes).joinToString("") { "%02x".format(it) }

    /** 解析 boot 镜像布局；任何与已验证原厂布局不符都在这里响亮失败。 */
    fun inspect(reader: Reader, size: Long): Layout {
        if (size <= 0L || size % PAGE != 0L) fail("分区尺寸不是页对齐：$size")
        val header = reader.read(0, PAGE)
        if (header.size != PAGE) fail("boot 头读取不足（${header.size} 字节）")
        if (String(header, 0, 8, Charsets.US_ASCII) != "ANDROID!") {
            fail("不是 Android boot 镜像（magic 不匹配）")
        }
        val h = ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN)
        val kernelSize = h.getInt(8).toLong() and 0xFFFFFFFFL
        val headerSize = h.getInt(20).toLong() and 0xFFFFFFFFL
        val headerVersion = h.getInt(40).toLong() and 0xFFFFFFFFL
        if (headerVersion != HEADER_VERSION.toLong()) {
            fail("header_version=$headerVersion，本机 ABL 要求 v4")
        }
        if (headerSize != HEADER_SIZE.toLong()) {
            fail("header_size=$headerSize，与已验证的原厂布局不符")
        }
        if (kernelSize < 64L || PAGE + kernelSize > size) fail("kernel_size 越界：$kernelSize")

        val khead = reader.read(PAGE.toLong(), 24)
        if (khead.size != 24) fail("kernel 段头读取不足")
        if (khead[0] != 'M'.code.toByte() || khead[1] != 'Z'.code.toByte()) {
            fail("kernel 段不是原始 arm64 Image（缺 MZ）")
        }
        val k = ByteBuffer.wrap(khead).order(ByteOrder.LITTLE_ENDIAN)
        val code1 = k.getInt(4)
        val span = k.getLong(16)
        val branch = decodeB(code1) ?: fail("Image code1 不是 B 指令，无法定位 stext")
        val stext = branch + 4
        if (stext < 64L || stext >= kernelSize) fail("stext=$stext 不在 kernel 段内")
        // 原厂镜像 kernel_size ≤ span；只有本工具产出的合体镜像才会放大 kernel_size 越过 span
        // （载荷落在 span 边界之后，须能读到合法的 CHSB2 请求页）。
        val probeAt = PAGE.toLong() + span
        val patchedByUs = span < kernelSize && probeAt + PAGE <= size &&
            BootRequestPage.decode(reader.read(probeAt, PAGE)) != null
        if (span < kernelSize && !patchedByUs) {
            fail("image_size($span) < kernel_size($kernelSize)，内存跨度异常")
        }

        val footer = reader.read(size - FOOTER_BYTES, FOOTER_BYTES)
        if (footer.size != FOOTER_BYTES || String(footer, 0, 4, Charsets.US_ASCII) != "AVBf") {
            fail("末尾 64 字节不是 AVBf footer")
        }
        val f = ByteBuffer.wrap(footer).order(ByteOrder.BIG_ENDIAN)
        val vbOffset = f.getLong(20)
        val vbSize = f.getLong(28)
        val footerStart = size - FOOTER_BYTES
        if (vbOffset <= 0L || vbSize <= 0L || vbOffset + vbSize > footerStart) {
            fail("vbmeta blob 越界（offset=0x${vbOffset.toString(16)} size=$vbSize）")
        }
        val vbMagic = reader.read(vbOffset, 4)
        if (vbMagic.size != 4 || String(vbMagic, 0, 4, Charsets.US_ASCII) != "AVB0") {
            fail("vbmeta blob 缺失（0x${vbOffset.toString(16)}）")
        }

        val reqFile = PAGE.toLong() + span
        val vbEnd = vbOffset + vbSize
        if (vbEnd > reqFile) fail("vbmeta blob 越界到载荷区（vb_end=0x${vbEnd.toString(16)}）")
        val available = footerStart - reqFile
        if (available < MIN_PAYLOAD_BYTES) fail("零填充区不足：只有 $available 字节")

        // 载荷区之外（内核末尾/vbmeta 之后直到 AVBf）必须全零，否则会踩掉真实数据。
        var cursor = maxOf(PAGE + kernelSize, vbEnd)
        while (cursor < footerStart) {
            val chunk = minOf(1L shl 20, footerStart - cursor).toInt()
            val bytes = reader.read(cursor, chunk)
            if (bytes.size != chunk) fail("读取零填充区失败（0x${cursor.toString(16)}）")
            val bad = bytes.indexOfFirst { it != 0.toByte() }
            if (bad >= 0) {
                fail("零填充区在 0x${(cursor + bad).toString(16)} 处非零，布局假设不成立")
            }
            cursor += chunk
        }

        return Layout(
            size = size,
            kernelSize = kernelSize,
            span = span,
            stext = stext,
            code1 = code1,
            vbmetaOffset = vbOffset,
            vbmetaSize = vbSize,
            reqFile = reqFile,
            selFile = reqFile + SEL_SLOT,
            shimFile = reqFile + 2L * SEL_SLOT,
            payloadAvailable = available,
        )
    }

    /** 用户自选的 UEFI 固件检查：大小必须是 4 MiB，且头部要有 FV 魔数。通过返回 null。 */
    fun fdProblem(fd: ByteArray): String? {
        if (fd.size != FD_SIZE) {
            return "UEFI 固件要正好 4 MiB（当前 %.1f MiB）".format(fd.size / 1048576.0)
        }
        val probe = String(fd, 0, minOf(4096, fd.size), Charsets.US_ASCII)
        if (!probe.contains("_FVH")) return "这不是 UEFI 固件（找不到固件卷头的 _FVH 标记）"
        return null
    }

    /** BootShim 结构校验；通过返回 null，否则返回原因（对应 Python load_shim）。 */
    fun shimProblem(shim: ByteArray): String? {
        if (shim.size < 0x70) return "BootShim 太小：${shim.size}"
        val b = ByteBuffer.wrap(shim).order(ByteOrder.LITTLE_ENDIAN)
        val w0 = b.getInt(0)
        if (w0 and 0xFC000000.toInt() != 0x10000000) return "BootShim 首词不是 ADR 家族（%08X）".format(w0)
        if (b.getLong(8) != FD_BASE) return "BootShim FD_BASE != 0x${FD_BASE.toString(16)}"
        if (b.getLong(0x10) != FD_SIZE.toLong()) return "BootShim FD_SIZE != 0x${FD_SIZE.toString(16)}"
        if (String(shim, 0x38, 4, Charsets.US_ASCII) != "ARMd") return "BootShim 缺 ARMd 魔数"
        return null
    }

    /** 计划写盘内容。existingRequestPage=当前请求页（重打时 seq 递增）。 */
    fun plan(
        layout: Layout,
        fd: ByteArray,
        shim: ByteArray,
        selector: ByteArray,
        target: Int,
        existingRequestPage: ByteArray?,
    ): Plan {
        if (fd.size != FD_SIZE) fail("FD 尺寸 ${fd.size} != 0x${FD_SIZE.toString(16)}（应为原始未压缩 FD）")
        shimProblem(shim)?.let { fail(it) }
        if (selector.isEmpty() || selector.size > SEL_SLOT) fail("选择器 ${selector.size} 字节超出 $SEL_SLOT 槽位")
        if (target != BootRequestPage.TARGET_ANDROID && target != BootRequestPage.TARGET_UEFI) {
            fail("未知的默认目标：$target")
        }

        val fdSha = sha256(fd)
        val generation = fdSha.copyOfRange(0, GENERATION_BYTES)
        val prev = existingRequestPage?.let { BootRequestPage.decode(it) }
        val seq = (prev?.seq ?: 0L) + 1L
        val page = BootRequestPage.page(BootRequestPage.Record(target, seq, generation))

        val selKrel = layout.span + SEL_SLOT
        val code1 = encB(4L, selKrel)
        val shimFile = layout.selFile + SEL_SLOT
        val fdFile = shimFile + shim.size
        val payloadEnd = fdFile + fd.size
        if (payloadEnd > layout.size - FOOTER_BYTES) {
            fail("合体后超出分区容量：需要 $payloadEnd，可用 ${layout.size - FOOTER_BYTES}")
        }
        val newKernelSize = alignUp(payloadEnd, PAGE.toLong())
        if (newKernelSize > layout.size - FOOTER_BYTES) {
            fail("合体后超出分区容量：需要 $newKernelSize，可用 ${layout.size - FOOTER_BYTES}")
        }

        val selectorSlot = ByteArray(SEL_SLOT)
        selector.copyInto(selectorSlot, 0, 0, selector.size)

        val patches = ArrayList<Patch>(8)
        patches += Patch(8L, le32(newKernelSize))
        patches += Patch(PAGE.toLong() + 4, code1)
        patches += Patch(layout.reqFile, page)
        patches += Patch(layout.selFile, selectorSlot)
        patches += Patch(shimFile, shim)
        patches += Patch(fdFile, fd)
        val padLen = (newKernelSize - payloadEnd).toInt()
        if (padLen > 0) patches += Patch(payloadEnd, ByteArray(padLen))

        // 旧镜像已带更长的载荷（重打更大 FD）：把旧载荷尾巴清零，避免残留非零数据。
        val oldKernelEnd = PAGE.toLong() + layout.kernelSize
        val newKernelEnd = PAGE.toLong() + newKernelSize
        if (oldKernelEnd > newKernelEnd) {
            patches += Patch(newKernelEnd, ByteArray((oldKernelEnd - newKernelEnd).toInt()))
        }

        selfCheck(layout, patches, selKrel, newKernelSize, page, target)
        return Plan(
            patches = patches,
            newKernelSize = newKernelSize,
            reqFile = layout.reqFile,
            selFile = layout.selFile,
            shimFile = shimFile,
            fdFile = fdFile,
            payloadEnd = payloadEnd,
            target = target,
            seq = seq,
            generation = generation,
        )
    }

    private fun selfCheck(
        layout: Layout,
        patches: List<Patch>,
        selKrel: Long,
        newKernelSize: Long,
        page: ByteArray,
        target: Int,
    ) {
        val code1Patch = patches.first { it.offset == PAGE.toLong() + 4 }
        val w = ByteBuffer.wrap(code1Patch.bytes).order(ByteOrder.LITTLE_ENDIAN).getInt(0)
        val dst = decodeB(w) ?: fail("自检失败：code1 不是 B 指令")
        if (dst + 4 != selKrel) fail("自检失败：code1 未指向选择器（got 0x${dst.toString(16)}）")
        val rec = BootRequestPage.decode(page) ?: fail("自检失败：请求页记录仲裁失败")
        if (rec.target != target) fail("自检失败：请求页 target 与期望不符")
        val ks = ByteBuffer.wrap(patches.first { it.offset == 8L }.bytes).order(ByteOrder.LITTLE_ENDIAN).getInt(0)
        if ((ks.toLong() and 0xFFFFFFFFL) != newKernelSize) fail("自检失败：kernel_size 未写入")
        val selPatch = patches.first { it.offset == layout.selFile }
        if (selPatch.bytes.size != SEL_SLOT) fail("自检失败：选择器槽尺寸不符")
        if (selPatch.bytes.copyOfRange(SEL_SLOT - 16, SEL_SLOT).any { it != 0.toByte() }) {
            fail("自检失败：选择器槽尾非零")
        }
    }

    // ---------------------------------------------------------------- arm64 编码

    /** B <dst>：pos/dst 是同一内存段内的相对偏移（字节）。 */
    fun encB(pos: Long, dst: Long): ByteArray {
        val delta = dst - pos
        require(delta % 4L == 0L) { "branch target must be 4-byte aligned" }
        val imm26 = delta / 4
        require(imm26 >= -(1L shl 25) && imm26 < (1L shl 25)) { "branch out of +/-128MiB range" }
        return le32(0x14000000L or (imm26 and 0x3FFFFFFL))
    }

    /** B -> 相对字节偏移；非 B 返回 null。 */
    fun decodeB(word: Int): Long? {
        if (word ushr 26 != 5) return null
        var imm26 = (word and 0x3FFFFFF).toLong()
        if (imm26 and 0x2000000L != 0L) imm26 -= 0x4000000L
        return imm26 * 4
    }

    private fun le32(value: Long): ByteArray =
        ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN).putInt(value.toInt()).array()
}

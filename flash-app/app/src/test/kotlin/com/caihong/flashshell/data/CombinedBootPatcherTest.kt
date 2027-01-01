package com.caihong.flashshell.data

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * 合体 boot 修补（批4）：合成原厂镜像 → 巡检 → 计划 → 应用 → 回读自检。
 * 布局常量与 tools/combined-boot/combine_caihong_boot.py 同一套口径。
 */
class CombinedBootPatcherTest {

    private val page = CombinedBootPatcher.PAGE
    private val kernelSize = 4096
    private val span = 8192
    private val imageSize = 8L * 1024 * 1024

    private fun buildStock(): ByteArray {
        val img = ByteArray(imageSize.toInt())
        // boot 头 v4 / header_size 1584
        System.arraycopy("ANDROID!".toByteArray(Charsets.US_ASCII), 0, img, 0, 8)
        lePut(img, 8, kernelSize.toLong(), 4)
        lePut(img, 20, 1584L, 4)
        lePut(img, 40, 4, 4)
        // kernel 段：原始 arm64 Image（code0='MZ'，code1=B 到 stext，image_size=span）
        img[page] = 'M'.code.toByte()
        img[page + 1] = 'Z'.code.toByte()
        val branch = ByteBuffer.allocate(4).order(ByteOrder.LITTLE_ENDIAN)
            .putInt(0x14000000 or 16).array() // imm26=16 -> 目标偏移 64 -> stext 68
        System.arraycopy(branch, 0, img, page + 4, 4)
        lePut(img, page + 8, 0L, 8) // text_offset
        lePut(img, page + 16, span.toLong(), 8) // image_size
        // vbmeta blob 紧跟原厂内核，尾部 AVBf footer 指过来
        val vbOff = page + kernelSize
        System.arraycopy("AVB0".toByteArray(Charsets.US_ASCII), 0, img, vbOff, 4)
        val footer = ByteBuffer.allocate(64).order(ByteOrder.BIG_ENDIAN)
        footer.put("AVBf".toByteArray(Charsets.US_ASCII))
        footer.putInt(1)
        footer.putInt(0)
        footer.putLong(imageSize)
        footer.putLong(vbOff.toLong())
        footer.putLong(64)
        footer.put(ByteArray(28))
        System.arraycopy(footer.array(), 0, img, img.size - 64, 64)
        return img
    }

    private fun lePut(buf: ByteArray, offset: Int, value: Long, bytes: Int) {
        val b = ByteBuffer.allocate(8).order(ByteOrder.LITTLE_ENDIAN).putLong(value).array()
        System.arraycopy(b, 0, buf, offset, bytes)
    }

    private fun shim(): ByteArray {
        val s = ByteArray(112)
        val b = ByteBuffer.wrap(s).order(ByteOrder.LITTLE_ENDIAN)
        b.putInt(0x10000381.toInt())
        b.putInt(0x1400000F)
        b.putLong(CombinedBootPatcher.FD_BASE)
        b.putLong(CombinedBootPatcher.FD_SIZE.toLong())
        System.arraycopy("ARMd".toByteArray(Charsets.US_ASCII), 0, s, 0x38, 4)
        return s
    }

    private fun readerOf(img: ByteArray) = CombinedBootPatcher.Reader { offset, length ->
        if (offset < 0 || offset >= img.size) ByteArray(0)
        else img.copyOfRange(offset.toInt(), minOf(img.size.toLong(), offset + length).toInt())
    }

    private fun apply(img: ByteArray, patches: List<CombinedBootPatcher.Patch>): ByteArray {
        for (p in patches) System.arraycopy(p.bytes, 0, img, p.offset.toInt(), p.bytes.size)
        return img
    }

    @Test
    fun inspect_parses_stock_layout() {
        val img = buildStock()
        val layout = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        assertEquals(kernelSize.toLong(), layout.kernelSize)
        assertEquals(span.toLong(), layout.span)
        assertEquals(68L, layout.stext)
        assertEquals(page.toLong() + span, layout.reqFile)
        assertEquals(layout.reqFile + CombinedBootPatcher.SEL_SLOT, layout.selFile)
        assertEquals(layout.reqFile / 512, layout.requestSector)
        assertEquals(page + kernelSize.toLong(), layout.vbmetaOffset)
    }

    @Test
    fun reject_non_android_magic() {
        val img = buildStock()
        img[0] = 'X'.code.toByte()
        try {
            CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
            throw AssertionError("应当失败")
        } catch (e: CombinedBootPatcher.InvalidBoot) {
            assertTrue(e.message!!.contains("magic"))
        }
    }

    @Test
    fun reject_dirty_padding() {
        val img = buildStock()
        img[page + span + 4096] = 1
        try {
            CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
            throw AssertionError("应当失败")
        } catch (e: CombinedBootPatcher.InvalidBoot) {
            assertTrue(e.message!!.contains("非零"))
        }
    }

    @Test
    fun reject_bad_shim() {
        val img = buildStock()
        val layout = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        val bad = shim().also { it[0x38] = 0 }
        try {
            CombinedBootPatcher.plan(
                layout, ByteArray(CombinedBootPatcher.FD_SIZE), bad, ByteArray(64),
                BootRequestPage.TARGET_ANDROID, null,
            )
            throw AssertionError("应当失败")
        } catch (e: CombinedBootPatcher.InvalidBoot) {
            assertTrue(e.message!!.contains("ARMd"))
        }
    }

    @Test
    fun plan_and_apply_roundtrip() {
        val img = buildStock()
        val stock = img.copyOf()
        val layout = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        val fd = ByteArray(CombinedBootPatcher.FD_SIZE) { (it % 251).toByte() }
        val selector = ByteArray(4184) { 0x55 }
        val plan = CombinedBootPatcher.plan(
            layout, fd, shim(), selector, BootRequestPage.TARGET_UEFI, null,
        )
        assertEquals(1L, plan.seq)
        apply(img, plan.patches)

        // 放大后的镜像仍可被巡检接受，kernel_size 覆盖全部载荷
        val after = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        assertEquals(plan.newKernelSize, after.kernelSize)
        assertEquals(layout.span, after.span)
        assertTrue(plan.newKernelSize > layout.kernelSize)

        // 请求页记录：target/seq/generation(FD sha256[:16]) 正确且非记录区全零
        val reqPage = img.copyOfRange(layout.reqFile.toInt(), layout.reqFile.toInt() + page)
        val rec = BootRequestPage.decode(reqPage)
        assertNotNull(rec)
        assertEquals(BootRequestPage.TARGET_UEFI, rec!!.target)
        assertEquals(1L, rec.seq)
        assertArrayEquals(CombinedBootPatcher.sha256(fd).copyOfRange(0, 16), rec.generation)
        assertTrue(reqPage.copyOfRange(64, page).all { it == 0.toByte() })

        // 选择器槽、BootShim、FD 各就各位
        assertArrayEquals(selector, img.copyOfRange(layout.selFile.toInt(), layout.selFile.toInt() + selector.size))
        val shim = shim()
        assertArrayEquals(shim, img.copyOfRange(plan.shimFile.toInt(), plan.shimFile.toInt() + shim.size))
        assertArrayEquals(fd, img.copyOfRange(plan.fdFile.toInt(), plan.fdFile.toInt() + fd.size))

        // code1 跳到选择器（krel 空间）
        val word = ByteBuffer.wrap(img, page + 4, 4).order(ByteOrder.LITTLE_ENDIAN).getInt()
        assertEquals(layout.selLoadKrel, CombinedBootPatcher.decodeB(word)!! + 4)

        // 内核其余字节、vbmeta、AVB footer 一个都不动
        assertArrayEquals(
            stock.copyOfRange(page + 8, page + kernelSize),
            img.copyOfRange(page + 8, page + kernelSize),
        )
        assertArrayEquals(
            stock.copyOfRange(layout.vbmetaOffset.toInt(), (layout.vbmetaOffset + layout.vbmetaSize).toInt()),
            img.copyOfRange(layout.vbmetaOffset.toInt(), (layout.vbmetaOffset + layout.vbmetaSize).toInt()),
        )
        assertArrayEquals(stock.copyOfRange(stock.size - 64, stock.size), img.copyOfRange(img.size - 64, img.size))
    }

    @Test
    fun replan_increments_seq() {
        val img = buildStock()
        val layout = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        val fd = ByteArray(CombinedBootPatcher.FD_SIZE) { 7 }
        val first = CombinedBootPatcher.plan(
            layout, fd, shim(), ByteArray(64), BootRequestPage.TARGET_ANDROID, null,
        )
        apply(img, first.patches)
        val patched = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        val oldPage = img.copyOfRange(patched.reqFile.toInt(), patched.reqFile.toInt() + page)
        val second = CombinedBootPatcher.plan(
            patched, fd, shim(), ByteArray(64), BootRequestPage.TARGET_ANDROID, oldPage,
        )
        assertEquals(2L, second.seq)
        assertEquals(first.newKernelSize, second.newKernelSize)
    }

    @Test
    fun overflow_selector_slot_rejected() {
        val img = buildStock()
        val layout = CombinedBootPatcher.inspect(readerOf(img), img.size.toLong())
        try {
            CombinedBootPatcher.plan(
                layout, ByteArray(CombinedBootPatcher.FD_SIZE), shim(),
                ByteArray(CombinedBootPatcher.SEL_SLOT + 1), BootRequestPage.TARGET_ANDROID, null,
            )
            throw AssertionError("应当失败")
        } catch (e: CombinedBootPatcher.InvalidBoot) {
            assertTrue(e.message!!.contains("槽位"))
        }
    }
}

package com.caihong.flashshell.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test
import java.nio.ByteBuffer
import java.nio.ByteOrder

/**
 * GptResize 单元测试（批2 补全）：设备节点解析、userdata 条目定位、新尾扇区计算、
 * GUID 保留与 F2FS 检查点计数解析。
 */
class GptResizeTest {

    private val sample = """
        Disk /dev/block/sda: 122142720 sectors, 465.8 GiB
        Sector size (logical/physical): 4096/4096 bytes
        Partition table holds up to 96 entries
        Main partition table begins at sector 2 and ends at sector 4
        First usable sector is 6, last usable sector is 122142714
        Total free space is 0 sectors (0 bytes)

        Number  Start (sector)    End (sector)  Size       Code  Name
           1               6            1285   5.0 MiB    FFFF  uefi_a
          15            2048           99999   374.9 MiB  0700  esp
          58           16384       121536511   463.7 GiB  0700  userdata
    """.trimIndent()

    private val gpt = LivePartitionSource.parseSgdiskPrint(sample, "sda")!!

    @Test
    fun parseDeviceNodeHandlesSdMmcAndNvme() {
        assertEquals("sda" to 58, GptResize.parseDeviceNode("/dev/block/sda58"))
        assertEquals("mmcblk0" to 58, GptResize.parseDeviceNode("/dev/block/mmcblk0p58"))
        assertEquals("nvme0n1" to 58, GptResize.parseDeviceNode("/dev/block/nvme0n1p58"))
        assertNull(GptResize.parseDeviceNode("/dev/block/by-name/userdata"))
        assertNull(GptResize.parseDeviceNode("/dev/block/sda0"))
        assertNull(GptResize.parseDeviceNode("/dev/block/sda"))
    }

    @Test
    fun resolveTargetLocatesUserdataByNameAndChecksNumber() {
        val ref = GptResize.resolveTarget(gpt, "sda", "userdata", 58)
        assertEquals(58, ref.number)
        assertEquals("userdata", ref.name)
        assertEquals("0700", ref.typeCode)
        assertEquals(16384L, ref.firstLba)
        assertEquals(121536511L, ref.lastLba)
        assertEquals(4096L, ref.sectorBytes)
        assertEquals(122142714L, ref.lastUsableLba)
    }

    @Test
    fun resolveTargetRejectsNumberMismatch() {
        assertThrows(GptResize.GptError.PartitionMismatch::class.java) {
            GptResize.resolveTarget(gpt, "sda", "userdata", 57)
        }
    }

    @Test
    fun resolveTargetRejectsMissingPartition() {
        assertThrows(GptResize.GptError.PartitionMissing::class.java) {
            GptResize.resolveTarget(gpt, "sda", "userdata2", 58)
        }
    }

    @Test
    fun newLastLbaAlignsToGptSectorSize() {
        val ref = GptResize.resolveTarget(gpt, "sda", "userdata", 58)
        val finalBytes = 64L shl 30 // 64 GiB
        val expected = 16384 + (finalBytes / 4096) - 1
        assertEquals(expected, GptResize.newLastLba(ref, finalBytes))
    }

    @Test
    fun newLastLbaRejectsNonShrinkAndBadSizes() {
        val ref = GptResize.resolveTarget(gpt, "sda", "userdata", 58)
        val oldBytes = (ref.lastLba - ref.firstLba + 1) * 4096
        assertThrows(GptResize.GptError.NotAShrink::class.java) {
            GptResize.newLastLba(ref, oldBytes)
        }
        assertThrows(GptResize.GptError.InvalidVolumeSize::class.java) {
            GptResize.newLastLba(ref, 12345)
        }
        assertThrows(GptResize.GptError.InvalidVolumeSize::class.java) {
            GptResize.newLastLba(ref, 0)
        }
    }

    @Test
    fun newLastLbaRejectsBeyondUsableSector() {
        val ref = GptResize.resolveTarget(gpt, "sda", "userdata", 58).copy(lastUsableLba = 1000)
        assertThrows(GptResize.GptError.BeyondUsable::class.java) {
            GptResize.newLastLba(ref, 64L shl 30)
        }
    }

    @Test
    fun parsePartitionGuidExtractsFirstValidGuid() {
        val info = """
            Partition GUID code: 0FC63DAF-8483-4772-8E79-3D69D8477DE4 (Linux filesystem)
            Partition unique GUID: 1A2B3C4D-5E6F-7081-92A3-B4C5D6E7F809
            First sector: 16384 (at 64.0 MiB)
        """.trimIndent()
        assertEquals("1A2B3C4D-5E6F-7081-92A3-B4C5D6E7F809", GptResize.parsePartitionGuid(info))
        assertNull(GptResize.parsePartitionGuid("First sector: 16384"))
        assertNull(GptResize.parsePartitionGuid("Partition unique GUID: not-a-guid"))
    }

    @Test
    fun typeCodeAndNameValidators() {
        assertTrue(GptResize.isValidTypeCode("0700"))
        assertTrue(GptResize.isValidTypeCode("ffff"))
        assertTrue(!GptResize.isValidTypeCode("700"))
        assertTrue(!GptResize.isValidTypeCode("0700; rm"))
        assertTrue(GptResize.isValidPartitionName("userdata"))
        assertTrue(!GptResize.isValidPartitionName("user data"))
        assertTrue(!GptResize.isValidPartitionName("'$(id)'"))
        assertTrue(!GptResize.isValidPartitionName("x".repeat(37)))
    }

    private fun checkpointBytes(version: Long, user: Long, valid: Long): ByteArray {
        val buf = ByteArray(64)
        ByteBuffer.wrap(buf, 0, 8).order(ByteOrder.LITTLE_ENDIAN).putLong(version)
        ByteBuffer.wrap(buf, 8, 8).order(ByteOrder.LITTLE_ENDIAN).putLong(user)
        ByteBuffer.wrap(buf, 16, 8).order(ByteOrder.LITTLE_ENDIAN).putLong(valid)
        return buf
    }

    @Test
    fun parseCheckpointReadsCountsAndRejectsContradictions() {
        val cp = F2fsShrink.parseCheckpoint(checkpointBytes(7, 1000, 400))!!
        assertEquals(7L, cp.version)
        assertEquals(1000L, cp.userBlockCount)
        assertEquals(400L, cp.validBlockCount)
        assertEquals(400 * 4096L, F2fsShrink.usedBytesOf(F2fsShrink.CheckpointCounts(1000, 400)))
        assertNull(F2fsShrink.parseCheckpoint(checkpointBytes(7, 1000, 1001)))
        assertNull(F2fsShrink.parseCheckpoint(checkpointBytes(7, 0, 0)))
        assertNull(F2fsShrink.parseCheckpoint(ByteArray(8)))
    }

    @Test
    fun checkpointVersionOrderWrapsAsUnsigned() {
        assertTrue(F2fsShrink.isNewerCheckpoint(9, 8))
        assertTrue(!F2fsShrink.isNewerCheckpoint(8, 8))
        assertTrue(!F2fsShrink.isNewerCheckpoint(8, 9))
        // 0xFFFF... 之后回绕到 0：新版本号（0）应判定为更新
        assertTrue(F2fsShrink.isNewerCheckpoint(0, -1L))
        assertTrue(!F2fsShrink.isNewerCheckpoint(-1L, 0))
    }
}

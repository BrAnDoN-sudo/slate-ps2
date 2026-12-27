package com.slateps2.app

import com.slateps2.app.data.BiosManager
import com.slateps2.app.model.BiosStatus
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class BiosManagerTest {
    private fun writeEntry(buf: ByteArray, off: Int, name: String, size: Int) {
        val bytes = name.toByteArray(Charsets.US_ASCII)
        bytes.copyInto(buf, off)
        buf[off + 12] = (size and 0xFF).toByte()
        buf[off + 13] = ((size ushr 8) and 0xFF).toByte()
        buf[off + 14] = ((size ushr 16) and 0xFF).toByte()
        buf[off + 15] = ((size ushr 24) and 0xFF).toByte()
    }

    @Test
    fun validatesStandard4MbUsaBios() {
        val data = ByteArray(BiosManager.STANDARD_BIOS_BYTES)
        val romver = "0160AC20010704\u0000".toByteArray(Charsets.US_ASCII)
        romver.copyInto(data, 0x10)
        writeEntry(data, 0x100, "RESET", 16)
        writeEntry(data, 0x110, "ROMVER", romver.size)
        writeEntry(data, 0x120, "ROMDIR", 64)
        writeEntry(data, 0x130, "OSDSYS", 128)

        val info = BiosManager.validateBiosBytes("SCPH-39001.bin", data)
        assertEquals(BiosStatus.VALID, info.status)
        assertEquals("USA", info.region)
        assertEquals("1.60", info.version)
        assertEquals("2001-07-04", info.buildDate)
        assertEquals(64, info.sha256.length)
    }

    @Test
    fun rejectsZipArchive() {
        val zip = byteArrayOf('P'.code.toByte(), 'K'.code.toByte(), 3, 4, 0, 0)
        val info = BiosManager.validateBiosBytes("bios.zip", zip)
        assertEquals(BiosStatus.INVALID, info.status)
        assertTrue(info.message.contains("archive", ignoreCase = true))
    }
}

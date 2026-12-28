package com.slateps2.app.data

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import com.slateps2.app.model.BiosInfo
import com.slateps2.app.model.BiosStatus
import java.io.File
import java.io.FileOutputStream
import java.security.MessageDigest

class BiosManager(private val context: Context) {
    val biosDir: File = File(context.filesDir, "system/pcsx2/bios").apply { mkdirs() }

    /**
     * Copies a user-selected PS2 BIOS file via SAF directly into SlatePS2's
     * private bios/ directory using an atomic temp-file swap, then validates it.
     */
    fun importBiosFromUri(uri: Uri): BiosInfo {
        val originalName = queryDisplayName(uri) ?: "ps2_bios.bin"
        val safeName = originalName.replace(Regex("[^A-Za-z0-9._-]"), "_")
        val tempFile = File(biosDir, "$safeName.importing")

        val bytes = try {
            context.contentResolver.openInputStream(uri)?.use { input ->
                val data = input.readBytes()
                if (data.size <= MAX_BIOS_BYTES) {
                    FileOutputStream(tempFile).use { it.write(data) }
                }
                data
            } ?: return BiosInfo(
                status = BiosStatus.INVALID,
                fileName = safeName,
                message = "Could not read the selected file."
            )
        } catch (ex: Exception) {
            tempFile.delete()
            return BiosInfo(
                status = BiosStatus.INVALID,
                fileName = safeName,
                message = "Import failed: ${ex.message ?: "unknown error"}"
            )
        }

        val info = validateBiosBytes(safeName, bytes)
        if (info.status == BiosStatus.INVALID) {
            tempFile.delete()
            return info
        }

        // Replace previous BIOS cleanly so users never end up with stale broken files.
        val destFile = File(biosDir, safeName)
        if (destFile.exists()) destFile.delete()
        if (!tempFile.renameTo(destFile)) {
            tempFile.delete()
            return info.copy(
                status = BiosStatus.INVALID,
                message = "Validation passed, but moving BIOS into app storage failed."
            )
        }
        return info
    }

    fun getInstalledBios(): BiosInfo {
        val ignoredExts = setOf("importing", "mec", "nvm", "bak", "tmp", "ini", "txt", "json")
        val preferredExts = setOf("bin", "rom", "bios", "dump")
        val candidates = biosDir.listFiles { f ->
            f.isFile && f.extension.lowercase() !in ignoredExts
        }?.sortedWith(
            compareByDescending<File> { it.length() >= MIN_BIOS_BYTES }
                .thenByDescending { it.extension.lowercase() in preferredExts }
                .thenByDescending { it.length() }
                .thenByDescending { it.lastModified() }
        ).orEmpty()

        if (candidates.isEmpty()) return BiosInfo()

        var firstResult: BiosInfo? = null
        for (file in candidates) {
            val res = try {
                validateBiosBytes(file.name, file.readBytes())
            } catch (ex: Exception) {
                BiosInfo(
                    status = BiosStatus.INVALID,
                    fileName = file.name,
                    message = "Could not read stored BIOS: ${ex.message}"
                )
            }
            if (res.status == BiosStatus.VALID || res.status == BiosStatus.WARNING) {
                return res
            }
            if (firstResult == null) firstResult = res
        }
        return firstResult ?: BiosInfo()
    }

    fun removeInstalledBios() {
        biosDir.listFiles()?.forEach { it.delete() }
    }

    private fun queryDisplayName(uri: Uri): String? {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { cursor ->
                if (cursor.moveToFirst()) {
                    val idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (idx >= 0) return cursor.getString(idx)
                }
            }
        return uri.lastPathSegment
    }

    companion object {
        const val STANDARD_BIOS_BYTES = 4 * 1024 * 1024
        const val MIN_BIOS_BYTES = 256 * 1024
        const val MAX_BIOS_BYTES = 16 * 1024 * 1024

        fun validateBiosBytes(fileName: String, data: ByteArray): BiosInfo {
            if (data.isEmpty()) {
                return BiosInfo(BiosStatus.INVALID, fileName, 0, message = "Selected file is empty.")
            }
            if (isArchiveMagic(data)) {
                return BiosInfo(
                    BiosStatus.INVALID,
                    fileName,
                    data.size.toLong(),
                    message = "This is a compressed archive (.zip/.7z/.rar). Extract the BIOS .bin file first."
                )
            }
            if (isElfMagic(data)) {
                return BiosInfo(
                    BiosStatus.INVALID,
                    fileName,
                    data.size.toLong(),
                    message = "This is an ELF executable, not a PS2 BIOS dump."
                )
            }
            if (data.size > MAX_BIOS_BYTES) {
                return BiosInfo(
                    BiosStatus.INVALID,
                    fileName,
                    data.size.toLong(),
                    message = "File is too large to be a PS2 BIOS (did you select a game ISO?)."
                )
            }

            val sha = sha256Hex(data)
            val romdirOff = findRomdirOffset(data)
            if (romdirOff < 0) {
                return BiosInfo(
                    status = BiosStatus.INVALID,
                    fileName = fileName,
                    sizeBytes = data.size.toLong(),
                    sha256 = sha,
                    message = "No valid PS2 ROMDIR table found in this file."
                )
            }

            var runningOffset = 0L
            var romverOffset = 0L
            var romverSize = 0
            var hasReset = false
            var hasOsdsys = false

            var i = 0
            while (i < 512 && romdirOff + (i + 1) * 16 <= data.size) {
                val base = romdirOff + i * 16
                if (data[base] == 0.toByte()) break
                val name = String(data, base, 10, Charsets.US_ASCII).trimEnd('\u0000')
                val size = readLe32(data, base + 12)
                if (name == "RESET") hasReset = true
                if (name == "OSDSYS") hasOsdsys = true
                if (name == "ROMVER") {
                    romverOffset = runningOffset
                    romverSize = size
                }
                runningOffset += ((size.toLong() + 15L) and 15L.inv())
                i++
            }

            var region = "UNKNOWN"
            var version = ""
            var buildDate = ""
            if (romverSize > 0 && romverOffset + romverSize <= data.size) {
                val raw = String(
                    data,
                    romverOffset.toInt(),
                    romverSize.coerceAtMost(32),
                    Charsets.US_ASCII
                ).trimEnd('\u0000', '\n', '\r')
                if (raw.length >= 6) {
                    if (raw.substring(0, 4).all { it.isDigit() }) {
                        version = "${raw.substring(0, 2).toInt()}.${raw.substring(2, 4)}"
                    }
                    region = when (raw[4].uppercaseChar()) {
                        'A' -> "USA"
                        'E' -> "EUR"
                        'J' -> "JPN"
                        'H' -> "ASIA"
                        'C' -> "CHN"
                        else -> "UNKNOWN"
                    }
                }
                if (raw.length >= 14 && raw.substring(6, 14).all { it.isDigit() }) {
                    buildDate = "${raw.substring(6, 10)}-${raw.substring(10, 12)}-${raw.substring(12, 14)}"
                }
            }

            if (!hasReset) {
                return BiosInfo(
                    status = BiosStatus.INVALID,
                    fileName = fileName,
                    sizeBytes = data.size.toLong(),
                    sha256 = sha,
                    region = region,
                    version = version,
                    buildDate = buildDate,
                    message = "ROMDIR table is missing the RESET module."
                )
            }

            val status = if (data.size == STANDARD_BIOS_BYTES && hasOsdsys) {
                BiosStatus.VALID
            } else {
                BiosStatus.WARNING
            }
            val msg = if (status == BiosStatus.VALID) {
                "Valid 4 MB PS2 BIOS ready to use."
            } else {
                "PS2 ROMDIR found, but size/layout differs from a standard 4 MB retail BIOS."
            }

            return BiosInfo(
                status = status,
                fileName = fileName,
                sizeBytes = data.size.toLong(),
                sha256 = sha,
                region = region,
                version = version,
                buildDate = buildDate,
                message = msg
            )
        }

        private fun isArchiveMagic(d: ByteArray): Boolean {
            if (d.size >= 4 && d[0] == 'P'.code.toByte() && d[1] == 'K'.code.toByte()) return true
            if (d.size >= 4 && d[0] == 'R'.code.toByte() && d[1] == 'a'.code.toByte() && d[2] == 'r'.code.toByte()) return true
            if (d.size >= 6 && d[0] == '7'.code.toByte() && d[1] == 'z'.code.toByte()) return true
            return false
        }

        private fun isElfMagic(d: ByteArray): Boolean =
            d.size >= 4 && d[0] == 0x7F.toByte() && d[1] == 'E'.code.toByte() &&
                d[2] == 'L'.code.toByte() && d[3] == 'F'.code.toByte()

        private fun findRomdirOffset(data: ByteArray): Int {
            val sig = byteArrayOf(
                'R'.code.toByte(), 'E'.code.toByte(), 'S'.code.toByte(), 'E'.code.toByte(), 'T'.code.toByte(),
                0, 0, 0, 0, 0
            )
            val limit = data.size.coerceAtMost(512 * 1024)
            var off = 0
            while (off + 64 <= limit) {
                var match = true
                for (k in sig.indices) {
                    if (data[off + k] != sig[k]) {
                        match = false
                        break
                    }
                }
                if (match) {
                    for (idx in 1 until 32) {
                        val pos = off + idx * 16
                        if (pos + 16 > data.size || data[pos] == 0.toByte()) break
                        val label = String(data, pos, 6, Charsets.US_ASCII)
                        if (label == "ROMDIR") return off
                    }
                }
                off += 16
            }
            return -1
        }

        private fun readLe32(d: ByteArray, off: Int): Int =
            (d[off].toInt() and 0xFF) or
                ((d[off + 1].toInt() and 0xFF) shl 8) or
                ((d[off + 2].toInt() and 0xFF) shl 16) or
                ((d[off + 3].toInt() and 0xFF) shl 24)

        private fun sha256Hex(data: ByteArray): String {
            val digest = MessageDigest.getInstance("SHA-256").digest(data)
            return digest.joinToString("") { "%02x".format(it) }
        }
    }
}

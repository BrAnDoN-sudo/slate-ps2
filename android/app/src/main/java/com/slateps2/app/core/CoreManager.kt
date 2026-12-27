package com.slateps2.app.core

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import com.slateps2.app.model.CoreModuleInfo
import com.slateps2.app.model.DriverPackInfo
import java.io.File
import java.io.FileOutputStream

class CoreManager(private val context: Context) {
    val coresDir: File = File(context.filesDir, "cores").apply { mkdirs() }
    val driversDir: File = File(context.filesDir, "drivers").apply { mkdirs() }
    val systemDir: File = File(context.filesDir, "system").apply { mkdirs() }
    val resourcesDir: File = File(systemDir, "pcsx2/resources").apply { mkdirs() }

    companion object {
        const val PINNED_ARMSX2_COMMIT = "68122704675408cfb032120f91aada0998003a91"
        const val RECOMMENDED_MALISX2_VERSION = "v0.8.1"
        const val RECOMMENDED_MALISX2_ASSET = "malisx2-0.8.1-62af14b8d4.zip"
    }

    fun listCoreModules(): List<CoreModuleInfo> {
        val libretroSo = File(coresDir, "armsx2_libretro.so")
        val hasResources = resourcesDir.listFiles()?.isNotEmpty() == true
        val installed = libretroSo.exists()
        val note = when {
            installed && hasResources ->
                "Ready (${libretroSo.length() / (1024 * 1024)} MB · commit ${PINNED_ARMSX2_COMMIT.take(7)})"
            installed ->
                "Core found, but pcsx2/resources/ is empty — import matching resource pack"
            else ->
                "Modular pack (${PINNED_ARMSX2_COMMIT.take(7)}) — kept out of base APK. Build via ci-armsx2-module.yml"
        }
        return listOf(
            CoreModuleInfo(
                id = "armsx2",
                displayName = "ARMSX2 Core (libretro)",
                targetArch = "arm64-v8a",
                license = "GPL-3.0",
                installed = installed,
                statusNote = note
            ),
            CoreModuleInfo(
                id = "stub",
                displayName = "Slate Diagnostic Core",
                targetArch = "arm64-v8a",
                license = "GPL-3.0",
                installed = true,
                statusNote = "Built-in test core to verify BIOS, ROM picker, and DualShock 2 controls"
            )
        )
    }

    fun listDriverPacks(activeDriverName: String): List<DriverPackInfo> {
        val packs = mutableListOf(
            DriverPackInfo(
                id = "system",
                name = "System Vulkan",
                targetGpu = "Device default (works out of the box)",
                filePath = null,
                active = activeDriverName == "System Vulkan"
            )
        )
        driversDir.listFiles { f -> f.isFile && f.extension.lowercase() == "zip" }
            ?.sortedBy { it.name.lowercase() }
            ?.forEach { file ->
                packs.add(
                    DriverPackInfo(
                        id = file.nameWithoutExtension,
                        name = file.nameWithoutExtension,
                        targetGpu = "Imported custom Vulkan driver pack",
                        filePath = file.absolutePath,
                        active = activeDriverName == file.nameWithoutExtension
                    )
                )
            }
        return packs
    }

    fun importDriverPack(uri: Uri): Result<DriverPackInfo> = runCatching {
        val name = queryDisplayName(uri) ?: "custom_driver.zip"
        require(name.endsWith(".zip", ignoreCase = true)) {
            "Select a custom Vulkan driver .zip pack (e.g., MaliSX2 or Turnip)."
        }
        val safeName = name.replace(Regex("[^A-Za-z0-9._-]"), "_")
        val dest = File(driversDir, safeName)
        val tmp = File(driversDir, "$safeName.tmp")
        context.contentResolver.openInputStream(uri)?.use { input ->
            FileOutputStream(tmp).use { output -> input.copyTo(output) }
        } ?: error("Unable to open selected driver archive.")
        if (dest.exists()) dest.delete()
        check(tmp.renameTo(dest)) { "Failed to move driver pack into app directory." }
        DriverPackInfo(
            id = dest.nameWithoutExtension,
            name = dest.nameWithoutExtension,
            targetGpu = "Imported custom Vulkan driver pack",
            filePath = dest.absolutePath,
            active = false
        )
    }

    fun importCoreModule(uri: Uri): Result<String> = runCatching {
        val name = queryDisplayName(uri) ?: "armsx2_libretro.so"
        require(name.endsWith(".so", ignoreCase = true)) {
            "Select an Android ARM64 modular core (.so) file such as armsx2_libretro.so."
        }
        val safeName = name.replace(Regex("[^A-Za-z0-9._-]"), "_")
        val dest = File(coresDir, safeName)
        val tmp = File(coresDir, "$safeName.tmp")
        val md = java.security.MessageDigest.getInstance("SHA-256")
        context.contentResolver.openInputStream(uri)?.use { input ->
            FileOutputStream(tmp).use { output ->
                val buf = ByteArray(65536)
                while (true) {
                    val n = input.read(buf)
                    if (n <= 0) break
                    md.update(buf, 0, n)
                    output.write(buf, 0, n)
                }
            }
        } ?: error("Unable to read selected core module.")
        if (dest.exists()) dest.delete()
        check(tmp.renameTo(dest)) { "Failed to move core module into app storage." }
        val sha = md.digest().joinToString("") { "%02x".format(it) }
        "Imported $safeName (SHA-256: ${sha.take(12)}…)"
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
}

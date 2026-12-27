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

    fun listCoreModules(): List<CoreModuleInfo> {
        val armsx2So = File(coresDir, "libcore_armsx2.so")
        return listOf(
            CoreModuleInfo(
                id = "armsx2",
                displayName = "ARMSX2 Core",
                targetArch = "arm64-v8a",
                license = "GPL-3.0",
                installed = armsx2So.exists(),
                statusNote = if (armsx2So.exists()) {
                    "Modular core installed (${armsx2So.length() / (1024 * 1024)} MB)"
                } else {
                    "Not bundled in base APK — Phase 2 modular pack (libcore_armsx2.so)"
                }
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

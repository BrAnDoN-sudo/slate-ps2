package com.slateps2.app.core

import android.content.Context
import android.net.Uri
import android.provider.OpenableColumns
import com.slateps2.app.model.CoreModuleInfo
import com.slateps2.app.model.DriverPackInfo
import java.io.File
import java.io.FileOutputStream
import java.security.MessageDigest

data class ResolvedCore(
    val id: String,
    val displayName: String,
    val adapterSoPath: String,
    val engineSoPath: String?,
    val isBundled: Boolean
)

class CoreManager(private val context: Context) {
    val coresDir: File = File(context.filesDir, "cores").apply { mkdirs() }
    val driversDir: File = File(context.filesDir, "drivers").apply { mkdirs() }
    val systemDir: File = File(context.filesDir, "system").apply { mkdirs() }
    val resourcesDir: File = File(systemDir, "pcsx2/resources").apply { mkdirs() }
    val nativeLibDir: String = context.applicationInfo.nativeLibraryDir

    companion object {
        const val PINNED_ARMSX2_COMMIT = "68122704675408cfb032120f91aada0998003a91"
        const val RECOMMENDED_MALISX2_VERSION = "v0.8.1"
        const val RECOMMENDED_MALISX2_ASSET = "malisx2-0.8.1-62af14b8d4.zip"
        const val RECOMMENDED_MALISX2_URL =
            "https://github.com/bmdhacks/malisx2/releases/download/v0.8.1/malisx2-0.8.1-62af14b8d4.zip"
        const val RECOMMENDED_MALISX2_SHA256_URL =
            "https://github.com/bmdhacks/malisx2/releases/download/v0.8.1/malisx2-0.8.1-62af14b8d4.zip.sha256"
        const val BUNDLED_ARMSX2_NAME = "libarmsx2_libretro.so"
    }

    /**
     * Copies bundled `assets/pcsx2/resources/` (when built with the Full APK CI
     * workflow) into `filesDir/system/pcsx2/resources/` on first launch.
     */
    fun ensureBundledResources() {
        val assetRoot = "pcsx2/resources"
        val hasAsset = runCatching { context.assets.list(assetRoot)?.isNotEmpty() == true }.getOrDefault(false)
        if (!hasAsset) return
        val marker = File(resourcesDir, ".slate_extracted_$PINNED_ARMSX2_COMMIT")
        if (marker.exists()) return
        runCatching {
            copyAssetTree(assetRoot, resourcesDir)
            marker.writeText(PINNED_ARMSX2_COMMIT)
        }
    }

    private fun copyAssetTree(assetPath: String, destDir: File) {
        val entries = context.assets.list(assetPath) ?: return
        if (entries.isEmpty()) {
            destDir.parentFile?.mkdirs()
            context.assets.open(assetPath).use { input ->
                FileOutputStream(destDir).use { output -> input.copyTo(output) }
            }
            return
        }
        destDir.mkdirs()
        for (entry in entries) {
            copyAssetTree("$assetPath/$entry", File(destDir, entry))
        }
    }

    private fun isBundledLibPresent(soname: String): Boolean {
        if (File(nativeLibDir, soname).exists()) return true
        return NativeCoreBridge.isNativeLoaded && NativeCoreBridge.nativeCanOpenLibrary(soname)
    }

    fun getBundledArmsx2File(): File? {
        val f = File(nativeLibDir, BUNDLED_ARMSX2_NAME)
        return if (f.exists()) f else null
    }

    fun listCoreModules(): List<CoreModuleInfo> {
        val bundledFile = getBundledArmsx2File()
        val hasBundledArmsx2 = bundledFile != null || isBundledLibPresent(BUNDLED_ARMSX2_NAME)
        val importedArmsx2 = File(coresDir, "armsx2_libretro.so")
        val hasResources = resourcesDir.listFiles()?.isNotEmpty() == true
        val armsx2Available = hasBundledArmsx2 || importedArmsx2.exists()
        val armsx2Note = when {
            hasBundledArmsx2 && hasResources ->
                "Bundled in APK (commit ${PINNED_ARMSX2_COMMIT.take(7)})" +
                    (bundledFile?.let { " · ${it.length() / (1024 * 1024)} MB" } ?: "")
            hasBundledArmsx2 ->
                "Bundled in APK (extracting resources…)"
            importedArmsx2.exists() && hasResources ->
                "Imported (${importedArmsx2.length() / (1024 * 1024)} MB · custom)"
            importedArmsx2.exists() ->
                "Imported, but pcsx2/resources/ is empty"
            else ->
                "Not bundled in base APK — install Full APK build or import Android ARM64 .so"
        }

        val modules = mutableListOf(
            CoreModuleInfo(
                id = "armsx2",
                displayName = "ARMSX2 Core (libretro)",
                targetArch = "arm64-v8a",
                license = "GPL-3.0",
                installed = armsx2Available,
                statusNote = armsx2Note
            )
        )
        if (com.slateps2.app.BuildConfig.INCLUDE_STUB_CORE) {
            modules.add(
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

        // Include any additional user-imported .so modular cores so users can switch freely.
        coresDir.listFiles { f ->
            f.isFile && f.extension.equals("so", ignoreCase = true) && f.name != "armsx2_libretro.so"
        }?.sortedBy { it.name.lowercase() }?.forEach { file ->
            val id = "custom:${file.nameWithoutExtension}"
            modules.add(
                CoreModuleInfo(
                    id = id,
                    displayName = file.nameWithoutExtension,
                    targetArch = "arm64-v8a",
                    license = "User-supplied",
                    installed = true,
                    statusNote = "Imported modular core (${file.length() / (1024 * 1024)} MB)"
                )
            )
        }
        return modules
    }

    fun resolveCoreSelection(preferredId: String, overrideId: String? = null): ResolvedCore {
        val requested = overrideId?.takeIf { it.isNotBlank() } ?: preferredId

        if (com.slateps2.app.BuildConfig.INCLUDE_STUB_CORE && requested == "stub") {
            return ResolvedCore(
                id = "stub",
                displayName = "Slate Diagnostic Core",
                adapterSoPath = "libcore_stub.so",
                engineSoPath = null,
                isBundled = true
            )
        }

        if (requested.startsWith("custom:")) {
            val base = requested.removePrefix("custom:")
            val customFile = File(coresDir, "$base.so")
            if (customFile.exists()) {
                return ResolvedCore(
                    id = requested,
                    displayName = base,
                    adapterSoPath = "libcore_armsx2.so",
                    engineSoPath = customFile.absolutePath,
                    isBundled = false
                )
            }
        }

        if (isBundledLibPresent(BUNDLED_ARMSX2_NAME)) {
            return ResolvedCore(
                id = "armsx2",
                displayName = "ARMSX2 (Bundled)",
                adapterSoPath = "libcore_armsx2.so",
                engineSoPath = BUNDLED_ARMSX2_NAME,
                isBundled = true
            )
        }

        val imported = File(coresDir, "armsx2_libretro.so")
        if (imported.exists()) {
            return ResolvedCore(
                id = "armsx2",
                displayName = "ARMSX2 (Imported)",
                adapterSoPath = "libcore_armsx2.so",
                engineSoPath = imported.absolutePath,
                isBundled = false
            )
        }

        return if (com.slateps2.app.BuildConfig.INCLUDE_STUB_CORE) {
            ResolvedCore(
                id = "stub",
                displayName = "Slate Diagnostic Core",
                adapterSoPath = "libcore_stub.so",
                engineSoPath = null,
                isBundled = true
            )
        } else {
            ResolvedCore(
                id = "armsx2",
                displayName = "ARMSX2",
                adapterSoPath = "libcore_armsx2.so",
                engineSoPath = BUNDLED_ARMSX2_NAME,
                isBundled = true
            )
        }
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

    fun importCoreModule(uri: Uri): Result<String> = runCatching {
        val name = queryDisplayName(uri) ?: "armsx2_libretro.so"
        require(name.endsWith(".so", ignoreCase = true)) {
            "Select an Android ARM64 modular core (.so) file such as armsx2_libretro.so."
        }
        val safeName = name.replace(Regex("[^A-Za-z0-9._-]"), "_")
        val dest = File(coresDir, safeName)
        val tmp = File(coresDir, "$safeName.tmp")
        val md = MessageDigest.getInstance("SHA-256")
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

    /**
     * Downloads MaliSX2 v0.8.1 from GitHub Releases and verifies its SHA-256
     * against the official `.sha256` sidecar before moving it into `drivers/`.
     */
    fun fetchMaliSx2Driver(): Result<DriverPackInfo> = runCatching {
        val expectedSha = downloadText(RECOMMENDED_MALISX2_SHA256_URL)
            .trim()
            .split(Regex("\\s+"))
            .firstOrNull()
            ?.lowercase()
            ?.takeIf { Regex("[0-9a-f]{64}").matches(it) }
            ?: error("Could not verify MaliSX2 SHA-256 checksum file.")

        val dest = File(driversDir, RECOMMENDED_MALISX2_ASSET)
        val tmp = File(driversDir, "$RECOMMENDED_MALISX2_ASSET.downloading")
        val md = MessageDigest.getInstance("SHA-256")
        val conn = (java.net.URL(RECOMMENDED_MALISX2_URL).openConnection() as java.net.HttpURLConnection).apply {
            instanceFollowRedirects = true
            connectTimeout = 15_000
            readTimeout = 30_000
        }
        try {
            val code = conn.responseCode
            check(code in 200..299) { "Download failed (HTTP $code)." }
            conn.inputStream.use { input ->
                FileOutputStream(tmp).use { output ->
                    val buf = ByteArray(65536)
                    while (true) {
                        val n = input.read(buf)
                        if (n <= 0) break
                        md.update(buf, 0, n)
                        output.write(buf, 0, n)
                    }
                }
            }
        } catch (ex: Exception) {
            tmp.delete()
            throw ex
        } finally {
            conn.disconnect()
        }

        val actualSha = md.digest().joinToString("") { "%02x".format(it) }
        if (actualSha != expectedSha) {
            tmp.delete()
            error("SHA-256 mismatch (expected ${expectedSha.take(12)}…, got ${actualSha.take(12)}…).")
        }

        if (dest.exists()) dest.delete()
        check(tmp.renameTo(dest)) { "Failed to move verified driver pack into app storage." }
        DriverPackInfo(
            id = dest.nameWithoutExtension,
            name = dest.nameWithoutExtension,
            targetGpu = "Arm Mali v7/v9/v11 (Pixel 8a Mali-G715)",
            filePath = dest.absolutePath,
            active = true
        )
    }

    private fun downloadText(urlStr: String): String {
        val conn = (java.net.URL(urlStr).openConnection() as java.net.HttpURLConnection).apply {
            instanceFollowRedirects = true
            connectTimeout = 15_000
            readTimeout = 15_000
        }
        return try {
            check(conn.responseCode in 200..299) { "Failed to fetch $urlStr (HTTP ${conn.responseCode})." }
            conn.inputStream.bufferedReader().use { it.readText() }
        } finally {
            conn.disconnect()
        }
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

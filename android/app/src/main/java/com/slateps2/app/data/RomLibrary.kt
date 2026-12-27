package com.slateps2.app.data

import android.content.Context
import android.content.Intent
import android.net.Uri
import android.provider.OpenableColumns
import androidx.documentfile.provider.DocumentFile
import com.slateps2.app.model.RomItem
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.UUID

class RomLibrary(private val context: Context) {
    private val indexFile = File(context.filesDir, "rom_library.json")
    private val supportedExts = setOf("iso", "chd", "cso", "bin", "cue", "elf")

    fun loadRoms(): List<RomItem> {
        if (!indexFile.exists()) return emptyList()
        return runCatching {
            val arr = JSONArray(indexFile.readText())
            List(arr.length()) { i ->
                val o = arr.getJSONObject(i)
                RomItem(
                    id = o.getString("id"),
                    title = o.getString("title"),
                    fileName = o.getString("fileName"),
                    uriString = o.getString("uriString"),
                    extension = o.getString("extension"),
                    sizeBytes = o.optLong("sizeBytes", 0L),
                    serial = o.optString("serial", ""),
                    coreOverride = o.optString("coreOverride", "").ifBlank { null }
                )
            }
        }.getOrDefault(emptyList())
    }

    fun addSingleRom(uri: Uri): List<RomItem> {
        persistReadPermission(uri)
        val name = queryDisplayName(uri) ?: "game.iso"
        val ext = name.substringAfterLast('.', "").lowercase()
        val existing = loadRoms().toMutableList()
        if (ext in supportedExts && existing.none { it.uriString == uri.toString() }) {
            existing.add(
                RomItem(
                    id = UUID.randomUUID().toString(),
                    title = cleanTitle(name),
                    fileName = name,
                    uriString = uri.toString(),
                    extension = ".$ext",
                    sizeBytes = querySize(uri)
                )
            )
            saveRoms(existing)
        }
        return existing.sortedBy { it.title.lowercase() }
    }

    fun scanFolder(treeUri: Uri): List<RomItem> {
        persistReadPermission(treeUri)
        val docDir = DocumentFile.fromTreeUri(context, treeUri) ?: return loadRoms()
        val existing = loadRoms().toMutableList()
        val known = existing.map { it.uriString }.toMutableSet()

        docDir.listFiles().forEach { file ->
            if (!file.isFile) return@forEach
            val name = file.name ?: return@forEach
            val ext = name.substringAfterLast('.', "").lowercase()
            if (ext !in supportedExts) return@forEach
            val uriStr = file.uri.toString()
            if (uriStr in known) return@forEach
            known.add(uriStr)
            existing.add(
                RomItem(
                    id = UUID.randomUUID().toString(),
                    title = cleanTitle(name),
                    fileName = name,
                    uriString = uriStr,
                    extension = ".$ext",
                    sizeBytes = file.length()
                )
            )
        }
        saveRoms(existing)
        return existing.sortedBy { it.title.lowercase() }
    }

    fun removeRom(id: String): List<RomItem> {
        val next = loadRoms().filterNot { it.id == id }
        saveRoms(next)
        return next
    }

    fun setCoreOverride(id: String, coreId: String?): List<RomItem> {
        val next = loadRoms().map { if (it.id == id) it.copy(coreOverride = coreId) else it }
        saveRoms(next)
        return next
    }

    private fun saveRoms(roms: List<RomItem>) {
        val arr = JSONArray()
        roms.forEach { r ->
            arr.put(
                JSONObject().apply {
                    put("id", r.id)
                    put("title", r.title)
                    put("fileName", r.fileName)
                    put("uriString", r.uriString)
                    put("extension", r.extension)
                    put("sizeBytes", r.sizeBytes)
                    put("serial", r.serial)
                    put("coreOverride", r.coreOverride ?: "")
                }
            )
        }
        indexFile.writeText(arr.toString(2))
    }

    private fun persistReadPermission(uri: Uri) {
        runCatching {
            context.contentResolver.takePersistableUriPermission(
                uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION
            )
        }
    }

    private fun cleanTitle(fileName: String): String =
        fileName.substringBeforeLast('.').replace('_', ' ').trim()

    private fun queryDisplayName(uri: Uri): String? {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null)
            ?.use { c ->
                if (c.moveToFirst()) {
                    val idx = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
                    if (idx >= 0) return c.getString(idx)
                }
            }
        return uri.lastPathSegment
    }

    private fun querySize(uri: Uri): Long {
        context.contentResolver.query(uri, arrayOf(OpenableColumns.SIZE), null, null, null)
            ?.use { c ->
                if (c.moveToFirst()) {
                    val idx = c.getColumnIndex(OpenableColumns.SIZE)
                    if (idx >= 0) return c.getLong(idx)
                }
            }
        return 0L
    }

    companion object {
        /**
         * Best-effort conversion of SAF external-storage document URIs into a POSIX
         * path readable by ARMSX2 when the file lives under primary shared storage.
         */
        fun resolveReadablePath(uriString: String): String {
            val uri = Uri.parse(uriString)
            if (uri.scheme == "file") return uri.path ?: uriString
            if (uri.authority == "com.android.externalstorage.documents") {
                val docId = runCatching { android.provider.DocumentsContract.getDocumentId(uri) }.getOrNull()
                if (docId != null && docId.startsWith("primary:")) {
                    val rel = docId.removePrefix("primary:")
                    return "/storage/emulated/0/$rel"
                }
            }
            return uriString
        }
    }
}

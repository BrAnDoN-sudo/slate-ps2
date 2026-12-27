package com.slateps2.app.data

import android.content.Context
import com.slateps2.app.model.Ds2ControlPlacement
import com.slateps2.app.model.Ds2LayoutProfile
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

class LayoutStore(context: Context) {
    private val layoutsDir = File(context.filesDir, "layouts").apply { mkdirs() }

    fun listProfileNames(): List<String> {
        val saved = layoutsDir.listFiles { f -> f.isFile && f.extension == "json" }
            ?.map { it.nameWithoutExtension }
            ?.sorted()
            ?: emptyList()
        return (listOf("Default", "Action", "JRPG") + saved).distinct()
    }

    fun loadProfile(name: String): Ds2LayoutProfile {
        val file = profileFile(name)
        if (!file.exists()) return presetForName(name)
        return runCatching { decodeJson(file.readText()) }.getOrElse { presetForName(name) }
    }

    fun saveProfile(profile: Ds2LayoutProfile) {
        profileFile(profile.name).writeText(encodeJson(profile))
    }

    private fun profileFile(name: String): File {
        val safe = name.replace(Regex("[^A-Za-z0-9._-]"), "_")
        return File(layoutsDir, "$safe.json")
    }

    companion object {
        fun presetForName(name: String): Ds2LayoutProfile = when (name) {
            "JRPG" -> Ds2LayoutProfile(
                name = "JRPG",
                controls = Ds2LayoutProfile.defaultControls().map {
                    when (it.id) {
                        "right_stick", "l2", "r2", "l3", "r3" -> it.copy(visible = false)
                        else -> it.copy(opacity = 0.58f)
                    }
                }
            )
            "Action" -> Ds2LayoutProfile(
                name = "Action",
                controls = Ds2LayoutProfile.defaultControls().map {
                    when (it.id) {
                        "l3", "r3" -> it.copy(visible = true, opacity = 0.55f)
                        else -> it.copy(opacity = 0.72f, scale = 1.05f)
                    }
                }
            )
            else -> Ds2LayoutProfile(name = name)
        }

        fun encodeJson(profile: Ds2LayoutProfile): String {
            val root = JSONObject().apply {
                put("name", profile.name)
                put("snap_to_grid", profile.snapToGrid)
                put("stick_deadzone", profile.stickDeadzone.toDouble())
                put("stick_sensitivity", profile.stickSensitivity.toDouble())
                val arr = JSONArray()
                profile.controls.forEach { c ->
                    arr.put(
                        JSONObject().apply {
                            put("id", c.id)
                            put("x", c.x.toDouble())
                            put("y", c.y.toDouble())
                            put("scale", c.scale.toDouble())
                            put("opacity", c.opacity.toDouble())
                            put("visible", c.visible)
                        }
                    )
                }
                put("controls", arr)
            }
            return root.toString(2)
        }

        fun decodeJson(raw: String): Ds2LayoutProfile {
            val obj = JSONObject(raw)
            val arr = obj.optJSONArray("controls")
            val controls = if (arr != null && arr.length() > 0) {
                List(arr.length()) { idx ->
                    val c = arr.getJSONObject(idx)
                    Ds2ControlPlacement(
                        id = c.getString("id"),
                        x = c.optDouble("x", 0.5).toFloat().coerceIn(0.02f, 0.98f),
                        y = c.optDouble("y", 0.5).toFloat().coerceIn(0.02f, 0.98f),
                        scale = c.optDouble("scale", 1.0).toFloat().coerceIn(0.5f, 2.0f),
                        opacity = c.optDouble("opacity", 0.65).toFloat().coerceIn(0.1f, 1.0f),
                        visible = c.optBoolean("visible", true)
                    )
                }
            } else {
                Ds2LayoutProfile.defaultControls()
            }
            return Ds2LayoutProfile(
                name = obj.optString("name", "Default"),
                snapToGrid = obj.optBoolean("snap_to_grid", false),
                stickDeadzone = obj.optDouble("stick_deadzone", 0.12).toFloat().coerceIn(0f, 0.45f),
                stickSensitivity = obj.optDouble("stick_sensitivity", 1.0).toFloat().coerceIn(0.25f, 2.5f),
                controls = controls
            )
        }
    }
}

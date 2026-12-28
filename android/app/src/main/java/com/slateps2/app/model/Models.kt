package com.slateps2.app.model

enum class BiosStatus { VALID, WARNING, INVALID, MISSING }

data class BiosInfo(
    val status: BiosStatus = BiosStatus.MISSING,
    val fileName: String = "",
    val sizeBytes: Long = 0L,
    val sha256: String = "",
    val region: String = "UNKNOWN",
    val version: String = "",
    val buildDate: String = "",
    val message: String = "No PS2 BIOS imported yet."
)

data class RomItem(
    val id: String,
    val title: String,
    val fileName: String,
    val uriString: String,
    val extension: String,
    val sizeBytes: Long,
    val serial: String = "",
    val coreOverride: String? = null
)

data class CoreModuleInfo(
    val id: String,
    val displayName: String,
    val targetArch: String,
    val license: String,
    val installed: Boolean,
    val statusNote: String
)

data class DriverPackInfo(
    val id: String,
    val name: String,
    val targetGpu: String,
    val filePath: String? = null,
    val active: Boolean = false
)

enum class RendererMode(val label: String) {
    VULKAN("Vulkan"),
    GLES("OpenGL ES"),
    SOFTWARE("Software")
}

data class AppSettings(
    val preferredCoreId: String = "armsx2",
    val renderer: RendererMode = RendererMode.VULKAN,
    val resolutionScale: Float = 1.0f,
    val vsyncEnabled: Boolean = true,
    val frameLimitEnabled: Boolean = true,
    val widescreenPatch: Boolean = false,
    val showFpsCounter: Boolean = true,
    val showTouchControls: Boolean = true,
    val autoHideTouchControls: Boolean = true,
    val hapticsEnabled: Boolean = true,
    val activeDriverName: String = "System Vulkan",
    val activeLayoutProfile: String = "Default"
)

data class Ds2ControlPlacement(
    val id: String,
    val x: Float,
    val y: Float,
    val scale: Float = 1.0f,
    val opacity: Float = 0.65f,
    val visible: Boolean = true
)

data class Ds2LayoutProfile(
    val name: String = "Default",
    val snapToGrid: Boolean = false,
    val stickDeadzone: Float = 0.12f,
    val stickSensitivity: Float = 1.0f,
    val controls: List<Ds2ControlPlacement> = defaultControls()
) {
    companion object {
        fun defaultControls(): List<Ds2ControlPlacement> = listOf(
            Ds2ControlPlacement("dpad", 0.13f, 0.56f, 1.0f, 0.66f, true),
            Ds2ControlPlacement("left_stick", 0.23f, 0.80f, 1.0f, 0.62f, true),
            Ds2ControlPlacement("face", 0.87f, 0.56f, 1.0f, 0.66f, true),
            Ds2ControlPlacement("right_stick", 0.77f, 0.80f, 1.0f, 0.60f, true),
            Ds2ControlPlacement("l1", 0.11f, 0.27f, 1.0f, 0.62f, true),
            Ds2ControlPlacement("l2", 0.11f, 0.14f, 1.0f, 0.62f, true),
            Ds2ControlPlacement("r1", 0.89f, 0.27f, 1.0f, 0.62f, true),
            Ds2ControlPlacement("r2", 0.89f, 0.14f, 1.0f, 0.62f, true),
            Ds2ControlPlacement("l3", 0.34f, 0.86f, 0.85f, 0.52f, false),
            Ds2ControlPlacement("r3", 0.66f, 0.86f, 0.85f, 0.52f, false),
            Ds2ControlPlacement("select", 0.43f, 0.89f, 0.90f, 0.60f, true),
            Ds2ControlPlacement("start", 0.57f, 0.89f, 0.90f, 0.60f, true)
        )
    }
}

object Ds2ButtonMask {
    const val SELECT = 1 shl 0
    const val L3 = 1 shl 1
    const val R3 = 1 shl 2
    const val START = 1 shl 3
    const val UP = 1 shl 4
    const val RIGHT = 1 shl 5
    const val DOWN = 1 shl 6
    const val LEFT = 1 shl 7
    const val L2 = 1 shl 8
    const val R2 = 1 shl 9
    const val L1 = 1 shl 10
    const val R1 = 1 shl 11
    const val TRIANGLE = 1 shl 12
    const val CIRCLE = 1 shl 13
    const val CROSS = 1 shl 14
    const val SQUARE = 1 shl 15
}

data class Ds2InputState(
    val buttons: Int = 0,
    val leftX: Float = 0f,
    val leftY: Float = 0f,
    val rightX: Float = 0f,
    val rightY: Float = 0f
)

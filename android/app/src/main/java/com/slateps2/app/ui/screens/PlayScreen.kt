package com.slateps2.app.ui.screens

import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Tune
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import com.slateps2.app.core.CoreBridge
import com.slateps2.app.model.AppSettings
import com.slateps2.app.model.Ds2InputState
import com.slateps2.app.model.Ds2LayoutProfile
import com.slateps2.app.model.RomItem
import com.slateps2.app.ui.controls.DualShockOverlay
import com.slateps2.app.ui.theme.SlateAccent
import com.slateps2.app.ui.theme.SlateBg
import com.slateps2.app.ui.theme.SlateBorder
import com.slateps2.app.ui.theme.SlateMuted
import com.slateps2.app.ui.theme.SlateOk
import com.slateps2.app.ui.theme.SlateSurface
import com.slateps2.app.ui.theme.SlateText
import kotlinx.coroutines.delay
import java.io.File

@Composable
fun PlayScreen(
    rom: RomItem,
    settings: AppSettings,
    layout: Ds2LayoutProfile,
    coreBridge: CoreBridge,
    physicalGamepadDetected: Boolean,
    onInputChange: (Ds2InputState) -> Unit,
    onLayoutChange: (Ds2LayoutProfile) -> Unit,
    onExit: () -> Unit
) {
    val context = LocalContext.current
    var menuOpen by remember { mutableStateOf(false) }
    var editMode by remember { mutableStateOf(false) }
    var lastInput by remember { mutableStateOf(Ds2InputState()) }
    var paused by remember { mutableStateOf(false) }
    var telemetryText by remember { mutableStateOf("Initializing core…") }
    var nativeReady by remember { mutableStateOf(false) }

    val showTouchOverlay = editMode || !(settings.autoHideTouchControls && physicalGamepadDetected)

    // Boot modular core via JNI dlopen (`libcore_stub.so` by default; `libcore_armsx2.so` when imported)
    DisposableEffect(rom.id) {
        val nativeLibDir = context.applicationInfo.nativeLibraryDir
        val importedLibretro = File(context.filesDir, "cores/armsx2_libretro.so")
        val loaded = if (coreBridge.isUsingNativeBridge()) {
            val useArmsx2 = importedLibretro.exists()
            val adapterPath = if (useArmsx2) "$nativeLibDir/libcore_armsx2.so" else "$nativeLibDir/libcore_stub.so"
            val ok = coreBridge.loadCore(
                adapterSoPath = adapterPath,
                libretroSoPath = if (useArmsx2) importedLibretro.absolutePath else null,
                displayName = if (useArmsx2) "ARMSX2 (libretro)" else "Slate Diagnostic Core"
            )
            if (ok) {
                val biosDir = File(context.filesDir, "system/pcsx2/bios").apply { mkdirs() }.absolutePath
                val mcDir = File(context.filesDir, "memcards").apply { mkdirs() }.absolutePath
                val ssDir = File(context.filesDir, "savestates").apply { mkdirs() }.absolutePath
                val cacheDir = context.cacheDir.absolutePath
                coreBridge.initAndLoadGame(
                    biosDir = biosDir,
                    memcardDir = mcDir,
                    savestateDir = ssDir,
                    cacheDir = cacheDir,
                    driverPath = if (settings.activeDriverName == "System Vulkan") "" else settings.activeDriverName,
                    scale = settings.resolutionScale,
                    romPath = rom.uriString
                ) == 0
            } else {
                false
            }
        } else {
            false
        }
        nativeReady = loaded
        telemetryText = if (loaded) "Native bridge active" else "UI preview (no native core loaded)"
        onDispose {
            coreBridge.close()
        }
    }

    LaunchedEffect(nativeReady, paused) {
        if (!nativeReady) return@LaunchedEffect
        while (true) {
            if (!paused) {
                coreBridge.stepFrame()
            }
            val parts = coreBridge.getTelemetry().split("|")
            if (parts.size >= 4) {
                telemetryText = "frames=${parts[2]} · driver=${parts[3]}"
            }
            delay(16L)
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(SlateBg)
    ) {
        // Real SurfaceView backing ANativeWindow handoff into ps2core_api::set_surface
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { ctx ->
                SurfaceView(ctx).apply {
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(holder: SurfaceHolder) {
                            coreBridge.setSurface(holder.surface, width, height)
                        }

                        override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                            coreBridge.setSurface(holder.surface, width, height)
                        }

                        override fun surfaceDestroyed(holder: SurfaceHolder) {
                            coreBridge.setSurface(null, 0, 0)
                        }
                    })
                }
            }
        )

        // Centered diagnostic overlay (transparent behind live SurfaceView once ARMSX2 renders frames)
        Box(
            modifier = Modifier.fillMaxSize(),
            contentAlignment = Alignment.Center
        ) {
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                verticalArrangement = Arrangement.spacedBy(8.dp),
                modifier = Modifier
                    .clip(RoundedCornerShape(16.dp))
                    .background(SlateSurface.copy(alpha = 0.78f))
                    .border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
                    .padding(horizontal = 24.dp, vertical = 18.dp)
            ) {
                Text(rom.title, color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
                Text(
                    "${coreBridge.activeCoreName} · ${settings.renderer.label}",
                    color = if (nativeReady) SlateOk else SlateMuted,
                    fontSize = 12.sp
                )
                Text(
                    telemetryText,
                    color = SlateMuted,
                    fontSize = 11.sp,
                    fontFamily = FontFamily.Monospace
                )
                Text(
                    "DS2 mask=0x${lastInput.buttons.toString(16).uppercase().padStart(4, '0')}  " +
                        "L(${String.format("%.2f", lastInput.leftX)}, ${String.format("%.2f", lastInput.leftY)})  " +
                        "R(${String.format("%.2f", lastInput.rightX)}, ${String.format("%.2f", lastInput.rightY)})",
                    color = SlateAccent,
                    fontSize = 11.sp,
                    fontFamily = FontFamily.Monospace
                )
                if (physicalGamepadDetected) {
                    Text("Physical gamepad detected", color = SlateMuted, fontSize = 11.sp)
                }
            }
        }

        if (showTouchOverlay) {
            DualShockOverlay(
                layout = layout,
                editMode = editMode,
                hapticsEnabled = settings.hapticsEnabled,
                onInputChange = {
                    lastInput = it
                    onInputChange(it)
                },
                onLayoutChange = onLayoutChange,
                onExitEditMode = { editMode = false }
            )
        }

        if (!editMode) {
            IconButton(
                onClick = { menuOpen = !menuOpen },
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .padding(top = 10.dp)
                    .clip(RoundedCornerShape(12.dp))
                    .background(Color.Black.copy(alpha = 0.45f))
                    .border(1.dp, SlateBorder.copy(alpha = 0.7f), RoundedCornerShape(12.dp))
            ) {
                Icon(Icons.Outlined.Tune, contentDescription = "Quick Menu", tint = SlateText)
            }
        }

        if (menuOpen) {
            Box(
                modifier = Modifier
                    .fillMaxSize()
                    .background(Color.Black.copy(alpha = 0.55f)),
                contentAlignment = Alignment.Center
            ) {
                Column(
                    modifier = Modifier
                        .clip(RoundedCornerShape(18.dp))
                        .background(SlateSurface)
                        .border(1.dp, SlateBorder, RoundedCornerShape(18.dp))
                        .padding(22.dp),
                    verticalArrangement = Arrangement.spacedBy(10.dp),
                    horizontalAlignment = Alignment.CenterHorizontally
                ) {
                    Text(rom.title, color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
                    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        Button(
                            onClick = {
                                paused = !paused
                                menuOpen = false
                            },
                            colors = ButtonDefaults.buttonColors(containerColor = SlateAccent)
                        ) {
                            Text(if (paused) "Resume" else "Pause")
                        }
                        OutlinedButton(onClick = {
                            menuOpen = false
                            editMode = true
                        }) {
                            Text("Edit Controls")
                        }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        OutlinedButton(onClick = { menuOpen = false }) { Text("Close Menu") }
                        OutlinedButton(onClick = onExit) { Text("Exit Game") }
                    }
                }
            }
        }
    }
}

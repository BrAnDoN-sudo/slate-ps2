package com.slateps2.app.ui.screens

import androidx.activity.compose.BackHandler
import android.app.Activity
import android.content.pm.ActivityInfo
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
import androidx.compose.runtime.mutableIntStateOf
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
import com.slateps2.app.core.CoreManager
import com.slateps2.app.data.RomLibrary
import com.slateps2.app.model.AppSettings
import com.slateps2.app.model.Ds2InputState
import com.slateps2.app.model.Ds2LayoutProfile
import com.slateps2.app.model.RomItem
import com.slateps2.app.ui.controls.DualShockOverlay
import com.slateps2.app.ui.theme.SlateAccent
import com.slateps2.app.ui.theme.SlateBg
import com.slateps2.app.ui.theme.SlateBorder
import com.slateps2.app.ui.theme.SlateErr
import com.slateps2.app.ui.theme.SlateMuted
import com.slateps2.app.ui.theme.SlateOk
import com.slateps2.app.ui.theme.SlateSurface
import com.slateps2.app.ui.theme.SlateText
import kotlinx.coroutines.delay
import java.io.File
import java.util.concurrent.atomic.AtomicBoolean

@Composable
fun PlayScreen(
    rom: RomItem,
    settings: AppSettings,
    layout: Ds2LayoutProfile,
    coreBridge: CoreBridge,
    coreManager: CoreManager,
    physicalGamepadDetected: Boolean,
    onInputChange: (Ds2InputState) -> Unit,
    onLayoutChange: (Ds2LayoutProfile) -> Unit,
    onToggleTouchControls: () -> Unit,
    onToggleFpsCounter: () -> Unit,
    onExit: () -> Unit
) {
    val context = LocalContext.current
    var menuOpen by remember { mutableStateOf(false) }
    var editMode by remember { mutableStateOf(false) }
    var lastInput by remember { mutableStateOf(Ds2InputState()) }
    var paused by remember { mutableStateOf(false) }
    var telemetryText by remember { mutableStateOf("Waiting for display surface…") }
    var nativeReady by remember { mutableStateOf(false) }
    var surfaceReady by remember { mutableStateOf(false) }
    var surfaceWidth by remember { mutableIntStateOf(0) }
    var surfaceHeight by remember { mutableIntStateOf(0) }
    var pendingSurface by remember { mutableStateOf<android.view.Surface?>(null) }
    val exiting = remember { AtomicBoolean(false) }

    val exitGame = {
        if (exiting.compareAndSet(false, true)) {
            menuOpen = false
            editMode = false
            onExit()
        }
    }

    BackHandler {
        when {
            menuOpen -> menuOpen = false
            editMode -> editMode = false
            else -> exitGame()
        }
    }

    val resolvedCore = remember(rom.id, settings.preferredCoreId) {
        coreManager.resolveCoreSelection(settings.preferredCoreId, rom.coreOverride)
    }
    val showTouchOverlay =
        editMode || (settings.showTouchControls && !(settings.autoHideTouchControls && physicalGamepadDetected))

    // Enter sensor-landscape during gameplay so DS2 controls sit on the edges, and restore on exit.
    DisposableEffect(Unit) {
        val activity = context as? Activity
        val prevOrientation = activity?.requestedOrientation ?: ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED
        activity?.requestedOrientation = ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE
        onDispose {
            activity?.requestedOrientation = prevOrientation
        }
    }

    // Boot core only after ANativeWindow surface exists so ARMSX2 creates its Vulkan swapchain cleanly.
    DisposableEffect(rom.id, settings.preferredCoreId, surfaceReady) {
        if (!surfaceReady) {
            onDispose {}
        } else {
            var errorDetail = ""
            val loaded = if (coreBridge.isUsingNativeBridge()) {
                coreBridge.setAppContext(context)
                val ok = coreBridge.loadCore(
                    adapterSoPath = resolvedCore.adapterSoPath,
                    libretroSoPath = resolvedCore.engineSoPath,
                    displayName = resolvedCore.displayName
                )
                if (ok) {
                    coreBridge.setSurface(pendingSurface, surfaceWidth, surfaceHeight)
                    val biosDir = File(context.filesDir, "system/pcsx2/bios").apply { mkdirs() }.absolutePath
                    val mcDir = File(context.filesDir, "memcards").apply { mkdirs() }.absolutePath
                    val ssDir = File(context.filesDir, "savestates").apply { mkdirs() }.absolutePath
                    val cacheDir = context.cacheDir.absolutePath
                    val romPath = if (rom.uriString.startsWith("content://")) {
                        coreBridge.registerSafRom(context, rom.id, rom.fileName, rom.uriString)
                    } else {
                        RomLibrary.resolveReadablePath(rom.uriString)
                    }
                    val rc = coreBridge.initAndLoadGame(
                        biosDir = biosDir,
                        memcardDir = mcDir,
                        savestateDir = ssDir,
                        cacheDir = cacheDir,
                        driverPath = if (settings.activeDriverName == "System Vulkan") "" else settings.activeDriverName,
                        scale = settings.resolutionScale,
                        romPath = romPath
                    )
                    if (rc != 0) {
                        val nativeErr = coreBridge.getLastError()
                        errorDetail = if (nativeErr.isNotBlank()) "($rc) $nativeErr" else "init/load returned $rc for $romPath"
                        false
                    } else {
                        true
                    }
                } else {
                    errorDetail = coreBridge.getLastError().ifBlank { "loadCore returned false for ${resolvedCore.adapterSoPath}" }
                    false
                }
            } else {
                errorDetail = "libslate_jni.so failed to load"
                false
            }
            nativeReady = loaded
            telemetryText = if (loaded) {
                "${resolvedCore.displayName} active"
            } else {
                errorDetail
            }
            onDispose {
                exiting.set(true)
                nativeReady = false
                runCatching { coreBridge.close() }
            }
        }
    }

    DisposableEffect(nativeReady, paused) {
        if (!nativeReady) {
            onDispose {}
        } else {
            val running = AtomicBoolean(true)
            val emuThread = Thread({
                runCatching { android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_DISPLAY) }
                while (running.get() && !exiting.get()) {
                    if (!paused) {
                        coreBridge.stepFrame()
                    } else {
                        try {
                            Thread.sleep(16L)
                        } catch (_: InterruptedException) {
                            break
                        }
                    }
                }
            }, "SlateEmu").apply {
                isDaemon = true
                start()
            }
            onDispose {
                running.set(false)
                emuThread.interrupt()
                runCatching { emuThread.join(3000L) }
            }
        }
    }

    LaunchedEffect(nativeReady, paused, settings.showFpsCounter) {
        if (!nativeReady || !settings.showFpsCounter) return@LaunchedEffect
        while (!exiting.get()) {
            val parts = coreBridge.getTelemetry().split("|")
            val nativeErr = coreBridge.getLastError()
            if (parts.size >= 4) {
                val fps = parts[0].toFloatOrNull() ?: 0f
                val frames = parts[2]
                telemetryText = when {
                    paused -> "PAUSED · f=$frames"
                    nativeErr.isNotBlank() && fps <= 0.1f -> "f=$frames · ERR: $nativeErr"
                    fps > 0.1f -> String.format("%.1f FPS · f=%s", fps, frames)
                    else -> "f=$frames · ${parts[3]}"
                }
            }
            delay(400L)
        }
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .background(if (nativeReady) Color.Transparent else SlateBg)
    ) {
        AndroidView(
            modifier = Modifier.fillMaxSize(),
            factory = { ctx ->
                SurfaceView(ctx).apply {
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(holder: SurfaceHolder) {
                            pendingSurface = holder.surface
                            if (width > 0 && height > 0) {
                                surfaceWidth = width
                                surfaceHeight = height
                                surfaceReady = true
                                if (nativeReady) {
                                    coreBridge.setSurface(holder.surface, width, height)
                                }
                            }
                        }

                        override fun surfaceChanged(holder: SurfaceHolder, format: Int, width: Int, height: Int) {
                            pendingSurface = holder.surface
                            surfaceWidth = width
                            surfaceHeight = height
                            if (width > 0 && height > 0) {
                                if (!surfaceReady) {
                                    surfaceReady = true
                                } else if (nativeReady) {
                                    coreBridge.setSurface(holder.surface, width, height)
                                }
                            }
                        }

                        override fun surfaceDestroyed(holder: SurfaceHolder) {
                            pendingSurface = null
                            if (!exiting.get()) {
                                coreBridge.setSurface(null, 0, 0)
                            }
                        }
                    })
                }
            }
        )

        // Show full center diagnostic card only for Stub / failed boot; keep screen unobstructed for ARMSX2.
        if (resolvedCore.id == "stub" || !nativeReady) {
            Box(
                modifier = Modifier.fillMaxSize(),
                contentAlignment = Alignment.Center
            ) {
                Column(
                    horizontalAlignment = Alignment.CenterHorizontally,
                    verticalArrangement = Arrangement.spacedBy(8.dp),
                    modifier = Modifier
                        .clip(RoundedCornerShape(16.dp))
                        .background(SlateSurface.copy(alpha = 0.84f))
                        .border(1.dp, if (nativeReady) SlateBorder else SlateErr.copy(alpha = 0.55f), RoundedCornerShape(16.dp))
                        .padding(horizontal = 24.dp, vertical = 18.dp)
                ) {
                    Text(rom.title, color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
                    Text(
                        "${resolvedCore.displayName} · ${settings.renderer.label}",
                        color = if (nativeReady) SlateOk else SlateErr,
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
                }
            }
        } else if (settings.showFpsCounter) {
            Text(
                telemetryText,
                color = SlateText.copy(alpha = 0.85f),
                fontSize = 10.sp,
                maxLines = 2,
                fontFamily = FontFamily.Monospace,
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .padding(start = 112.dp, top = 60.dp, end = 112.dp)
                    .clip(RoundedCornerShape(8.dp))
                    .background(Color.Black.copy(alpha = 0.56f))
                    .padding(horizontal = 8.dp, vertical = 4.dp)
            )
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
                        OutlinedButton(onClick = {
                            onToggleTouchControls()
                            menuOpen = false
                        }) {
                            Text(if (settings.showTouchControls) "Hide Controls" else "Show Controls")
                        }
                        OutlinedButton(onClick = {
                            onToggleFpsCounter()
                            menuOpen = false
                        }) {
                            Text(if (settings.showFpsCounter) "Hide FPS" else "Show FPS")
                        }
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                        OutlinedButton(onClick = { menuOpen = false }) { Text("Close") }
                        OutlinedButton(onClick = exitGame) { Text("Exit") }
                    }
                }
            }
        }
    }
}

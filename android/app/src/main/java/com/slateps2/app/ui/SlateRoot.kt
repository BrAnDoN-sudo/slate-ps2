package com.slateps2.app.ui

import android.net.Uri
import android.widget.Toast
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.padding
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Settings
import androidx.compose.material.icons.outlined.SportsEsports
import androidx.compose.material.icons.outlined.Tune
import androidx.compose.material3.Icon
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import kotlinx.coroutines.launch
import com.slateps2.app.core.CoreBridge
import com.slateps2.app.core.CoreManager
import com.slateps2.app.data.BiosManager
import com.slateps2.app.data.LayoutStore
import com.slateps2.app.data.RomLibrary
import com.slateps2.app.model.AppSettings
import com.slateps2.app.model.RomItem
import com.slateps2.app.ui.screens.BiosSetupScreen
import com.slateps2.app.ui.screens.LibraryScreen
import com.slateps2.app.ui.screens.PlayScreen
import com.slateps2.app.ui.screens.SettingsScreen
import com.slateps2.app.ui.theme.SlateBg
import com.slateps2.app.ui.theme.SlateSurface

private enum class Tab { LIBRARY, SETUP, SETTINGS }

@Composable
fun SlateRoot(
    biosManager: BiosManager,
    romLibrary: RomLibrary,
    layoutStore: LayoutStore,
    coreManager: CoreManager,
    coreBridge: CoreBridge,
    physicalGamepadDetected: Boolean,
    onGameActiveChange: (Boolean) -> Unit = {},
    onDeadzoneChange: (Float) -> Unit = {},
    onTouchInput: (com.slateps2.app.model.Ds2InputState) -> Unit = { state ->
        coreBridge.pushInput(state.buttons, state.leftX, state.leftY, state.rightX, state.rightY)
    }
) {
    val context = LocalContext.current
    val prefs = remember { context.getSharedPreferences("slate_settings", android.content.Context.MODE_PRIVATE) }
    var tab by remember { mutableStateOf(Tab.LIBRARY) }
    var roms by remember { mutableStateOf(romLibrary.loadRoms()) }
    var biosInfo by remember { mutableStateOf(biosManager.getInstalledBios()) }
    var settings by remember {
        mutableStateOf(
            AppSettings(
                preferredCoreId = prefs.getString("preferred_core", "armsx2") ?: "armsx2",
                showFpsCounter = prefs.getBoolean("show_fps_counter", true),
                showTouchControls = prefs.getBoolean("show_touch_controls", true),
                activeDriverName = prefs.getString("active_driver", "System Vulkan") ?: "System Vulkan",
                activeLayoutProfile = prefs.getString("active_layout", "Default") ?: "Default"
            )
        )
    }
    var layout by remember { mutableStateOf(layoutStore.loadProfile(settings.activeLayoutProfile)) }
    var activeRom by remember { mutableStateOf<RomItem?>(null) }
    var drivers by remember { mutableStateOf(coreManager.listDriverPacks(settings.activeDriverName)) }
    var cores by remember { mutableStateOf(coreManager.listCoreModules()) }
    var isDownloadingDriver by remember { mutableStateOf(false) }
    val scope = androidx.compose.runtime.rememberCoroutineScope()

    androidx.compose.runtime.LaunchedEffect(Unit) {
        coreManager.ensureBundledResources()
        cores = coreManager.listCoreModules()
    }

    androidx.compose.runtime.LaunchedEffect(activeRom) {
        onGameActiveChange(activeRom != null)
    }

    androidx.compose.runtime.LaunchedEffect(layout.stickDeadzone) {
        onDeadzoneChange(layout.stickDeadzone)
    }

    fun updateSettings(next: AppSettings) {
        settings = next
        prefs.edit()
            .putString("preferred_core", next.preferredCoreId)
            .putBoolean("show_fps_counter", next.showFpsCounter)
            .putBoolean("show_touch_controls", next.showTouchControls)
            .putString("active_driver", next.activeDriverName)
            .putString("active_layout", next.activeLayoutProfile)
            .apply()
    }

    val pickRomLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri != null) {
            roms = romLibrary.addSingleRom(uri)
        }
    }
    val pickFolderLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocumentTree()) { uri: Uri? ->
        if (uri != null) {
            roms = romLibrary.scanFolder(uri)
        }
    }
    val pickBiosLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri != null) {
            val result = biosManager.importBiosFromUri(uri)
            biosInfo = result
            Toast.makeText(context, result.message, Toast.LENGTH_LONG).show()
        }
    }
    val pickCoreLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri != null) {
            coreManager.importCoreModule(uri)
                .onSuccess { msg ->
                    cores = coreManager.listCoreModules()
                    Toast.makeText(context, msg, Toast.LENGTH_LONG).show()
                }
                .onFailure { err ->
                    Toast.makeText(context, err.message ?: "Core import failed", Toast.LENGTH_LONG).show()
                }
        }
    }
    val pickDriverLauncher = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri != null) {
            coreManager.importDriverPack(uri)
                .onSuccess { pack ->
                    updateSettings(settings.copy(activeDriverName = pack.name))
                    drivers = coreManager.listDriverPacks(pack.name)
                    Toast.makeText(context, "Imported ${pack.name}", Toast.LENGTH_SHORT).show()
                }
                .onFailure { err ->
                    Toast.makeText(context, err.message ?: "Driver import failed", Toast.LENGTH_LONG).show()
                }
        }
    }

    val currentGame = activeRom
    if (currentGame != null) {
        PlayScreen(
            rom = currentGame,
            settings = settings,
            layout = layout,
            coreBridge = coreBridge,
            coreManager = coreManager,
            physicalGamepadDetected = physicalGamepadDetected,
            onInputChange = onTouchInput,
            onLayoutChange = { next ->
                layout = next
                layoutStore.saveProfile(next)
            },
            onToggleTouchControls = {
                updateSettings(settings.copy(showTouchControls = !settings.showTouchControls))
            },
            onToggleFpsCounter = {
                updateSettings(settings.copy(showFpsCounter = !settings.showFpsCounter))
            },
            onExit = {
                // PlayScreen's DisposableEffects stop SlateEmu first, then close the core cleanly.
                activeRom = null
                biosInfo = biosManager.getInstalledBios()
            }
        )
        return
    }

    Scaffold(
        containerColor = SlateBg,
        bottomBar = {
            NavigationBar(containerColor = SlateSurface) {
                NavigationBarItem(
                    selected = tab == Tab.LIBRARY,
                    onClick = { tab = Tab.LIBRARY },
                    icon = { Icon(Icons.Outlined.SportsEsports, contentDescription = "Library") },
                    label = { Text("Library") }
                )
                NavigationBarItem(
                    selected = tab == Tab.SETUP,
                    onClick = { tab = Tab.SETUP },
                    icon = { Icon(Icons.Outlined.Tune, contentDescription = "Setup") },
                    label = { Text("Setup") }
                )
                NavigationBarItem(
                    selected = tab == Tab.SETTINGS,
                    onClick = { tab = Tab.SETTINGS },
                    icon = { Icon(Icons.Outlined.Settings, contentDescription = "Settings") },
                    label = { Text("Settings") }
                )
            }
        }
    ) { padding ->
        Box(modifier = Modifier.padding(padding)) {
            when (tab) {
                Tab.LIBRARY -> LibraryScreen(
                    roms = roms,
                    biosInfo = biosInfo,
                    preferredCoreId = settings.preferredCoreId,
                    onAddRom = { pickRomLauncher.launch(arrayOf("*/*")) },
                    onAddFolder = { pickFolderLauncher.launch(null) },
                    onLaunchRom = { rom -> activeRom = rom },
                    onRemoveRom = { id -> roms = romLibrary.removeRom(id) },
                    onOpenBiosSetup = { tab = Tab.SETUP }
                )
                Tab.SETUP -> BiosSetupScreen(
                    biosInfo = biosInfo,
                    cores = cores,
                    drivers = drivers,
                    onPickBios = { pickBiosLauncher.launch(arrayOf("*/*")) },
                    onRemoveBios = {
                        biosManager.removeInstalledBios()
                        biosInfo = biosManager.getInstalledBios()
                    },
                    onImportCoreSo = { pickCoreLauncher.launch(arrayOf("*/*")) },
                    isDownloadingDriver = isDownloadingDriver,
                    onFetchMaliSx2 = {
                        isDownloadingDriver = true
                        scope.launch {
                            val res = kotlinx.coroutines.withContext(kotlinx.coroutines.Dispatchers.IO) {
                                coreManager.fetchMaliSx2Driver()
                            }
                            isDownloadingDriver = false
                            res.onSuccess { pack ->
                                updateSettings(settings.copy(activeDriverName = pack.name))
                                drivers = coreManager.listDriverPacks(pack.name)
                                Toast.makeText(context, "Verified & installed ${pack.name}", Toast.LENGTH_LONG).show()
                            }.onFailure { err ->
                                Toast.makeText(context, err.message ?: "MaliSX2 download failed", Toast.LENGTH_LONG).show()
                            }
                        }
                    },
                    onImportDriverZip = { pickDriverLauncher.launch(arrayOf("application/zip", "*/*")) },
                    onSelectDriver = { drv ->
                        updateSettings(settings.copy(activeDriverName = drv.name))
                        drivers = coreManager.listDriverPacks(drv.name)
                    }
                )
                Tab.SETTINGS -> SettingsScreen(
                    settings = settings,
                    cores = cores,
                    layoutProfiles = layoutStore.listProfileNames(),
                    currentLayout = layout,
                    onSettingsChange = { updateSettings(it) },
                    onSelectLayoutProfile = { name ->
                        updateSettings(settings.copy(activeLayoutProfile = name))
                        layout = layoutStore.loadProfile(name)
                    },
                    onDeadzoneChange = { dz ->
                        val next = layout.copy(stickDeadzone = dz)
                        layout = next
                        layoutStore.saveProfile(next)
                    },
                    onResetLayout = {
                        val reset = LayoutStore.presetForName(settings.activeLayoutProfile)
                        layout = reset
                        layoutStore.saveProfile(reset)
                    }
                )
            }
        }
    }
}

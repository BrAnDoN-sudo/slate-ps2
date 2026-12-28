package com.slateps2.app.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.slateps2.app.model.AppSettings
import com.slateps2.app.model.CoreModuleInfo
import com.slateps2.app.model.Ds2LayoutProfile
import com.slateps2.app.model.RendererMode
import com.slateps2.app.ui.theme.SlateAccent
import com.slateps2.app.ui.theme.SlateBorder
import com.slateps2.app.ui.theme.SlateMuted
import com.slateps2.app.ui.theme.SlateOk
import com.slateps2.app.ui.theme.SlateSurface
import com.slateps2.app.ui.theme.SlateText

@Composable
fun SettingsScreen(
    settings: AppSettings,
    cores: List<CoreModuleInfo>,
    layoutProfiles: List<String>,
    currentLayout: Ds2LayoutProfile,
    onSettingsChange: (AppSettings) -> Unit,
    onSelectLayoutProfile: (String) -> Unit,
    onDeadzoneChange: (Float) -> Unit,
    onResetLayout: () -> Unit
) {
    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp, vertical = 16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        Column {
            Text("Settings", color = SlateText, fontSize = 24.sp, fontWeight = FontWeight.SemiBold)
            Text("Minimal defaults tuned for lighter ARM64 hardware", color = SlateMuted, fontSize = 12.sp)
        }

        SectionCard("Emulation Core") {
            Text(
                if (com.slateps2.app.BuildConfig.INCLUDE_STUB_CORE) {
                    "ARMSX2 is selected by default. Switch here if you prefer the diagnostic core or another imported ARM64 .so module."
                } else {
                    "ARMSX2 is bundled and selected by default. Import another ARM64 .so module in Setup to switch cores."
                },
                color = SlateMuted,
                fontSize = 12.sp
            )
            cores.forEach { core ->
                val selected = settings.preferredCoreId == core.id
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(10.dp))
                        .border(1.dp, if (selected) SlateAccent else SlateBorder, RoundedCornerShape(10.dp))
                        .clickable(enabled = core.installed) {
                            onSettingsChange(settings.copy(preferredCoreId = core.id))
                        }
                        .padding(12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            core.displayName,
                            color = if (core.installed) SlateText else SlateMuted,
                            fontSize = 13.sp,
                            fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Medium
                        )
                        Text(core.statusNote, color = SlateMuted, fontSize = 11.sp)
                    }
                    Text(
                        when {
                            selected && core.installed -> "Active"
                            core.installed -> "Select"
                            else -> "Unavailable"
                        },
                        color = when {
                            selected && core.installed -> SlateAccent
                            core.installed -> SlateOk
                            else -> SlateMuted
                        },
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
            }
        }

        SectionCard("Graphics & Core") {
            Text("Renderer", color = SlateText, fontSize = 13.sp, fontWeight = FontWeight.Medium)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                RendererMode.entries.forEach { mode ->
                    val selected = settings.renderer == mode
                    Text(
                        mode.label,
                        color = if (selected) SlateAccent else SlateMuted,
                        fontSize = 12.sp,
                        fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal,
                        modifier = Modifier
                            .clip(RoundedCornerShape(10.dp))
                            .border(1.dp, if (selected) SlateAccent else SlateBorder, RoundedCornerShape(10.dp))
                            .clickable { onSettingsChange(settings.copy(renderer = mode)) }
                            .padding(horizontal = 12.dp, vertical = 8.dp)
                    )
                }
            }
            Text(
                "Resolution Scale: ${String.format("%.2fx", settings.resolutionScale)}",
                color = SlateText,
                fontSize = 13.sp
            )
            Slider(
                value = settings.resolutionScale,
                onValueChange = { onSettingsChange(settings.copy(resolutionScale = it)) },
                valueRange = 0.75f..3.0f,
                steps = 8,
                colors = SliderDefaults.colors(thumbColor = SlateAccent, activeTrackColor = SlateAccent)
            )
            ToggleRow("Frame Limiter (60 / 50 Hz)", settings.frameLimitEnabled) {
                onSettingsChange(settings.copy(frameLimitEnabled = it))
            }
            ToggleRow("VSync", settings.vsyncEnabled) {
                onSettingsChange(settings.copy(vsyncEnabled = it))
            }
            ToggleRow("Widescreen Patch (16:9)", settings.widescreenPatch) {
                onSettingsChange(settings.copy(widescreenPatch = it))
            }
            ToggleRow("Show FPS / frame counter", settings.showFpsCounter) {
                onSettingsChange(settings.copy(showFpsCounter = it))
            }
        }

        SectionCard("DualShock 2 Touch Controls") {
            Text("Layout Profile", color = SlateText, fontSize = 13.sp, fontWeight = FontWeight.Medium)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                layoutProfiles.forEach { profile ->
                    val selected = settings.activeLayoutProfile == profile
                    Text(
                        profile,
                        color = if (selected) SlateAccent else SlateMuted,
                        fontSize = 12.sp,
                        fontWeight = if (selected) FontWeight.SemiBold else FontWeight.Normal,
                        modifier = Modifier
                            .clip(RoundedCornerShape(10.dp))
                            .border(1.dp, if (selected) SlateAccent else SlateBorder, RoundedCornerShape(10.dp))
                            .clickable { onSelectLayoutProfile(profile) }
                            .padding(horizontal = 12.dp, vertical = 8.dp)
                    )
                }
            }
            Text(
                "Analog Deadzone: ${String.format("%.0f%%", currentLayout.stickDeadzone * 100f)}",
                color = SlateText,
                fontSize = 13.sp
            )
            Slider(
                value = currentLayout.stickDeadzone,
                onValueChange = onDeadzoneChange,
                valueRange = 0.02f..0.35f,
                colors = SliderDefaults.colors(thumbColor = SlateAccent, activeTrackColor = SlateAccent)
            )
            ToggleRow("Show onscreen controls", settings.showTouchControls) {
                onSettingsChange(settings.copy(showTouchControls = it))
            }
            ToggleRow("Auto-hide when gamepad connects", settings.autoHideTouchControls) {
                onSettingsChange(settings.copy(autoHideTouchControls = it))
            }
            ToggleRow("Haptic tap feedback", settings.hapticsEnabled) {
                onSettingsChange(settings.copy(hapticsEnabled = it))
            }
            OutlinedButton(onClick = onResetLayout) {
                Text("Reset Active Layout to Default")
            }
        }
    }
}

@Composable
private fun SectionCard(title: String, content: @Composable () -> Unit) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(16.dp))
            .background(SlateSurface)
            .border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
            .padding(18.dp),
        verticalArrangement = Arrangement.spacedBy(10.dp)
    ) {
        Text(title, color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
        content()
    }
}

@Composable
private fun ToggleRow(label: String, checked: Boolean, onChange: (Boolean) -> Unit) {
    Row(
        modifier = Modifier.fillMaxWidth(),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.SpaceBetween
    ) {
        Text(label, color = SlateText, fontSize = 13.sp)
        Switch(checked = checked, onCheckedChange = onChange)
    }
}

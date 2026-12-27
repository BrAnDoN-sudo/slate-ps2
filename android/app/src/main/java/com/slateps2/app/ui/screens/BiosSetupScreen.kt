package com.slateps2.app.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.CheckCircle
import androidx.compose.material.icons.outlined.ErrorOutline
import androidx.compose.material.icons.outlined.FileOpen
import androidx.compose.material.icons.outlined.Memory
import androidx.compose.material.icons.outlined.WarningAmber
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.slateps2.app.model.BiosInfo
import com.slateps2.app.model.BiosStatus
import com.slateps2.app.model.CoreModuleInfo
import com.slateps2.app.model.DriverPackInfo
import com.slateps2.app.ui.theme.SlateAccent
import com.slateps2.app.ui.theme.SlateBorder
import com.slateps2.app.ui.theme.SlateErr
import com.slateps2.app.ui.theme.SlateMuted
import com.slateps2.app.ui.theme.SlateOk
import com.slateps2.app.ui.theme.SlateSurface
import com.slateps2.app.ui.theme.SlateText
import com.slateps2.app.ui.theme.SlateWarn

@Composable
fun BiosSetupScreen(
    biosInfo: BiosInfo,
    cores: List<CoreModuleInfo>,
    drivers: List<DriverPackInfo>,
    onPickBios: () -> Unit,
    onRemoveBios: () -> Unit,
    onImportCoreSo: () -> Unit,
    isDownloadingDriver: Boolean,
    onFetchMaliSx2: () -> Unit,
    onImportDriverZip: () -> Unit,
    onSelectDriver: (DriverPackInfo) -> Unit
) {
    val statusColor = when (biosInfo.status) {
        BiosStatus.VALID -> SlateOk
        BiosStatus.WARNING -> SlateWarn
        BiosStatus.INVALID -> SlateErr
        BiosStatus.MISSING -> SlateMuted
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .verticalScroll(rememberScrollState())
            .padding(horizontal = 20.dp, vertical = 16.dp),
        verticalArrangement = Arrangement.spacedBy(16.dp)
    ) {
        Column {
            Text("Setup", color = SlateText, fontSize = 24.sp, fontWeight = FontWeight.SemiBold)
            Text("BIOS, modular cores, and custom Vulkan drivers", color = SlateMuted, fontSize = 12.sp)
        }

        // Guided PS2 BIOS section
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(SlateSurface)
                .border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
                .padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text("PlayStation 2 BIOS", color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
            Text(
                "A PS2 BIOS is the console's own firmware. SlatePS2 cannot legally include it — you must dump one from your own PlayStation 2.\n\n" +
                    "Tap Select BIOS File below. The app automatically copies it into its private bios/ directory and verifies its ROMDIR structure, region, version, and SHA-256 checksum.",
                color = SlateMuted,
                fontSize = 13.sp,
                lineHeight = 18.sp
            )

            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(12.dp))
                    .background(statusColor.copy(alpha = 0.09f))
                    .border(1.dp, statusColor.copy(alpha = 0.4f), RoundedCornerShape(12.dp))
                    .padding(12.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                Icon(
                    imageVector = when (biosInfo.status) {
                        BiosStatus.VALID -> Icons.Outlined.CheckCircle
                        BiosStatus.WARNING -> Icons.Outlined.WarningAmber
                        else -> Icons.Outlined.ErrorOutline
                    },
                    contentDescription = null,
                    tint = statusColor
                )
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        biosInfo.fileName.ifBlank { "No BIOS installed" },
                        color = SlateText,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                    Text(biosInfo.message, color = SlateMuted, fontSize = 12.sp)
                    if (biosInfo.region != "UNKNOWN" || biosInfo.version.isNotBlank()) {
                        Text(
                            "Region: ${biosInfo.region} · Version: ${biosInfo.version.ifBlank { "?" }}" +
                                if (biosInfo.buildDate.isNotBlank()) " · ${biosInfo.buildDate}" else "",
                            color = statusColor,
                            fontSize = 11.sp
                        )
                    }
                    if (biosInfo.sha256.isNotBlank()) {
                        Text(
                            "SHA-256: ${biosInfo.sha256.take(20)}…",
                            color = SlateMuted,
                            fontSize = 10.sp,
                            fontFamily = FontFamily.Monospace
                        )
                    }
                }
            }

            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Button(
                    onClick = onPickBios,
                    colors = ButtonDefaults.buttonColors(containerColor = SlateAccent)
                ) {
                    Icon(Icons.Outlined.FileOpen, contentDescription = null)
                    Spacer(Modifier.width(6.dp))
                    Text(if (biosInfo.status == BiosStatus.MISSING) "Select BIOS File" else "Replace BIOS")
                }
                if (biosInfo.status != BiosStatus.MISSING) {
                    OutlinedButton(onClick = onRemoveBios) {
                        Text("Remove")
                    }
                }
            }
        }

        // Modular core packs section
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(SlateSurface)
                .border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
                .padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Icon(Icons.Outlined.Memory, contentDescription = null, tint = SlateAccent)
                Text("Modular Emulation Cores", color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
            }
            Text(
                "Only ARM64 modules are ever loaded on Android. PCSX2 desktop code is built strictly for Windows to keep this APK light.",
                color = SlateMuted,
                fontSize = 12.sp
            )
            cores.forEach { core ->
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(12.dp))
                        .border(1.dp, SlateBorder, RoundedCornerShape(12.dp))
                        .padding(12.dp),
                    horizontalArrangement = Arrangement.SpaceBetween,
                    verticalAlignment = Alignment.CenterVertically
                ) {
                    Column(modifier = Modifier.weight(1f)) {
                        Text(
                            "${core.displayName} · ${core.targetArch}",
                            color = SlateText,
                            fontSize = 14.sp,
                            fontWeight = FontWeight.Medium
                        )
                        Text(core.statusNote, color = SlateMuted, fontSize = 11.sp)
                    }
                    Text(
                        if (core.installed) "Ready" else "Not installed",
                        color = if (core.installed) SlateOk else SlateWarn,
                        fontSize = 12.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                }
            }
            OutlinedButton(onClick = onImportCoreSo) {
                Text("Import Core Module (.so)")
            }
        }

        // Custom GPU drivers (Pixel 8a Mali-G715 / Adreno Turnip)
        Column(
            modifier = Modifier
                .fillMaxWidth()
                .clip(RoundedCornerShape(16.dp))
                .background(SlateSurface)
                .border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
                .padding(18.dp),
            verticalArrangement = Arrangement.spacedBy(10.dp)
        ) {
            Text("Custom Vulkan GPU Driver", color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.SemiBold)
            Text(
                "Optional driver packs stay outside the base APK. On Pixel 8a (Mali-G715 / Tensor G3), importing MaliSX2 v0.8.1 (malisx2-0.8.1-62af14b8d4.zip, ~4.4 MB) can improve compatibility and speed over the system driver.",
                color = SlateMuted,
                fontSize = 12.sp
            )
            drivers.forEach { drv ->
                Row(
                    modifier = Modifier
                        .fillMaxWidth()
                        .clip(RoundedCornerShape(10.dp))
                        .border(1.dp, if (drv.active) SlateAccent else SlateBorder, RoundedCornerShape(10.dp))
                        .clickable { onSelectDriver(drv) }
                        .padding(12.dp),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.SpaceBetween
                ) {
                    Column {
                        Text(drv.name, color = SlateText, fontSize = 13.sp, fontWeight = FontWeight.Medium)
                        Text(drv.targetGpu, color = SlateMuted, fontSize = 11.sp)
                    }
                    if (drv.active) {
                        Text("Active", color = SlateAccent, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                    }
                }
            }
            Row(horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Button(
                    onClick = onFetchMaliSx2,
                    enabled = !isDownloadingDriver,
                    colors = ButtonDefaults.buttonColors(containerColor = SlateAccent)
                ) {
                    Text(if (isDownloadingDriver) "Downloading…" else "Fetch MaliSX2 v0.8.1")
                }
                OutlinedButton(onClick = onImportDriverZip, enabled = !isDownloadingDriver) {
                    Text("Import .zip")
                }
            }
        }
    }
}

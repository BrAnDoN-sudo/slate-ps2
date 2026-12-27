package com.slateps2.app.ui.screens

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.outlined.Add
import androidx.compose.material.icons.outlined.DeleteOutline
import androidx.compose.material.icons.outlined.FolderOpen
import androidx.compose.material.icons.outlined.PlayArrow
import androidx.compose.material.icons.outlined.WarningAmber
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.slateps2.app.model.BiosInfo
import com.slateps2.app.model.BiosStatus
import com.slateps2.app.model.RomItem
import com.slateps2.app.ui.theme.SlateAccent
import com.slateps2.app.ui.theme.SlateBorder
import com.slateps2.app.ui.theme.SlateMuted
import com.slateps2.app.ui.theme.SlateSurface
import com.slateps2.app.ui.theme.SlateText
import com.slateps2.app.ui.theme.SlateWarn

@Composable
fun LibraryScreen(
    roms: List<RomItem>,
    biosInfo: BiosInfo,
    preferredCoreId: String,
    onAddRom: () -> Unit,
    onAddFolder: () -> Unit,
    onLaunchRom: (RomItem) -> Unit,
    onRemoveRom: (String) -> Unit,
    onOpenBiosSetup: () -> Unit
) {
    var query by remember { mutableStateOf("") }
    val filtered = remember(roms, query) {
        if (query.isBlank()) roms
        else roms.filter {
            it.title.contains(query, ignoreCase = true) ||
                it.fileName.contains(query, ignoreCase = true)
        }
    }

    Column(
        modifier = Modifier
            .fillMaxSize()
            .padding(horizontal = 20.dp, vertical = 16.dp),
        verticalArrangement = Arrangement.spacedBy(14.dp)
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            horizontalArrangement = Arrangement.SpaceBetween,
            verticalAlignment = Alignment.CenterVertically
        ) {
            Column {
                Text("Library", color = SlateText, fontSize = 24.sp, fontWeight = FontWeight.SemiBold)
                Text(
                    "${roms.size} game${if (roms.size == 1) "" else "s"} · ARM64 modular host",
                    color = SlateMuted,
                    fontSize = 12.sp
                )
            }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedButton(onClick = onAddFolder) {
                    Icon(Icons.Outlined.FolderOpen, contentDescription = null, modifier = Modifier.size(16.dp))
                    Spacer(Modifier.width(6.dp))
                    Text("Folder", fontSize = 13.sp)
                }
                Button(
                    onClick = onAddRom,
                    colors = ButtonDefaults.buttonColors(containerColor = SlateAccent)
                ) {
                    Icon(Icons.Outlined.Add, contentDescription = null, modifier = Modifier.size(16.dp))
                    Spacer(Modifier.width(4.dp))
                    Text("Add ROM", fontSize = 13.sp, fontWeight = FontWeight.Medium)
                }
            }
        }

        if (biosInfo.status == BiosStatus.MISSING || biosInfo.status == BiosStatus.INVALID) {
            Row(
                modifier = Modifier
                    .fillMaxWidth()
                    .clip(RoundedCornerShape(14.dp))
                    .background(SlateWarn.copy(alpha = 0.10f))
                    .border(1.dp, SlateWarn.copy(alpha = 0.45f), RoundedCornerShape(14.dp))
                    .clickable(onClick = onOpenBiosSetup)
                    .padding(14.dp),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(12.dp)
            ) {
                Icon(Icons.Outlined.WarningAmber, contentDescription = null, tint = SlateWarn)
                Column(modifier = Modifier.weight(1f)) {
                    Text("PS2 BIOS required", color = SlateText, fontSize = 14.sp, fontWeight = FontWeight.SemiBold)
                    Text(
                        "Tap to learn why and select your dumped BIOS file — SlatePS2 copies it automatically.",
                        color = SlateMuted,
                        fontSize = 12.sp
                    )
                }
            }
        }

        if (roms.isNotEmpty()) {
            OutlinedTextField(
                value = query,
                onValueChange = { query = it },
                placeholder = { Text("Search ROMs", color = SlateMuted) },
                singleLine = true,
                modifier = Modifier.fillMaxWidth()
            )
        }

        if (filtered.isEmpty()) {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .weight(1f)
                    .clip(RoundedCornerShape(18.dp))
                    .background(SlateSurface)
                    .border(1.dp, SlateBorder, RoundedCornerShape(18.dp))
                    .padding(28.dp),
                contentAlignment = Alignment.Center
            ) {
                Column(horizontalAlignment = Alignment.CenterHorizontally, verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    Text("No ROMs added yet", color = SlateText, fontSize = 16.sp, fontWeight = FontWeight.Medium)
                    Text(
                        "Choose an .iso, .chd, .cso, .bin, .cue, or .elf file from your device.",
                        color = SlateMuted,
                        fontSize = 13.sp
                    )
                    Spacer(Modifier.height(6.dp))
                    OutlinedButton(onClick = onAddRom) {
                        Text("Choose ROM File")
                    }
                }
            }
        } else {
            LazyColumn(
                modifier = Modifier.weight(1f),
                verticalArrangement = Arrangement.spacedBy(10.dp)
            ) {
                items(filtered, key = { it.id }) { rom ->
                    RomRowCard(
                        rom = rom,
                        effectiveCore = rom.coreOverride ?: preferredCoreId,
                        onLaunch = { onLaunchRom(rom) },
                        onRemove = { onRemoveRom(rom.id) }
                    )
                }
            }
        }
    }
}

@Composable
private fun RomRowCard(
    rom: RomItem,
    effectiveCore: String,
    onLaunch: () -> Unit,
    onRemove: () -> Unit
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clip(RoundedCornerShape(14.dp))
            .background(SlateSurface)
            .border(1.dp, SlateBorder, RoundedCornerShape(14.dp))
            .clickable(onClick = onLaunch)
            .padding(horizontal = 16.dp, vertical = 14.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(12.dp)
    ) {
        Box(
            modifier = Modifier
                .size(44.dp)
                .clip(RoundedCornerShape(10.dp))
                .background(SlateAccent.copy(alpha = 0.14f)),
            contentAlignment = Alignment.Center
        ) {
            Text(
                rom.extension.removePrefix(".").uppercase(),
                color = SlateAccent,
                fontSize = 11.sp,
                fontWeight = FontWeight.Bold
            )
        }
        Column(modifier = Modifier.weight(1f)) {
            Text(
                rom.title,
                color = SlateText,
                fontSize = 15.sp,
                fontWeight = FontWeight.Medium,
                maxLines = 1,
                overflow = TextOverflow.Ellipsis
            )
            Text(
                buildString {
                    append(formatBytes(rom.sizeBytes))
                    append(" · ")
                    append(effectiveCore.uppercase())
                    if (rom.serial.isNotBlank()) append(" · ${rom.serial}")
                },
                color = SlateMuted,
                fontSize = 12.sp
            )
        }
        IconButton(onClick = onRemove) {
            Icon(Icons.Outlined.DeleteOutline, contentDescription = "Remove ROM", tint = SlateMuted)
        }
        Icon(Icons.Outlined.PlayArrow, contentDescription = "Launch ROM", tint = SlateAccent)
    }
}

private fun formatBytes(bytes: Long): String {
    if (bytes <= 0L) return "Unknown size"
    val mb = bytes / (1024.0 * 1024.0)
    return if (mb >= 1024.0) String.format("%.2f GB", mb / 1024.0) else String.format("%.1f MB", mb)
}

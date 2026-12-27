package com.slateps2.app.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

val SlateBg = Color(0xFF0B0D10)
val SlateSurface = Color(0xFF13171D)
val SlateSurfaceHigh = Color(0xFF1A2029)
val SlateBorder = Color(0xFF262E3A)
val SlateText = Color(0xFFE9EEF5)
val SlateMuted = Color(0xFF8B96A6)
val SlateAccent = Color(0xFF7C9BFF)
val SlateOk = Color(0xFF4CD495)
val SlateWarn = Color(0xFFF5B85A)
val SlateErr = Color(0xFFF26D7D)

private val DarkColors = darkColorScheme(
    primary = SlateAccent,
    onPrimary = Color(0xFF0A1020),
    background = SlateBg,
    onBackground = SlateText,
    surface = SlateSurface,
    onSurface = SlateText,
    surfaceVariant = SlateSurfaceHigh,
    onSurfaceVariant = SlateMuted,
    outline = SlateBorder,
    error = SlateErr
)

@Composable
fun SlateTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = DarkColors,
        content = content
    )
}

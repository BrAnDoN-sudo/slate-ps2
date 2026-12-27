package com.slateps2.app.ui.controls

import android.view.HapticFeedbackConstants
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Checkbox
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalView
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.slateps2.app.model.Ds2ButtonMask
import com.slateps2.app.model.Ds2ControlPlacement
import com.slateps2.app.model.Ds2InputState
import com.slateps2.app.model.Ds2LayoutProfile
import com.slateps2.app.ui.theme.SlateAccent
import com.slateps2.app.ui.theme.SlateBorder
import com.slateps2.app.ui.theme.SlateSurface
import com.slateps2.app.ui.theme.SlateText
import kotlin.math.hypot
import kotlin.math.roundToInt

@Composable
fun DualShockOverlay(
    layout: Ds2LayoutProfile,
    editMode: Boolean,
    hapticsEnabled: Boolean,
    onInputChange: (Ds2InputState) -> Unit,
    onLayoutChange: (Ds2LayoutProfile) -> Unit,
    onExitEditMode: () -> Unit,
    modifier: Modifier = Modifier
) {
    val view = LocalView.current
    val density = LocalDensity.current
    var buttons by remember { mutableIntStateOf(0) }
    var leftX by remember { mutableFloatStateOf(0f) }
    var leftY by remember { mutableFloatStateOf(0f) }
    var rightX by remember { mutableFloatStateOf(0f) }
    var rightY by remember { mutableFloatStateOf(0f) }
    var selectedControlId by remember { mutableStateOf<String?>(null) }

    fun emit() {
        onInputChange(Ds2InputState(buttons, leftX, leftY, rightX, rightY))
    }

    fun setBit(mask: Int, pressed: Boolean) {
        val next = if (pressed) buttons or mask else buttons and mask.inv()
        if (next != buttons) {
            buttons = next
            if (pressed && hapticsEnabled) {
                view.performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP)
            }
            emit()
        }
    }

    BoxWithConstraints(modifier = modifier.fillMaxSize()) {
        val widthPx = with(density) { maxWidth.toPx() }
        val heightPx = with(density) { maxHeight.toPx() }

        layout.controls.forEach { placement ->
            if (!placement.visible && !editMode) return@forEach

            val baseSizeDp: Dp = when (placement.id) {
                "dpad", "face" -> 132.dp
                "left_stick", "right_stick" -> 108.dp
                "l1", "l2", "r1", "r2" -> 76.dp
                "select", "start" -> 64.dp
                else -> 48.dp
            }
            val sizePx = with(density) { (baseSizeDp * placement.scale).toPx() }
            val centerX = placement.x * widthPx
            val centerY = placement.y * heightPx
            val isSelected = editMode && selectedControlId == placement.id

            val dragModifier = if (editMode) {
                Modifier.pointerInput(placement.id, layout.snapToGrid, widthPx, heightPx) {
                    detectDragGestures(
                        onDragStart = { selectedControlId = placement.id },
                        onDrag = { change, dragAmount ->
                            change.consume()
                            val current = layout.controls.find { it.id == placement.id } ?: return@detectDragGestures
                            var nx = (current.x + dragAmount.x / widthPx).coerceIn(0.04f, 0.96f)
                            var ny = (current.y + dragAmount.y / heightPx).coerceIn(0.04f, 0.96f)
                            if (layout.snapToGrid) {
                                nx = (nx * 40f).roundToInt() / 40f
                                ny = (ny * 20f).roundToInt() / 20f
                            }
                            onLayoutChange(
                                layout.copy(
                                    controls = layout.controls.map {
                                        if (it.id == placement.id) it.copy(x = nx, y = ny) else it
                                    }
                                )
                            )
                        }
                    )
                }
            } else {
                Modifier
            }

            Box(
                modifier = Modifier
                    .offset {
                        IntOffset(
                            (centerX - sizePx / 2f).roundToInt(),
                            (centerY - sizePx / 2f).roundToInt()
                        )
                    }
                    .size(baseSizeDp * placement.scale)
                    .alpha(if (placement.visible) placement.opacity else 0.25f)
                    .then(
                        if (isSelected) {
                            Modifier.border(2.dp, SlateAccent, RoundedCornerShape(16.dp))
                        } else if (editMode) {
                            Modifier.border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
                        } else {
                            Modifier
                        }
                    )
                    .then(dragModifier),
                contentAlignment = Alignment.Center
            ) {
                when (placement.id) {
                    "dpad" -> DPadCluster(
                        enabled = !editMode,
                        onDirection = { u, d, l, r ->
                            setBit(Ds2ButtonMask.UP, u)
                            setBit(Ds2ButtonMask.DOWN, d)
                            setBit(Ds2ButtonMask.LEFT, l)
                            setBit(Ds2ButtonMask.RIGHT, r)
                        }
                    )
                    "face" -> FaceButtonCluster(
                        enabled = !editMode,
                        onButton = { mask, down -> setBit(mask, down) }
                    )
                    "left_stick" -> AnalogStickControl(
                        label = "L",
                        enabled = !editMode,
                        deadzone = layout.stickDeadzone,
                        sensitivity = layout.stickSensitivity,
                        onChange = { x, y ->
                            leftX = x
                            leftY = y
                            emit()
                        }
                    )
                    "right_stick" -> AnalogStickControl(
                        label = "R",
                        enabled = !editMode,
                        deadzone = layout.stickDeadzone,
                        sensitivity = layout.stickSensitivity,
                        onChange = { x, y ->
                            rightX = x
                            rightY = y
                            emit()
                        }
                    )
                    "l1" -> PillButton("L1", !editMode) { setBit(Ds2ButtonMask.L1, it) }
                    "l2" -> PillButton("L2", !editMode) { setBit(Ds2ButtonMask.L2, it) }
                    "r1" -> PillButton("R1", !editMode) { setBit(Ds2ButtonMask.R1, it) }
                    "r2" -> PillButton("R2", !editMode) { setBit(Ds2ButtonMask.R2, it) }
                    "l3" -> RoundChipButton("L3", !editMode) { setBit(Ds2ButtonMask.L3, it) }
                    "r3" -> RoundChipButton("R3", !editMode) { setBit(Ds2ButtonMask.R3, it) }
                    "select" -> PillButton("SEL", !editMode) { setBit(Ds2ButtonMask.SELECT, it) }
                    "start" -> PillButton("START", !editMode) { setBit(Ds2ButtonMask.START, it) }
                }
            }
        }

        if (editMode) {
            val active: Ds2ControlPlacement? = layout.controls.find { it.id == selectedControlId }
            Column(
                modifier = Modifier
                    .align(Alignment.TopCenter)
                    .padding(top = 12.dp)
                    .clip(RoundedCornerShape(16.dp))
                    .background(SlateSurface.copy(alpha = 0.94f))
                    .border(1.dp, SlateBorder, RoundedCornerShape(16.dp))
                    .padding(horizontal = 16.dp, vertical = 10.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)
            ) {
                Row(
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(12.dp)
                ) {
                    Text(
                        text = if (active != null) "Editing: ${active.id.uppercase()}" else "Drag any control to move",
                        color = SlateText,
                        fontSize = 13.sp,
                        fontWeight = FontWeight.SemiBold
                    )
                    Checkbox(
                        checked = layout.snapToGrid,
                        onCheckedChange = { onLayoutChange(layout.copy(snapToGrid = it)) }
                    )
                    Text("Snap", color = SlateText, fontSize = 12.sp)
                    Button(
                        onClick = onExitEditMode,
                        colors = ButtonDefaults.buttonColors(containerColor = SlateAccent)
                    ) {
                        Text("Done", fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
                    }
                }
                if (active != null) {
                    Row(
                        verticalAlignment = Alignment.CenterVertically,
                        horizontalArrangement = Arrangement.spacedBy(10.dp)
                    ) {
                        Text("Scale", color = SlateText, fontSize = 12.sp)
                        Slider(
                            value = active.scale,
                            onValueChange = { v ->
                                onLayoutChange(
                                    layout.copy(
                                        controls = layout.controls.map {
                                            if (it.id == active.id) it.copy(scale = v) else it
                                        }
                                    )
                                )
                            },
                            valueRange = 0.6f..1.6f,
                            modifier = Modifier.size(width = 110.dp, height = 24.dp),
                            colors = SliderDefaults.colors(thumbColor = SlateAccent, activeTrackColor = SlateAccent)
                        )
                        Text("Opacity", color = SlateText, fontSize = 12.sp)
                        Slider(
                            value = active.opacity,
                            onValueChange = { v ->
                                onLayoutChange(
                                    layout.copy(
                                        controls = layout.controls.map {
                                            if (it.id == active.id) it.copy(opacity = v) else it
                                        }
                                    )
                                )
                            },
                            valueRange = 0.15f..1.0f,
                            modifier = Modifier.size(width = 110.dp, height = 24.dp),
                            colors = SliderDefaults.colors(thumbColor = SlateAccent, activeTrackColor = SlateAccent)
                        )
                        Checkbox(
                            checked = active.visible,
                            onCheckedChange = { vis ->
                                onLayoutChange(
                                    layout.copy(
                                        controls = layout.controls.map {
                                            if (it.id == active.id) it.copy(visible = vis) else it
                                        }
                                    )
                                )
                            }
                        )
                        Text("Visible", color = SlateText, fontSize = 12.sp)
                    }
                }
            }
        }
    }
}

@Composable
private fun DPadCluster(
    enabled: Boolean,
    onDirection: (up: Boolean, down: Boolean, left: Boolean, right: Boolean) -> Unit
) {
    val touchMod = if (enabled) {
        Modifier.pointerInput(Unit) {
            awaitPointerEventScope {
                while (true) {
                    val event = awaitPointerEvent()
                    val pressed = event.changes.any { it.pressed }
                    if (!pressed) {
                        onDirection(false, false, false, false)
                    } else {
                        val p = event.changes.first { it.pressed }.position
                        val cx = size.width / 2f
                        val cy = size.height / 2f
                        val dx = p.x - cx
                        val dy = p.y - cy
                        val dead = size.width * 0.12f
                        onDirection(
                            up = dy < -dead,
                            down = dy > dead,
                            left = dx < -dead,
                            right = dx > dead
                        )
                    }
                }
            }
        }
    } else Modifier

    Box(
        modifier = Modifier
            .fillMaxSize()
            .then(touchMod),
        contentAlignment = Alignment.Center
    ) {
        Box(
            Modifier
                .size(width = 36.dp, height = 104.dp)
                .clip(RoundedCornerShape(8.dp))
                .background(Color.White.copy(alpha = 0.18f))
                .border(1.dp, Color.White.copy(alpha = 0.35f), RoundedCornerShape(8.dp))
        )
        Box(
            Modifier
                .size(width = 104.dp, height = 36.dp)
                .clip(RoundedCornerShape(8.dp))
                .background(Color.White.copy(alpha = 0.18f))
                .border(1.dp, Color.White.copy(alpha = 0.35f), RoundedCornerShape(8.dp))
        )
    }
}

@Composable
private fun FaceButtonCluster(
    enabled: Boolean,
    onButton: (mask: Int, pressed: Boolean) -> Unit
) {
    Box(modifier = Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        FaceDot("△", Ds2ButtonMask.TRIANGLE, Color(0xFF56D8B4), Modifier.align(Alignment.TopCenter), enabled, onButton)
        FaceDot("○", Ds2ButtonMask.CIRCLE, Color(0xFFF27988), Modifier.align(Alignment.CenterEnd), enabled, onButton)
        FaceDot("×", Ds2ButtonMask.CROSS, Color(0xFF7FA6FF), Modifier.align(Alignment.BottomCenter), enabled, onButton)
        FaceDot("□", Ds2ButtonMask.SQUARE, Color(0xFFD19CFF), Modifier.align(Alignment.CenterStart), enabled, onButton)
    }
}

@Composable
private fun FaceDot(
    glyph: String,
    mask: Int,
    accent: Color,
    modifier: Modifier,
    enabled: Boolean,
    onButton: (Int, Boolean) -> Unit
) {
    var down by remember { mutableStateOf(false) }
    val touchMod = if (enabled) {
        Modifier.pointerInput(mask) {
            awaitPointerEventScope {
                while (true) {
                    val e = awaitPointerEvent()
                    val isDown = e.changes.any { it.pressed }
                    if (isDown != down) {
                        down = isDown
                        onButton(mask, isDown)
                    }
                }
            }
        }
    } else Modifier

    Box(
        modifier = modifier
            .size(44.dp)
            .clip(CircleShape)
            .background(if (down) accent.copy(alpha = 0.45f) else Color.White.copy(alpha = 0.16f))
            .border(1.5.dp, accent.copy(alpha = 0.7f), CircleShape)
            .then(touchMod),
        contentAlignment = Alignment.Center
    ) {
        Text(glyph, color = accent, fontSize = 19.sp, fontWeight = FontWeight.Bold)
    }
}

@Composable
private fun AnalogStickControl(
    label: String,
    enabled: Boolean,
    deadzone: Float,
    sensitivity: Float,
    onChange: (Float, Float) -> Unit
) {
    var knobX by remember { mutableFloatStateOf(0f) }
    var knobY by remember { mutableFloatStateOf(0f) }

    val touchMod = if (enabled) {
        Modifier.pointerInput(deadzone, sensitivity) {
            awaitPointerEventScope {
                while (true) {
                    val e = awaitPointerEvent()
                    val active = e.changes.firstOrNull { it.pressed }
                    if (active == null) {
                        if (knobX != 0f || knobY != 0f) {
                            knobX = 0f
                            knobY = 0f
                            onChange(0f, 0f)
                        }
                    } else {
                        val radius = size.width / 2f
                        var nx = ((active.position.x - radius) / radius) * sensitivity
                        var ny = ((active.position.y - radius) / radius) * sensitivity
                        val mag = hypot(nx, ny)
                        if (mag > 1f) {
                            nx /= mag
                            ny /= mag
                        }
                        knobX = nx
                        knobY = ny
                        val outX = if (mag < deadzone) 0f else nx
                        val outY = if (mag < deadzone) 0f else ny
                        onChange(outX, outY)
                    }
                }
            }
        }
    } else Modifier

    Box(
        modifier = Modifier
            .fillMaxSize()
            .clip(CircleShape)
            .background(Color.White.copy(alpha = 0.08f))
            .border(1.5.dp, Color.White.copy(alpha = 0.28f), CircleShape)
            .then(touchMod),
        contentAlignment = Alignment.Center
    ) {
        Box(
            modifier = Modifier
                .offset { IntOffset((knobX * 26.dp.toPx()).roundToInt(), (knobY * 26.dp.toPx()).roundToInt()) }
                .size(44.dp)
                .clip(CircleShape)
                .background(Color.White.copy(alpha = 0.26f))
                .border(1.dp, Color.White.copy(alpha = 0.5f), CircleShape),
            contentAlignment = Alignment.Center
        ) {
            Text(label, color = SlateText, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
        }
    }
}

@Composable
private fun PillButton(label: String, enabled: Boolean, onPress: (Boolean) -> Unit) {
    var down by remember { mutableStateOf(false) }
    val touchMod = if (enabled) {
        Modifier.pointerInput(label) {
            awaitPointerEventScope {
                while (true) {
                    val e = awaitPointerEvent()
                    val isDown = e.changes.any { it.pressed }
                    if (isDown != down) {
                        down = isDown
                        onPress(isDown)
                    }
                }
            }
        }
    } else Modifier

    Box(
        modifier = Modifier
            .size(width = 72.dp, height = 34.dp)
            .clip(RoundedCornerShape(12.dp))
            .background(if (down) SlateAccent.copy(alpha = 0.48f) else Color.White.copy(alpha = 0.16f))
            .border(1.dp, Color.White.copy(alpha = 0.36f), RoundedCornerShape(12.dp))
            .then(touchMod),
        contentAlignment = Alignment.Center
    ) {
        Text(label, color = SlateText, fontSize = 12.sp, fontWeight = FontWeight.SemiBold)
    }
}

@Composable
private fun RoundChipButton(label: String, enabled: Boolean, onPress: (Boolean) -> Unit) {
    var down by remember { mutableStateOf(false) }
    val touchMod = if (enabled) {
        Modifier.pointerInput(label) {
            awaitPointerEventScope {
                while (true) {
                    val e = awaitPointerEvent()
                    val isDown = e.changes.any { it.pressed }
                    if (isDown != down) {
                        down = isDown
                        onPress(isDown)
                    }
                }
            }
        }
    } else Modifier

    Box(
        modifier = Modifier
            .size(44.dp)
            .clip(CircleShape)
            .background(if (down) SlateAccent.copy(alpha = 0.48f) else Color.White.copy(alpha = 0.14f))
            .border(1.dp, Color.White.copy(alpha = 0.32f), CircleShape)
            .then(touchMod),
        contentAlignment = Alignment.Center
    ) {
        Text(label, color = SlateText, fontSize = 11.sp, fontWeight = FontWeight.SemiBold)
    }
}

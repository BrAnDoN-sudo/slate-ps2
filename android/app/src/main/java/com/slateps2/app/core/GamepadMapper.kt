package com.slateps2.app.core

import com.slateps2.app.model.Ds2ButtonMask
import com.slateps2.app.model.Ds2InputState
import kotlin.math.abs

/**
 * Pure-Kotlin gamepad math and state merging for Bluetooth/USB controllers.
 * Keeps digital keys, HAT D-pad axes, and analog triggers separate so releasing
 * one input source never clears a button held on another.
 */
object GamepadMapper {
    const val HAT_THRESHOLD = 0.5f
    const val TRIGGER_THRESHOLD = 0.25f

    /**
     * Smoothly rescales [value] from [deadzone, 1.0] onto [0.0, 1.0] so sticks
     * don't snap abruptly once crossing the deadzone edge.
     */
    fun applyDeadzone(value: Float, deadzone: Float): Float {
        val dz = deadzone.coerceIn(0f, 0.9f)
        val clamped = value.coerceIn(-1f, 1f)
        val mag = abs(clamped)
        if (mag <= dz) return 0f
        val scaled = ((mag - dz) / (1f - dz)).coerceIn(0f, 1f)
        return if (clamped < 0f) -scaled else scaled
    }

    fun hatToMask(hatX: Float, hatY: Float, threshold: Float = HAT_THRESHOLD): Int {
        var mask = 0
        if (hatX <= -threshold) mask = mask or Ds2ButtonMask.LEFT
        if (hatX >= threshold) mask = mask or Ds2ButtonMask.RIGHT
        if (hatY <= -threshold) mask = mask or Ds2ButtonMask.UP
        if (hatY >= threshold) mask = mask or Ds2ButtonMask.DOWN
        return mask
    }

    fun triggersToMask(l2: Float, r2: Float, threshold: Float = TRIGGER_THRESHOLD): Int {
        var mask = 0
        if (l2 >= threshold) mask = mask or Ds2ButtonMask.L2
        if (r2 >= threshold) mask = mask or Ds2ButtonMask.R2
        return mask
    }

    fun mergeInputs(touch: Ds2InputState, pad: Ds2InputState): Ds2InputState = Ds2InputState(
        buttons = touch.buttons or pad.buttons,
        leftX = if (abs(pad.leftX) >= abs(touch.leftX)) pad.leftX else touch.leftX,
        leftY = if (abs(pad.leftY) >= abs(touch.leftY)) pad.leftY else touch.leftY,
        rightX = if (abs(pad.rightX) >= abs(touch.rightX)) pad.rightX else touch.rightX,
        rightY = if (abs(pad.rightY) >= abs(touch.rightY)) pad.rightY else touch.rightY
    )
}

/**
 * Thread-safe tracker combining physical gamepad state with onscreen touch controls
 * without triggering Jetpack Compose recompositions on every analog sample.
 */
class GamepadStateTracker {
    @Volatile var deadzone: Float = 0.12f

    private val lock = Any()
    private var digitalButtons: Int = 0
    private var hatButtons: Int = 0
    private var triggerButtons: Int = 0
    private var leftX: Float = 0f
    private var leftY: Float = 0f
    private var rightX: Float = 0f
    private var rightY: Float = 0f
    private var touchState: Ds2InputState = Ds2InputState()

    fun setDigitalButton(mask: Int, pressed: Boolean): Ds2InputState = synchronized(lock) {
        digitalButtons = if (pressed) {
            digitalButtons or mask
        } else {
            digitalButtons and mask.inv()
        }
        mergedLocked()
    }

    fun updateAxes(
        rawLx: Float,
        rawLy: Float,
        rawRx: Float,
        rawRy: Float,
        hatX: Float,
        hatY: Float,
        l2Trigger: Float,
        r2Trigger: Float
    ): Ds2InputState = synchronized(lock) {
        val dz = deadzone
        leftX = GamepadMapper.applyDeadzone(rawLx, dz)
        leftY = GamepadMapper.applyDeadzone(rawLy, dz)
        rightX = GamepadMapper.applyDeadzone(rawRx, dz)
        rightY = GamepadMapper.applyDeadzone(rawRy, dz)
        hatButtons = GamepadMapper.hatToMask(hatX, hatY)
        triggerButtons = GamepadMapper.triggersToMask(l2Trigger, r2Trigger)
        mergedLocked()
    }

    fun updateTouch(next: Ds2InputState): Ds2InputState = synchronized(lock) {
        touchState = next
        mergedLocked()
    }

    fun resetGamepad(): Ds2InputState = synchronized(lock) {
        digitalButtons = 0
        hatButtons = 0
        triggerButtons = 0
        leftX = 0f
        leftY = 0f
        rightX = 0f
        rightY = 0f
        mergedLocked()
    }

    fun resetTouch(): Ds2InputState = synchronized(lock) {
        touchState = Ds2InputState()
        mergedLocked()
    }

    private fun mergedLocked(): Ds2InputState {
        val pad = Ds2InputState(
            buttons = digitalButtons or hatButtons or triggerButtons,
            leftX = leftX,
            leftY = leftY,
            rightX = rightX,
            rightY = rightY
        )
        return GamepadMapper.mergeInputs(touchState, pad)
    }
}

package com.slateps2.app

import com.slateps2.app.core.GamepadMapper
import com.slateps2.app.core.GamepadStateTracker
import com.slateps2.app.model.Ds2ButtonMask
import com.slateps2.app.model.Ds2InputState
import org.junit.Assert.assertEquals
import org.junit.Test

class GamepadMapperTest {
    @Test
    fun deadzoneZeroesSmallInputAndRescalesOutside() {
        assertEquals(0f, GamepadMapper.applyDeadzone(0.10f, 0.12f), 0.0001f)
        assertEquals(0f, GamepadMapper.applyDeadzone(-0.12f, 0.12f), 0.0001f)
        assertEquals(1f, GamepadMapper.applyDeadzone(1f, 0.15f), 0.0001f)
        assertEquals(-1f, GamepadMapper.applyDeadzone(-1f, 0.15f), 0.0001f)
        assertEquals(0.5f, GamepadMapper.applyDeadzone(0.55f, 0.10f), 0.0001f)
    }

    @Test
    fun hatAxesMapToDpadMask() {
        assertEquals(Ds2ButtonMask.LEFT or Ds2ButtonMask.UP, GamepadMapper.hatToMask(-1f, -1f))
        assertEquals(Ds2ButtonMask.RIGHT or Ds2ButtonMask.DOWN, GamepadMapper.hatToMask(1f, 1f))
        assertEquals(0, GamepadMapper.hatToMask(0.2f, -0.2f))
    }

    @Test
    fun analogTriggerReleaseDoesNotClearDigitalL2() {
        val tracker = GamepadStateTracker().apply { deadzone = 0.10f }
        tracker.setDigitalButton(Ds2ButtonMask.L2, true)
        val pressed = tracker.updateAxes(0f, 0f, 0f, 0f, 0f, 0f, l2Trigger = 0.9f, r2Trigger = 0.8f)
        assertEquals(Ds2ButtonMask.L2 or Ds2ButtonMask.R2, pressed.buttons)

        val triggerReleased = tracker.updateAxes(0f, 0f, 0f, 0f, 0f, 0f, l2Trigger = 0f, r2Trigger = 0f)
        assertEquals(Ds2ButtonMask.L2, triggerReleased.buttons)

        val digitalReleased = tracker.setDigitalButton(Ds2ButtonMask.L2, false)
        assertEquals(0, digitalReleased.buttons)
    }

    @Test
    fun mergesTouchAndPhysicalGamepadKeepingLargerAxis() {
        val tracker = GamepadStateTracker().apply { deadzone = 0.0f }
        tracker.updateTouch(Ds2InputState(buttons = Ds2ButtonMask.START, leftX = 0.3f, rightY = -0.8f))
        val merged = tracker.updateAxes(
            rawLx = 0.7f,
            rawLy = -0.2f,
            rawRx = 0.0f,
            rawRy = 0.1f,
            hatX = 1f,
            hatY = 0f,
            l2Trigger = 0f,
            r2Trigger = 0f
        )
        assertEquals(Ds2ButtonMask.START or Ds2ButtonMask.RIGHT, merged.buttons)
        assertEquals(0.7f, merged.leftX, 0.0001f)
        assertEquals(-0.2f, merged.leftY, 0.0001f)
        assertEquals(-0.8f, merged.rightY, 0.0001f)
    }

    @Test
    fun resetGamepadClearsButtonsAndSticksWithoutDroppingTouch() {
        val tracker = GamepadStateTracker().apply { deadzone = 0.0f }
        tracker.updateTouch(Ds2InputState(buttons = Ds2ButtonMask.CROSS))
        tracker.setDigitalButton(Ds2ButtonMask.CIRCLE, true)
        tracker.updateAxes(0.9f, -0.5f, 0.4f, 0.2f, -1f, 0f, 1f, 1f)

        val afterDisconnect = tracker.resetGamepad()
        assertEquals(Ds2ButtonMask.CROSS, afterDisconnect.buttons)
        assertEquals(0f, afterDisconnect.leftX, 0.0001f)
        assertEquals(0f, afterDisconnect.leftY, 0.0001f)
        assertEquals(0f, afterDisconnect.rightX, 0.0001f)
        assertEquals(0f, afterDisconnect.rightY, 0.0001f)
    }
}

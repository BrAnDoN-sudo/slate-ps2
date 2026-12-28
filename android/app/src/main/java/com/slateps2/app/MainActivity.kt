package com.slateps2.app

import android.content.Context
import android.hardware.input.InputManager
import android.os.Bundle
import android.view.InputDevice
import android.view.KeyEvent
import android.view.MotionEvent
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import com.slateps2.app.core.CoreBridge
import com.slateps2.app.core.CoreManager
import com.slateps2.app.core.GamepadStateTracker
import com.slateps2.app.data.BiosManager
import com.slateps2.app.data.LayoutStore
import com.slateps2.app.data.RomLibrary
import com.slateps2.app.model.Ds2ButtonMask
import com.slateps2.app.model.Ds2InputState
import com.slateps2.app.ui.SlateRoot
import com.slateps2.app.ui.theme.SlateTheme

class MainActivity : ComponentActivity() {
    private var physicalGamepadDetected by mutableStateOf(false)
    @Volatile private var isGameActive: Boolean = false

    private lateinit var coreBridge: CoreBridge
    private lateinit var inputManager: InputManager
    private val inputTracker = GamepadStateTracker()

    private val inputDeviceListener = object : InputManager.InputDeviceListener {
        override fun onInputDeviceAdded(deviceId: Int) {
            refreshConnectedGamepads()
        }

        override fun onInputDeviceRemoved(deviceId: Int) {
            val hadGamepad = physicalGamepadDetected
            refreshConnectedGamepads()
            if (hadGamepad && !physicalGamepadDetected) {
                pushInputState(inputTracker.resetGamepad())
            }
        }

        override fun onInputDeviceChanged(deviceId: Int) {
            refreshConnectedGamepads()
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        coreBridge = CoreBridge()
        inputManager = getSystemService(Context.INPUT_SERVICE) as InputManager
        refreshConnectedGamepads()

        val biosManager = BiosManager(this)
        val romLibrary = RomLibrary(this)
        val layoutStore = LayoutStore(this)
        val coreManager = CoreManager(this)

        setContent {
            SlateTheme {
                SlateRoot(
                    biosManager = biosManager,
                    romLibrary = romLibrary,
                    layoutStore = layoutStore,
                    coreManager = coreManager,
                    coreBridge = coreBridge,
                    physicalGamepadDetected = physicalGamepadDetected,
                    onGameActiveChange = { active ->
                        isGameActive = active
                        if (!active) {
                            inputTracker.resetTouch()
                            pushInputState(inputTracker.resetGamepad())
                        }
                    },
                    onDeadzoneChange = { dz ->
                        inputTracker.deadzone = dz
                    },
                    onTouchInput = { touch ->
                        pushInputState(inputTracker.updateTouch(touch))
                    }
                )
            }
        }
    }

    override fun onResume() {
        super.onResume()
        inputManager.registerInputDeviceListener(inputDeviceListener, null)
        refreshConnectedGamepads()
    }

    override fun onPause() {
        inputManager.unregisterInputDeviceListener(inputDeviceListener)
        super.onPause()
    }

    override fun dispatchKeyEvent(event: KeyEvent): Boolean {
        if (isGamepadSource(event.source)) {
            physicalGamepadDetected = true
            if (isGameActive) {
                val mask = mapKeyToDs2Mask(event.keyCode)
                if (mask != 0) {
                    when (event.action) {
                        KeyEvent.ACTION_DOWN -> {
                            pushInputState(inputTracker.setDigitalButton(mask, true))
                            return true
                        }
                        KeyEvent.ACTION_UP -> {
                            pushInputState(inputTracker.setDigitalButton(mask, false))
                            return true
                        }
                    }
                }
            }
        }
        return super.dispatchKeyEvent(event)
    }

    override fun onGenericMotionEvent(event: MotionEvent?): Boolean {
        if (event != null && isGamepadSource(event.source)) {
            physicalGamepadDetected = true
            if (isGameActive && event.action == MotionEvent.ACTION_MOVE) {
                val dev = event.device
                val lx = event.getAxisValue(MotionEvent.AXIS_X)
                val ly = event.getAxisValue(MotionEvent.AXIS_Y)
                val hasZ = dev?.getMotionRange(MotionEvent.AXIS_Z) != null
                val hasRz = dev?.getMotionRange(MotionEvent.AXIS_RZ) != null
                val rxRange = dev?.getMotionRange(MotionEvent.AXIS_RX)
                val ryRange = dev?.getMotionRange(MotionEvent.AXIS_RY)
                val rx = when {
                    hasZ -> event.getAxisValue(MotionEvent.AXIS_Z)
                    rxRange != null && rxRange.min < 0f -> event.getAxisValue(MotionEvent.AXIS_RX)
                    else -> 0f
                }
                val ry = when {
                    hasRz -> event.getAxisValue(MotionEvent.AXIS_RZ)
                    ryRange != null && ryRange.min < 0f -> event.getAxisValue(MotionEvent.AXIS_RY)
                    else -> 0f
                }
                val hatX = event.getAxisValue(MotionEvent.AXIS_HAT_X)
                val hatY = event.getAxisValue(MotionEvent.AXIS_HAT_Y)
                val l2 = maxOf(
                    event.getAxisValue(MotionEvent.AXIS_LTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_BRAKE)
                )
                val r2 = maxOf(
                    event.getAxisValue(MotionEvent.AXIS_RTRIGGER),
                    event.getAxisValue(MotionEvent.AXIS_GAS)
                )
                pushInputState(
                    inputTracker.updateAxes(
                        rawLx = lx,
                        rawLy = ly,
                        rawRx = rx,
                        rawRy = ry,
                        hatX = hatX,
                        hatY = hatY,
                        l2Trigger = l2,
                        r2Trigger = r2
                    )
                )
                return true
            }
        }
        return super.onGenericMotionEvent(event)
    }

    override fun onDestroy() {
        coreBridge.close()
        super.onDestroy()
    }

    private fun pushInputState(state: Ds2InputState) {
        if (isGameActive) {
            coreBridge.pushInput(state.buttons, state.leftX, state.leftY, state.rightX, state.rightY)
        }
    }

    private fun refreshConnectedGamepads() {
        val hasPad = InputDevice.getDeviceIds().any { id ->
            val dev = InputDevice.getDevice(id) ?: return@any false
            !dev.isVirtual && isGamepadSource(dev.sources)
        }
        physicalGamepadDetected = hasPad
    }

    private fun isGamepadSource(source: Int): Boolean =
        (source and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
            (source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK

    private fun mapKeyToDs2Mask(keyCode: Int): Int = when (keyCode) {
        KeyEvent.KEYCODE_BUTTON_A -> Ds2ButtonMask.CROSS
        KeyEvent.KEYCODE_BUTTON_B -> Ds2ButtonMask.CIRCLE
        KeyEvent.KEYCODE_BUTTON_X -> Ds2ButtonMask.SQUARE
        KeyEvent.KEYCODE_BUTTON_Y -> Ds2ButtonMask.TRIANGLE
        KeyEvent.KEYCODE_BUTTON_L1 -> Ds2ButtonMask.L1
        KeyEvent.KEYCODE_BUTTON_R1 -> Ds2ButtonMask.R1
        KeyEvent.KEYCODE_BUTTON_L2 -> Ds2ButtonMask.L2
        KeyEvent.KEYCODE_BUTTON_R2 -> Ds2ButtonMask.R2
        KeyEvent.KEYCODE_BUTTON_THUMBL -> Ds2ButtonMask.L3
        KeyEvent.KEYCODE_BUTTON_THUMBR -> Ds2ButtonMask.R3
        KeyEvent.KEYCODE_BUTTON_SELECT -> Ds2ButtonMask.SELECT
        KeyEvent.KEYCODE_BUTTON_START -> Ds2ButtonMask.START
        KeyEvent.KEYCODE_DPAD_UP -> Ds2ButtonMask.UP
        KeyEvent.KEYCODE_DPAD_DOWN -> Ds2ButtonMask.DOWN
        KeyEvent.KEYCODE_DPAD_LEFT -> Ds2ButtonMask.LEFT
        KeyEvent.KEYCODE_DPAD_RIGHT -> Ds2ButtonMask.RIGHT
        else -> 0
    }
}

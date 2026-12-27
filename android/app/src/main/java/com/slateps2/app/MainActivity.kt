package com.slateps2.app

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
import com.slateps2.app.data.BiosManager
import com.slateps2.app.data.LayoutStore
import com.slateps2.app.data.RomLibrary
import com.slateps2.app.ui.SlateRoot
import com.slateps2.app.ui.theme.SlateTheme

class MainActivity : ComponentActivity() {
    private var physicalGamepadDetected by mutableStateOf(false)
    private lateinit var coreBridge: CoreBridge

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        coreBridge = CoreBridge()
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
                    physicalGamepadDetected = physicalGamepadDetected
                )
            }
        }
    }

    override fun onKeyDown(keyCode: Int, event: KeyEvent?): Boolean {
        if (event != null && isGamepadSource(event.source)) {
            physicalGamepadDetected = true
        }
        return super.onKeyDown(keyCode, event)
    }

    override fun onGenericMotionEvent(event: MotionEvent?): Boolean {
        if (event != null && isGamepadSource(event.source)) {
            physicalGamepadDetected = true
        }
        return super.onGenericMotionEvent(event)
    }

    override fun onDestroy() {
        coreBridge.close()
        super.onDestroy()
    }

    private fun isGamepadSource(source: Int): Boolean =
        (source and InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD ||
            (source and InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK
}

package com.slateps2.app.core

import android.view.Surface

object NativeCoreBridge {
    val isNativeLoaded: Boolean = try {
        System.loadLibrary("slate_jni")
        true
    } catch (_: UnsatisfiedLinkError) {
        false
    }

    external fun nativeLoadCore(coreSoPath: String): Boolean
    external fun nativeInitCore(
        biosDir: String,
        memcardDir: String,
        savestateDir: String,
        cacheDir: String,
        driverPath: String,
        scale: Float
    ): Int
    external fun nativeSetSurface(surface: Surface?, width: Int, height: Int): Int
    external fun nativeLoadGame(romPath: String): Int
    external fun nativeRunFrame()
    external fun nativeSetInput(buttons: Int, lx: Float, ly: Float, rx: Float, ry: Float)
    external fun nativeUnloadAndClose()
    external fun nativeValidateBios(path: String): String
}

class CoreBridge {
    var activeCoreName: String = "Slate Diagnostic Core (Phase 1)"
        private set

    fun isUsingNativeBridge(): Boolean = NativeCoreBridge.isNativeLoaded

    fun pushInput(buttons: Int, lx: Float, ly: Float, rx: Float, ry: Float) {
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeSetInput(buttons, lx, ly, rx, ry)
        }
    }

    fun stepFrame() {
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeRunFrame()
        }
    }

    fun close() {
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeUnloadAndClose()
        }
    }
}

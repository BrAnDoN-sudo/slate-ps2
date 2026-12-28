package com.slateps2.app.core

import android.content.Context
import android.net.Uri
import android.view.Surface

object NativeCoreBridge {
    val isNativeLoaded: Boolean = try {
        System.loadLibrary("slate_jni")
        true
    } catch (_: UnsatisfiedLinkError) {
        false
    }

    external fun nativeSetAppContext(context: Context)
    external fun nativeCanOpenLibrary(libName: String): Boolean
    external fun nativeGetLastError(): String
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
    external fun nativeSetOption(key: String, value: String): Int
    external fun nativeSaveState(slot: Int): Int
    external fun nativeLoadState(slot: Int): Int
    external fun nativeGetTelemetry(): String
    external fun nativeUnloadAndClose()
    external fun nativeValidateBios(path: String): String

    @JvmStatic
    fun openSafFd(context: Context, uriString: String, writeMode: Boolean): Int {
        return try {
            val uri = Uri.parse(uriString)
            val mode = if (writeMode) "rw" else "r"
            context.contentResolver.openFileDescriptor(uri, mode)?.detachFd() ?: -1
        } catch (_: Throwable) {
            -1
        }
    }
}

class CoreBridge {
    var activeCoreName: String = "ARMSX2"
        private set

    fun isUsingNativeBridge(): Boolean = NativeCoreBridge.isNativeLoaded

    fun setAppContext(context: Context) {
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeSetAppContext(context.applicationContext)
        }
    }

    fun canOpenLibrary(libName: String): Boolean =
        NativeCoreBridge.isNativeLoaded && NativeCoreBridge.nativeCanOpenLibrary(libName)

    fun getLastError(): String =
        if (NativeCoreBridge.isNativeLoaded) NativeCoreBridge.nativeGetLastError() else "Native bridge not loaded"

    fun loadCore(adapterSoPath: String, libretroSoPath: String? = null, displayName: String = "ARMSX2"): Boolean {
        if (!NativeCoreBridge.isNativeLoaded) return false
        val ok = NativeCoreBridge.nativeLoadCore(adapterSoPath)
        if (ok) {
            if (!libretroSoPath.isNullOrBlank()) {
                NativeCoreBridge.nativeSetOption("libretro_core_path", libretroSoPath)
            }
            activeCoreName = displayName
        }
        return ok
    }

    fun initAndLoadGame(
        biosDir: String,
        memcardDir: String,
        savestateDir: String,
        cacheDir: String,
        driverPath: String,
        scale: Float,
        romPath: String
    ): Int {
        if (!NativeCoreBridge.isNativeLoaded) return -2
        val initRes = NativeCoreBridge.nativeInitCore(
            biosDir, memcardDir, savestateDir, cacheDir, driverPath, scale
        )
        if (initRes != 0) return initRes
        return NativeCoreBridge.nativeLoadGame(romPath)
    }

    fun setSurface(surface: Surface?, width: Int, height: Int): Int =
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeSetSurface(surface, width, height)
        } else {
            -2
        }

    fun getTelemetry(): String =
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeGetTelemetry()
        } else {
            "0|0|0|ui-only"
        }

    fun pushInput(buttons: Int, lx: Float, ly: Float, rx: Float, ry: Float) {
        if (NativeCoreBridge.isNativeLoaded) {
            NativeCoreBridge.nativeSetInput(buttons, lx, ly, rx, ry)
        }
    }

    fun saveState(slot: Int): Boolean =
        NativeCoreBridge.isNativeLoaded && NativeCoreBridge.nativeSaveState(slot) == 0

    fun loadState(slot: Int): Boolean =
        NativeCoreBridge.isNativeLoaded && NativeCoreBridge.nativeLoadState(slot) == 0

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

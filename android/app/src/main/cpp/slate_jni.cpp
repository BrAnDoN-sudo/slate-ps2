#include <android/log.h>
#include <android/native_window_jni.h>
#include <dlfcn.h>
#include <jni.h>

#include <cstdint>
#include <string>

#include "ps2core/ps2core_api.h"
#include "slate/bios_validator.hpp"

#define LOG_TAG "SlateJNI"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

namespace {

struct LoadedCore {
    void* handle = nullptr;
    const Ps2CoreVTable* vt = nullptr;
    Ps2CoreContext* ctx = nullptr;
};

LoadedCore g_core;
ANativeWindow* g_window = nullptr;
JavaVM* g_vm = nullptr;
jobject g_app_ctx = nullptr;
jclass g_bridge_cls = nullptr;
jmethodID g_open_saf_mid = nullptr;
std::string g_last_error;

int slate_open_saf_fd(const char* uri_str, int write_mode) {
    if (!uri_str || !g_vm || !g_app_ctx || !g_bridge_cls || !g_open_saf_mid) {
        return -1;
    }
    JNIEnv* env = nullptr;
    bool attached = false;
    const jint env_res = g_vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6);
    if (env_res == JNI_EDETACHED) {
        if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK || !env) {
            return -1;
        }
        attached = true;
    } else if (env_res != JNI_OK || !env) {
        return -1;
    }

    jstring juri = env->NewStringUTF(uri_str);
    int fd = -1;
    if (juri) {
        fd = static_cast<int>(env->CallStaticIntMethod(
            g_bridge_cls,
            g_open_saf_mid,
            g_app_ctx,
            juri,
            write_mode ? JNI_TRUE : JNI_FALSE
        ));
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            fd = -1;
        }
        env->DeleteLocalRef(juri);
    }
    if (attached) {
        g_vm->DetachCurrentThread();
    }
    return fd;
}

void release_window() {
    if (g_window) {
        ANativeWindow_release(g_window);
        g_window = nullptr;
    }
}

void PS2CORE_CALL jni_log_cb(Ps2CoreLogLevel level, const char* msg, void*) {
    const int prio = (level == PS2CORE_LOG_ERROR) ? ANDROID_LOG_ERROR
                   : (level == PS2CORE_LOG_WARN)  ? ANDROID_LOG_WARN
                                                  : ANDROID_LOG_INFO;
    if (level == PS2CORE_LOG_ERROR && msg && msg[0] != '\0') {
        const std::string s(msg);
        const bool benign_nvm =
            (s.find("MEC file") != std::string::npos || s.find(".nvm") != std::string::npos) &&
            s.find("creating default") != std::string::npos;
        if (!benign_nvm) {
            g_last_error = s;
        }
    }
    __android_log_print(prio, "SlateCore", "%s", msg ? msg : "");
}

std::string jstring_to_std(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* chars = env->GetStringUTFChars(s, nullptr);
    std::string out = chars ? chars : "";
    if (chars) env->ReleaseStringUTFChars(s, chars);
    return out;
}

void close_core() {
    if (g_core.ctx && g_core.vt && g_core.vt->destroy) {
        g_core.vt->destroy(g_core.ctx);
    }
    if (g_core.handle) {
        dlclose(g_core.handle);
    }
    g_core = {};
    release_window();
}

} // namespace

extern "C" JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void*) {
    g_vm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv(reinterpret_cast<void**>(&env), JNI_VERSION_1_6) == JNI_OK && env) {
        jclass local = env->FindClass("com/slateps2/app/core/NativeCoreBridge");
        if (local) {
            g_bridge_cls = reinterpret_cast<jclass>(env->NewGlobalRef(local));
            g_open_saf_mid = env->GetStaticMethodID(
                g_bridge_cls,
                "openSafFd",
                "(Landroid/content/Context;Ljava/lang/String;Z)I"
            );
            env->DeleteLocalRef(local);
        }
    }
    return JNI_VERSION_1_6;
}

extern "C" JNIEXPORT void JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeSetAppContext(
    JNIEnv* env,
    jobject,
    jobject context
) {
    if (g_app_ctx) {
        env->DeleteGlobalRef(g_app_ctx);
        g_app_ctx = nullptr;
    }
    if (context) {
        g_app_ctx = env->NewGlobalRef(context);
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeCanOpenLibrary(
    JNIEnv* env,
    jobject,
    jstring jLibName
) {
    const std::string name = jstring_to_std(env, jLibName);
    if (name.empty()) return JNI_FALSE;
    void* handle = dlopen(name.c_str(), RTLD_LAZY | RTLD_LOCAL);
    if (!handle) {
        return JNI_FALSE;
    }
    dlclose(handle);
    return JNI_TRUE;
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeGetLastError(JNIEnv* env, jobject) {
    return env->NewStringUTF(g_last_error.c_str());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeLoadCore(
    JNIEnv* env,
    jobject,
    jstring jCoreSoPath
) {
    close_core();
    g_last_error.clear();
    const std::string path = jstring_to_std(env, jCoreSoPath);
    void* handle = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        const char* err = dlerror();
        g_last_error = "dlopen(" + path + "): " + (err ? err : "unknown");
        LOGE("%s", g_last_error.c_str());
        return JNI_FALSE;
    }

    auto get_vt = reinterpret_cast<Ps2CoreGetVTableFn>(dlsym(handle, PS2CORE_ENTRYPOINT_SYMBOL));
    if (!get_vt) {
        g_last_error = "Missing " PS2CORE_ENTRYPOINT_SYMBOL " in " + path;
        LOGE("%s", g_last_error.c_str());
        dlclose(handle);
        return JNI_FALSE;
    }

    const Ps2CoreVTable* vt = get_vt();
    if (!vt || vt->abi_version != PS2CORE_ABI_VERSION) {
        g_last_error = "ABI mismatch loading " + path;
        LOGE("%s", g_last_error.c_str());
        dlclose(handle);
        return JNI_FALSE;
    }

    Ps2CoreHostCallbacks cbs{jni_log_cb, nullptr, nullptr};
    Ps2CoreContext* ctx = nullptr;
    if (vt->create(&cbs, &ctx) != PS2CORE_OK || !ctx) {
        g_last_error = "Failed to create context in " + path;
        dlclose(handle);
        return JNI_FALSE;
    }

    g_core = {handle, vt, ctx};
    if (vt->set_option) {
        const std::string opener_addr = std::to_string(reinterpret_cast<uintptr_t>(&slate_open_saf_fd));
        vt->set_option(ctx, "slate_saf_opener", opener_addr.c_str());
    }
    LOGI("Loaded modular core from %s", path.c_str());
    return JNI_TRUE;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeInitCore(
    JNIEnv* env,
    jobject,
    jstring jBiosDir,
    jstring jMemcardDir,
    jstring jSavestateDir,
    jstring jCacheDir,
    jstring jDriverPath,
    jfloat scale
) {
    if (!g_core.vt || !g_core.ctx) return PS2CORE_ERR_NOT_INITIALIZED;
    const std::string bios = jstring_to_std(env, jBiosDir);
    const std::string mc = jstring_to_std(env, jMemcardDir);
    const std::string ss = jstring_to_std(env, jSavestateDir);
    const std::string cache = jstring_to_std(env, jCacheDir);
    const std::string drv = jstring_to_std(env, jDriverPath);

    Ps2CoreConfig cfg{};
    cfg.bios_dir = bios.c_str();
    cfg.memcard_dir = mc.c_str();
    cfg.savestate_dir = ss.c_str();
    cfg.cache_dir = cache.c_str();
    cfg.custom_vulkan_driver_path = drv.empty() ? nullptr : drv.c_str();
    cfg.renderer = PS2CORE_RENDERER_VULKAN;
    cfg.resolution_scale = scale;
    cfg.vsync_enabled = 1;
    cfg.frame_limit = 1;
    return g_core.vt->init(g_core.ctx, &cfg);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeSetSurface(
    JNIEnv* env,
    jobject,
    jobject surface,
    jint width,
    jint height
) {
    if (!g_core.vt || !g_core.ctx) return PS2CORE_ERR_NOT_INITIALIZED;
    ANativeWindow* new_win = surface ? ANativeWindow_fromSurface(env, surface) : nullptr;
    ANativeWindow* old_win = g_window;
    g_window = new_win;
    Ps2CoreSurface s{g_window, static_cast<uint32_t>(width), static_cast<uint32_t>(height), 60.0f};
    const Ps2CoreStatus st = g_core.vt->set_surface(g_core.ctx, &s);
    if (old_win) {
        ANativeWindow_release(old_win);
    }
    return st;
}

extern "C" JNIEXPORT jint JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeLoadGame(
    JNIEnv* env,
    jobject,
    jstring jRomPath
) {
    if (!g_core.vt || !g_core.ctx) return PS2CORE_ERR_NOT_INITIALIZED;
    const std::string rom = jstring_to_std(env, jRomPath);
    return g_core.vt->load_game(g_core.ctx, rom.c_str());
}

extern "C" JNIEXPORT void JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeRunFrame(JNIEnv*, jobject) {
    if (g_core.vt && g_core.ctx) {
        g_core.vt->run_frame(g_core.ctx);
    }
}

extern "C" JNIEXPORT void JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeSetInput(
    JNIEnv*,
    jobject,
    jint buttons,
    jfloat lx,
    jfloat ly,
    jfloat rx,
    jfloat ry
) {
    if (!g_core.vt || !g_core.ctx) return;
    Ps2Ds2State st{};
    st.buttons = static_cast<uint32_t>(buttons);
    st.left_x = lx;
    st.left_y = ly;
    st.right_x = rx;
    st.right_y = ry;
    g_core.vt->set_input(g_core.ctx, 0, &st);
}

extern "C" JNIEXPORT void JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeUnloadAndClose(JNIEnv*, jobject) {
    if (g_core.vt && g_core.ctx && g_core.vt->unload_game) {
        g_core.vt->unload_game(g_core.ctx);
    }
    close_core();
}

extern "C" JNIEXPORT jint JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeSetOption(
    JNIEnv* env,
    jobject,
    jstring jKey,
    jstring jValue
) {
    if (!g_core.vt || !g_core.ctx || !g_core.vt->set_option) return PS2CORE_ERR_NOT_INITIALIZED;
    const std::string key = jstring_to_std(env, jKey);
    const std::string val = jstring_to_std(env, jValue);
    return g_core.vt->set_option(g_core.ctx, key.c_str(), val.c_str());
}

extern "C" JNIEXPORT jint JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeSaveState(JNIEnv*, jobject, jint slot) {
    if (!g_core.vt || !g_core.ctx || !g_core.vt->save_state) return PS2CORE_ERR_NOT_INITIALIZED;
    return g_core.vt->save_state(g_core.ctx, slot);
}

extern "C" JNIEXPORT jint JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeLoadState(JNIEnv*, jobject, jint slot) {
    if (!g_core.vt || !g_core.ctx || !g_core.vt->load_state) return PS2CORE_ERR_NOT_INITIALIZED;
    return g_core.vt->load_state(g_core.ctx, slot);
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeGetTelemetry(JNIEnv* env, jobject) {
    if (!g_core.vt || !g_core.ctx || !g_core.vt->get_telemetry) {
        return env->NewStringUTF("0|0|0|stub");
    }
    Ps2CoreTelemetry tel{};
    if (g_core.vt->get_telemetry(g_core.ctx, &tel) != PS2CORE_OK) {
        return env->NewStringUTF("0|0|0|error");
    }
    const std::string packed =
        std::to_string(tel.fps) + "|" +
        std::to_string(tel.frame_time_ms) + "|" +
        std::to_string(tel.frames_rendered) + "|" +
        (tel.active_driver ? tel.active_driver : "system");
    return env->NewStringUTF(packed.c_str());
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_slateps2_app_core_NativeCoreBridge_nativeValidateBios(
    JNIEnv* env,
    jobject,
    jstring jPath
) {
    const std::string path = jstring_to_std(env, jPath);
    const slate::BiosValidationResult res = slate::validate_bios_file(path);
    const std::string status =
        (res.status == slate::BiosStatus::Valid) ? "VALID"
      : (res.status == slate::BiosStatus::Warning) ? "WARNING"
      : "INVALID";
    const std::string packed = status + "|" + res.region + "|" + res.version + "|" + res.sha256 + "|" + res.message;
    return env->NewStringUTF(packed.c_str());
}

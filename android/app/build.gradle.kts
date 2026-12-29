plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
    id("org.jetbrains.kotlin.plugin.compose")
}

base {
    archivesName.set("SlatePS2-v1.0.0-android-arm64")
}

val enableNative: Boolean = (findProperty("slate.enableNative")?.toString()?.toBoolean() == true)
val includeStubCore: Boolean = (findProperty("slate.includeStubCore")?.toString()?.toBooleanStrictOrNull() ?: true)

android {
    namespace = "com.slateps2.app"
    compileSdk = 35

    defaultConfig {
        applicationId = "com.slateps2.app"
        minSdk = 28
        targetSdk = 35
        versionCode = 100
        versionName = "1.0.0"

        testInstrumentationRunner = "androidx.test.runner.AndroidJUnitRunner"
        buildConfigField("boolean", "INCLUDE_STUB_CORE", "$includeStubCore")

        // Strictly ARM64-only: never bundle x86, x86_64, or armeabi-v7a.
        ndk {
            abiFilters += listOf("arm64-v8a")
        }

        if (enableNative) {
            externalNativeBuild {
                cmake {
                    cppFlags += listOf("-std=c++20", "-O2", "-Wall")
                    arguments += listOf(
                        "-DANDROID_STL=c++_shared",
                        "-DSLATE_BUILD_STUB=${if (includeStubCore) "ON" else "OFF"}"
                    )
                }
            }
        }
    }

    if (enableNative) {
        ndkVersion = "27.0.12077973"
        externalNativeBuild {
            cmake {
                path = file("src/main/cpp/CMakeLists.txt")
                version = "3.22.1"
            }
        }
    }

    signingConfigs {
        create("release") {
            val ksPath = System.getenv("SLATE_KEYSTORE_PATH")
            if (!ksPath.isNullOrBlank()) {
                storeFile = file(ksPath)
                storePassword = System.getenv("SLATE_KEYSTORE_PASSWORD") ?: ""
                keyAlias = System.getenv("SLATE_KEY_ALIAS") ?: "slateps2"
                keyPassword = System.getenv("SLATE_KEY_PASSWORD") ?: ""
            }
        }
    }

    buildTypes {
        release {
            // Keep R8/shrinking off so JNI callbacks (NativeCoreBridge / openSafFd)
            // remain intact without requiring a full post-R8 device re-verification.
            isMinifyEnabled = false
            isShrinkResources = false
            val ksPath = System.getenv("SLATE_KEYSTORE_PATH")
            signingConfig = if (!ksPath.isNullOrBlank()) {
                signingConfigs.getByName("release")
            } else {
                signingConfigs.getByName("debug")
            }
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
        debug {
            isMinifyEnabled = false
        }
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }

    buildFeatures {
        compose = true
        buildConfig = true
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
        resources {
            excludes += "/META-INF/{AL2.0,LGPL2.1}"
        }
    }
}

dependencies {
    val composeBom = platform("androidx.compose:compose-bom:2024.09.02")
    implementation(composeBom)
    androidTestImplementation(composeBom)

    implementation("androidx.core:core-ktx:1.13.1")
    implementation("androidx.lifecycle:lifecycle-runtime-ktx:2.8.6")
    implementation("androidx.activity:activity-compose:1.9.2")
    implementation("androidx.documentfile:documentfile:1.0.1")

    implementation("androidx.compose.ui:ui")
    implementation("androidx.compose.ui:ui-graphics")
    implementation("androidx.compose.ui:ui-tooling-preview")
    implementation("androidx.compose.material3:material3")
    implementation("androidx.compose.material:material-icons-extended")

    debugImplementation("androidx.compose.ui:ui-tooling")
    testImplementation("junit:junit:4.13.2")
    testImplementation("org.json:json:20240303")
}

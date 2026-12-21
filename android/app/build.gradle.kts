// ============================================================================
// Copyright (c) 2026 MoonKnight (Venompool888 / venompool). All Rights Reserved.
// NON-COMMERCIAL ATTRIBUTION LICENSE — 100% FREE / NOT FOR SALE.
// Official channels: https://github.com/Venompool888/nrfw-openbeta-trainer
//                    https://pan.quark.cn/s/1815c6081126
// Free non-commercial sharing & derivative works are permitted ONLY if 100%
// free with full MoonKnight / Venompool888 attribution preserved. Commercial
// use, monetization, resale, paid bundling, or removing author attribution
// (manually or via automated/AI tools) is strictly prohibited.
// See LICENSE and NOTICE in the repository root.
// ============================================================================

plugins {
    id("com.android.application")
    id("org.jetbrains.kotlin.android")
}

android {
    namespace = "com.moonknight.nrfwtrainer"
    compileSdk = 35

    val nrfwDev = project.findProperty("nrfwDev")?.toString()?.toBoolean() == true
    val nrfwGitSha = project.findProperty("nrfwGitSha")?.toString()?.trim().orEmpty()

    defaultConfig {
        applicationId = "com.moonknight.nrfwtrainer"
        minSdk = 26
        targetSdk = 35
        versionCode = 4000
        versionName = "0.4.0-dev"
        manifestPlaceholders["appLabel"] = "@string/app_name"

        buildConfigField("String", "AUTHOR_DISPLAY", "\"MoonKnight (Venompool888)\"")
        buildConfigField("String", "GITHUB_URL", "\"https://github.com/Venompool888/nrfw-openbeta-trainer\"")
        buildConfigField("String", "QUARK_URL", "\"https://pan.quark.cn/s/1815c6081126\"")
        buildConfigField("int", "DEFAULT_PORT", "27588")
        buildConfigField("int", "DISCOVERY_PORT", "27589")
    }

    buildFeatures {
        buildConfig = true
        viewBinding = false
    }

    androidResources {
        // Keep NPAK archive & official game UI audio clips uncompressed in APK
        // so AssetManager.openFd() zero-copy mmap and SoundPool loading work cleanly.
        noCompress += listOf("pak", "mp3", "wav")
    }

    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }

    kotlinOptions {
        jvmTarget = "17"
    }

    buildTypes {
        debug {
            isDebuggable = true
            isMinifyEnabled = false
            if (nrfwDev) {
                applicationIdSuffix = ".dev"
                manifestPlaceholders["appLabel"] = "NRFW 伴侣 Dev"
                if (nrfwGitSha.isNotEmpty()) {
                    versionNameSuffix = "+$nrfwGitSha"
                }
            }
        }
        release {
            isMinifyEnabled = false
            proguardFiles(
                getDefaultProguardFile("proguard-android-optimize.txt"),
                "proguard-rules.pro"
            )
        }
    }

    packaging {
        resources {
            excludes += listOf(
                "META-INF/LICENSE*",
                "META-INF/NOTICE*"
            )
        }
    }
}

dependencies {
    implementation("androidx.core:core-ktx:1.15.0")
    implementation("androidx.appcompat:appcompat:1.7.0")
    implementation("com.google.android.material:material:1.12.0")
    implementation("androidx.recyclerview:recyclerview:1.3.2")
    implementation("androidx.activity:activity-ktx:1.9.3")
    implementation("androidx.webkit:webkit:1.12.1")
    implementation("com.journeyapps:zxing-android-embedded:4.3.0")
    implementation("com.google.zxing:core:3.5.3")
}

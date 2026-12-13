plugins { id("com.android.application") }

val lazyJit: Boolean = (project.findProperty("HP_LAZY_JIT")?.toString()
    ?: System.getenv("HP_LAZY_JIT") ?: "true").toBoolean()

android {
    namespace = "ch.plum.houseparty"
    compileSdk = 35
    ndkVersion = "27.3.13750724"
    buildToolsVersion = "35.0.0"
    defaultConfig {
        applicationId = "ch.plum.houseparty"
        minSdk = 29
        targetSdk = 35
        versionCode = 7
        versionName = if (lazyJit) "0.2.0-lazy" else "0.2.0-aot"
        buildConfigField("boolean", "LAZY_JIT", lazyJit.toString())
        ndk { abiFilters += "arm64-v8a" }
    }
    buildFeatures {
        buildConfig = true
    }
    // 16-KiB uncompressed page-aligned native libs (Turnip is downloaded on-demand to files/drivers/, never bundled).
    packaging {
        jniLibs {
            useLegacyPackaging = false
        }
    }
    val ks = System.getenv("HP_KEYSTORE")
    signingConfigs {
        if (ks != null) create("own") {
            storeFile = file(ks)
            storePassword = System.getenv("HP_KEYSTORE_PASSWORD")
            keyAlias = System.getenv("HP_KEY_ALIAS")
            keyPassword = System.getenv("HP_KEY_PASSWORD")
        }
    }
    buildTypes {
        getByName("debug") { isDebuggable = true }
        getByName("release") {
            isMinifyEnabled = false
            signingConfig = signingConfigs.getByName(if (ks != null) "own" else "debug")
        }
    }
    compileOptions {
        sourceCompatibility = JavaVersion.VERSION_17
        targetCompatibility = JavaVersion.VERSION_17
    }
}

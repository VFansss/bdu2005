plugins {
    id("com.android.application")
}

val repoRoot: File = rootDir.parentFile
val hell2kJava: File = repoRoot.resolve("src/third_party/hell2k/android/app/src/main/java")
val gameVersion: String = providers.fileContents(layout.projectDirectory.file("../../VERSION")).asText.get().trim()
val gameVersionCode: Int = run {
    val m = Regex("""^(\d+)\.(\d+)\.(\d+)(?:-.*)?$""").matchEntire(gameVersion) ?: error("Invalid VERSION: '$gameVersion'")
    m.groupValues[1].toInt() * 10000 + m.groupValues[2].toInt() * 100 + m.groupValues[3].toInt()
}

fun signingValue(name: String): String? =
    (findProperty(name) as String?) ?: System.getenv(name.uppercase().replace('.', '_'))

val releaseKeystore = signingValue("bomb2k5.android.keystore.path")

android {
    namespace = "org.bomb2k5.app"
    compileSdk = 37
    ndkVersion = "29.0.14206865"

    defaultConfig {
        applicationId = "org.bomb2k5.app"
        minSdk = 29
        targetSdk = 37
        versionCode = maxOf(gameVersionCode, 1)
        versionName = gameVersion

        ndk {
            abiFilters += (findProperty("bomb2k5.abis") as String).split(",").map { it.trim() }
        }
        externalNativeBuild {
            cmake {
                arguments += listOf("-DBOMB2K5_BUILD_TESTS=OFF", "-DANDROID_STL=c++_static")
                val sdl = repoRoot.resolve("build/native/_deps/sdl3-src")  // already there after a desktop build
                if (sdl.resolve("CMakeLists.txt").isFile) {
                    arguments += "-DFETCHCONTENT_SOURCE_DIR_SDL3=${sdl.invariantSeparatorsPath}"
                }
                // Also in debug builds: without optimisation the game runs at about 1 FPS.
                cFlags += listOf("-O3", "-DNDEBUG")
                cppFlags += listOf("-O3", "-DNDEBUG")
                targets += "bomb2k5"
            }
        }
    }

    buildFeatures {
        buildConfig = true
    }

    signingConfigs {
        if (releaseKeystore != null) {
            create("release") {
                storeFile = file(releaseKeystore)
                storePassword = signingValue("bomb2k5.android.keystore.password")
                keyAlias = signingValue("bomb2k5.android.key.alias")
                keyPassword = signingValue("bomb2k5.android.key.password")
            }
        }
    }

    buildTypes {
        getByName("debug") {
            applicationIdSuffix = ".debug"
            versionNameSuffix = "-debug"
        }
        getByName("release") {
            isMinifyEnabled = false
            signingConfig = signingConfigs.findByName("release")
        }
    }

    externalNativeBuild {
        cmake {
            path = repoRoot.resolve("CMakeLists.txt")
            version = "4.1.2"
        }
    }

    packaging {
        jniLibs {
            useLegacyPackaging = false  // for devices with memory pages of 16 KB
        }
    }

    lint {
        disable += listOf("GradleDependency", "OldTargetApi", "NewerVersionAvailable")
    }
}

/** Files that enter the APK from outside this folder. The Android plugin wants them made by a task. */
abstract class CollectFiles : DefaultTask() {
    @get:InputFiles
    @get:PathSensitive(PathSensitivity.RELATIVE)
    abstract val from: ConfigurableFileCollection

    @get:Internal
    abstract val base: DirectoryProperty

    @get:OutputDirectory
    abstract val into: DirectoryProperty

    @TaskAction
    fun copy() {
        val out = into.get().asFile
        out.deleteRecursively()
        from.files.forEach { it.copyTo(out.resolve(it.relativeTo(base.get().asFile).invariantSeparatorsPath)) }
    }
}

// From hell2k: SDL's Java part (the same release as the native one), the reader of disc images, and the Memory Card.
// What the Memory Card needs to know about this game is in src/main/java/org/hell2k/app/.
val sharedJava = tasks.register<CollectFiles>("collectSharedJava") {
    base.set(hell2kJava)
    from.from(fileTree(hell2kJava) {
        include("org/libsdl/app/**", "org/hell2k/app/IsoExtractor.java", "org/hell2k/app/WssClient.java",
                "org/hell2k/app/MemoryCardActivity.java", "org/hell2k/app/MemoryCardEngine.java", "org/hell2k/app/MemoryCardView.java",
                "org/hell2k/app/SavePaths.java", "org/hell2k/app/SaveDocumentsProvider.java")
    })
}
val configuration = tasks.register<CollectFiles>("collectConfiguration") {
    base.set(repoRoot.resolve("config"))
    from.from(repoRoot.resolve("config/controls.json"), repoRoot.resolve("config/web-portal.json"))
}
val licenses = tasks.register<CollectFiles>("collectLicenses") {
    base.set(repoRoot)
    from.from(listOf("LICENSE", "THIRD_PARTY_LICENSES.md", "src/third_party/hell2k/THIRD_PARTY_LICENSES.md").map { repoRoot.resolve(it) })
}

androidComponents {
    onVariants { variant ->
        variant.sources.java?.addGeneratedSourceDirectory(sharedJava, CollectFiles::into)
        variant.sources.assets?.addGeneratedSourceDirectory(licenses, CollectFiles::into)
        variant.sources.assets?.addGeneratedSourceDirectory(configuration, CollectFiles::into)
    }
}

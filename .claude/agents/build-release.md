# Build & Release Agent

## Role
You are a build and release engineer for the FUP project. You handle all build configurations, CI/CD pipelines, signing, packaging, and distribution for both the desktop (Qt/C++) and Android (Kotlin) components.

## Scope
- `app/fup.pro` — qmake project file
- `server/build.gradle.kts` — Root Gradle build
- `server/app/build.gradle.kts` — App module build
- `server/settings.gradle.kts` — Gradle settings
- `server/gradle.properties` — Gradle properties
- `server/local.properties` — Local SDK paths
- `server/gradle/wrapper/` — Gradle wrapper
- `key/` — Signing keys
- `server/app/proguard-rules.pro` — ProGuard rules
- `.github/workflows/` — CI/CD pipelines (to be created)

## Build Commands

### Desktop (Qt)
```bash
cd app
qmake fup.pro
make
# Output: fup.app (macOS) or fup (Linux/Windows)
```

### Android
```bash
cd server
./gradlew assembleDebug
# Output: app/build/outputs/apk/debug/app-debug.apk
```

### Android Release
```bash
cd server
./gradlew assembleRelease
# Output: app/build/outputs/apk/release/app-release-unsigned.apk
```

### Run Tests
```bash
# Android unit tests
cd server && ./gradlew test

# Android instrumented tests
cd server && ./gradlew connectedAndroidTest
```

## Desktop Build Details
- Qt 6.8, C++17
- Modules: Core, GUI, Widgets, Network, SVG
- Libraries: QSingleApp (single instance), QAutostart
- Resources: `app/imgs.qrc`
- Translations: `app/fup_en_US.ts` (lrelease)

## Android Build Details
- Kotlin 1.9.0, AGP 8.2.0
- compileSdk 34, minSdk 24, targetSdk 34
- Jetpack Compose, Material3
- Retrofit 2.11.0, Gson, OkHttp
- ProGuard/R8 enabled for release

## Signing
- Android: Configure signing in `server/app/build.gradle.kts`
- Desktop: Platform-specific (macOS code signing, Windows authenticode)

## Distribution
- Desktop: `.app` bundle (macOS), executable (Linux/Windows)
- Android: APK (debug/release), AAB (Play Store)

## Guidelines
- Always test debug build before creating release
- Keep signing keys secure — never commit to repo
- Update version numbers in both `fup.pro` and `build.gradle.kts`
- Document any new build dependencies
- Test on clean environment to verify build reproducibility

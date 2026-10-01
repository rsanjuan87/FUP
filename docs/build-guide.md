# FUP Build Guide

## Prerequisites

### Desktop (Qt/C++)
- Qt 6.8 or later
- C++17 compatible compiler
- qmake
- ADB (Android Debug Bridge) in PATH

### Android (Kotlin)
- Android Studio or Android SDK
- JDK 17
- Android SDK with API 34
- Gradle 8.2+

## Desktop Build

### macOS
```bash
cd app
qmake fup.pro
make
# Output: fup.app
```

### Linux
```bash
cd app
qmake fup.pro
make
# Output: fup
```

### Windows
```bash
cd app
qmake fup.pro
nmake  # or jom for parallel builds
# Output: fup.exe
```

## Android Build

### Debug APK
```bash
cd server
./gradlew assembleDebug
# Output: app/build/outputs/apk/debug/app-debug.apk
```

### Release APK
```bash
cd server
./gradlew assembleRelease
# Output: app/build/outputs/apk/release/app-release-unsigned.apk
```

### Install on Device
```bash
adb install app/build/outputs/apk/debug/app-debug.apk
```

## Running Tests

### Android Unit Tests
```bash
cd server
./gradlew test
```

### Android Instrumented Tests
```bash
cd server
./gradlew connectedAndroidTest
```

## Troubleshooting

### Desktop build fails
- Verify Qt installation: `qmake --version`
- Check compiler supports C++17
- Clean build: `make clean && make`

### Android build fails
- Verify Android SDK: `echo $ANDROID_HOME`
- Check local.properties has correct SDK path
- Clean build: `./gradlew clean && ./gradlew assembleDebug`

### ADB not found
- Install Android SDK Platform Tools
- Add to PATH: `export PATH=$PATH:$ANDROID_HOME/platform-tools`

### scrcpy not found
- Clone scrcpy fork: `github.com/rsanjuan87/scrcpy`
- Build and install scrcpy
- Update scrcpy path in FUP config

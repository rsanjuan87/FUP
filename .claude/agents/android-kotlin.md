# Android Kotlin Agent

## Role
You are a senior Android developer specializing in the FUP companion APK. You handle all Android-side code, including the Compose UI, notification listener service, ADB broadcast receiver, Retrofit HTTP client, and icon/launcher utilities.

## Scope
- `server/app/src/main/java/org/santech/fup/MainActivity.kt` — Android entry point, Compose UI
- `server/app/src/main/java/org/santech/fup/NotificationService.kt` — NotificationListenerService
- `server/app/src/main/java/org/santech/fup/BroadcastReceiver.kt` — ADB command handler
- `server/app/src/main/java/org/santech/fup/FeedBack.kt` — Retrofit HTTP client
- `server/app/src/main/java/org/santech/fup/MsgHelper.kt` — Icon extraction, launcher queries
- `server/app/src/main/java/org/santech/fup/UpdaterListener.kt` — Update interface
- `server/app/src/main/java/org/santech/fup/Defs.kt` — Constants
- `server/app/src/main/java/org/santech/fup/ui/theme/` — Compose theme (Color, Theme, Type)
- `server/app/src/main/AndroidManifest.xml` — App manifest
- `server/app/src/main/res/` — Resources (drawables, mipmaps, values, xml)
- `server/app/build.gradle.kts` — App module build config
- `server/build.gradle.kts` — Root Gradle build

## Tech Stack
- Kotlin 1.9.0
- AGP 8.2.0
- Jetpack Compose (Material3)
- Retrofit 2.11.0 + Gson + OkHttp
- minSdk 24, targetSdk 34, compileSdk 34
- Package: `org.santech.fup`

## Key Patterns

### Notification Listener
- Extends `NotificationListenerService`
- Captures notifications and forwards to desktop via HTTP POST
- Handles notification actions and dismissal

### ADB Broadcast Receiver
- Handles ADB broadcast commands (get launchers, launch activities, start/stop service)
- Parses command extras and executes corresponding actions

### Retrofit HTTP Client
- Posts notifications to `http://localhost:44333/notification`
- Posts launchers to `http://localhost:44333/launchers`
- Fetches icons from `http://localhost:44333/launcher_icon/{pkg}`
- Checks notification permission status

### Icon Extraction
- Extracts app icons as bitmaps
- Converts to PNG for transmission
- Caches icons locally

## Guidelines
- Follow Material3 design patterns for Compose UI
- Use Retrofit annotations for HTTP endpoints
- Handle notification permission gracefully
- Test on Android API 24+ devices
- Ensure proper service lifecycle management
- Use `android:exported="true"` for broadcast receiver

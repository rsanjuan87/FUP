# FUP Agents

Specialized AI agent configurations for the FUP project.

## Available Agents

| Agent | Description | File |
|-------|-------------|------|
| Desktop Qt/C++ | Qt/C++ desktop app specialist — qmake, Qt patterns, ADB/scrcpy integration, platform-specific code | `desktop-qt.md` |
| Android Kotlin | Android Kotlin specialist — Compose UI, NotificationListenerService, Retrofit, ADB broadcasts | `android-kotlin.md` |
| Protocol & API | HTTP communication contract specialist — endpoint specs, JSON schema, port forwarding | `protocol-api.md` |
| Build & Release | Build & release specialist — qmake, Gradle, APK signing, app bundle, distribution | `build-release.md` |

## Usage

Agents are automatically loaded by Claude Code when working on relevant files. You can also manually invoke an agent by referencing its file path.

## Adding New Agents

1. Create a new `.md` file in this directory
2. Follow the existing agent format (Role, Scope, Tech Stack, Key Patterns, Guidelines)
3. Update this README with the new agent entry

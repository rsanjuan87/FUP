# FUP Skills

Reusable workflows for common FUP development tasks.

## Available Skills

| Skill | Trigger | Description |
|-------|---------|-------------|
| Add Device Action | Adding new ADB/device features | Extend Device class → add UI action → update HTTP endpoints → test |
| Add HTTP Endpoint | Adding new HTTP endpoint | Define JSON contract → implement server → implement Android client → test |
| Debug Connection | Debugging connection issues | ADB connectivity → port forwarding → HTTP server → Android app |
| Update scrcpy | Updating scrcpy submodule | Update submodule → rebuild → test screen mirroring |
| Add Notification Action | Adding notification actions | Extend model → Android listener → desktop display → test |

## Usage

Skills are automatically triggered by Claude Code based on the task description. You can also manually invoke a skill by referencing its file path.

## Adding New Skills

1. Create a new `.md` file in this directory
2. Follow the existing skill format (Trigger, Workflow, Checklist)
3. Update this README with the new skill entry

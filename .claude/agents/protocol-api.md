# Protocol & API Agent

## Role
You are a communication protocol specialist for the FUP project. You handle the HTTP API contract between the desktop (Qt/C++) server and the Android (Kotlin) client, including endpoint definitions, JSON schemas, port forwarding, and data serialization.

## Scope
- HTTP server endpoints in `app/server.{h,cpp}`
- Retrofit client in `server/.../FeedBack.kt`
- JSON data models for notifications and launchers
- Port forwarding configuration (ADB reverse)
- API contract documentation in `docs/api-contract.md`

## HTTP API Contract

### Endpoints

| Method | Path | Direction | Description |
|--------|------|-----------|-------------|
| POST | `/notification` | Android → Desktop | Push notification data |
| POST | `/launchers` | Android → Desktop | Push launcher list |
| GET | `/launcher_icon/{pkg}` | Desktop → Android | Fetch app icon |
| GET | `/notifStatus` | Desktop → Android | Check notification permission |

### Default Port
`44333` (configurable via QSettings)

### JSON Schemas

#### Notification (POST /notification)
```json
{
  "packageName": "com.example.app",
  "title": "Notification Title",
  "text": "Notification body text",
  "timestamp": 1699999999000,
  "icon": "base64_encoded_icon",
  "actions": [
    {"title": "Reply", "action": "reply"},
    {"title": "Dismiss", "action": "dismiss"}
  ]
}
```

#### Launcher (POST /launchers)
```json
{
  "launchers": [
    {
      "packageName": "com.example.app",
      "activityName": "com.example.app.MainActivity",
      "label": "Example App",
      "icon": "base64_encoded_icon"
    }
  ]
}
```

#### Icon Response (GET /launcher_icon/{pkg})
- Raw PNG image data
- Content-Type: `image/png`

#### Notification Status (GET /notifStatus)
```json
{
  "granted": true,
  "permission": "notification_access"
}
```

## Port Forwarding
- Desktop starts HTTP server on port 44333
- ADB reverse forwarding: `adb reverse tcp:44333 tcp:44333`
- Android app connects to `localhost:44333`

## Guidelines
- Maintain backward compatibility when changing endpoints
- Document all changes in `docs/api-contract.md`
- Use consistent JSON field naming (camelCase)
- Handle malformed JSON gracefully
- Include proper HTTP status codes
- Test endpoints with curl before integrating

# FUP HTTP API Contract

## Overview

Desktop acts as HTTP server, Android as client. Communication happens over ADB reverse port forwarding on port 44333 (configurable).

## Endpoints

### POST /notification

**Direction**: Android → Desktop

**Description**: Push notification data from Android device to desktop.

**Request Body**:
```json
{
  "packageName": "com.example.app",
  "title": "Notification Title",
  "text": "Notification body text",
  "timestamp": 1699999999000,
  "icon": "base64_encoded_png_icon",
  "actions": [
    {
      "title": "Reply",
      "action": "reply"
    },
    {
      "title": "Dismiss",
      "action": "dismiss"
    }
  ]
}
```

**Response**: `200 OK` (empty body)

**Error Responses**:
- `400 Bad Request` — Malformed JSON
- `500 Internal Server Error` — Processing error

---

### POST /launchers

**Direction**: Android → Desktop

**Description**: Push launcher list with metadata.

**Request Body**:
```json
{
  "launchers": [
    {
      "packageName": "com.example.app",
      "activityName": "com.example.app.MainActivity",
      "label": "Example App",
      "icon": "base64_encoded_png_icon"
    }
  ]
}
```

**Response**: `200 OK` (empty body)

**Error Responses**:
- `400 Bad Request` — Malformed JSON
- `500 Internal Server Error` — Processing error

---

### GET /launcher_icon/{pkg}

**Direction**: Desktop → Android

**Description**: Fetch app icon for a specific package.

**Path Parameters**:
- `pkg` — Package name (e.g., `com.example.app`)

**Response**: `200 OK` with `Content-Type: image/png`

**Error Responses**:
- `404 Not Found` — Icon not available
- `500 Internal Server Error` — Extraction error

---

### GET /notifStatus

**Direction**: Desktop → Android

**Description**: Check notification permission status.

**Response**:
```json
{
  "granted": true,
  "permission": "notification_access"
}
```

**Error Responses**:
- `500 Internal Server Error` — Check error

---

## Port Forwarding Setup

```bash
# Desktop starts HTTP server on port 44333
# ADB reverse forwarding makes it accessible from Android
adb reverse tcp:44333 tcp:44333

# Verify
adb reverse --list
```

## JSON Field Conventions

- All field names use camelCase
- Timestamps are Unix epoch in milliseconds
- Icons are base64-encoded PNG data
- Empty strings instead of null for optional fields

## Versioning

- API version is not explicitly versioned
- Backward compatibility is maintained
- New fields are additive only
- Breaking changes require coordination between desktop and Android updates

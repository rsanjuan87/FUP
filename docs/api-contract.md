# FUP HTTP API Contract

## Overview

The desktop application is the HTTP server and the Android companion is the
client. The server listens on localhost only, on port `44333` by default
(configurable). Android reaches it through ADB reverse port forwarding; the
server is not exposed on the local network.

## Android-to-Desktop Endpoints

All POST requests require the `deviceId` header. The value must be an Android
device serial currently known to the desktop application. JSON requests use
UTF-8 and a normal HTTP `Content-Length` header.

### POST /notification

Push notification data from Android to the desktop.

**Request body**: JSON array.

```json
[
  {
    "status": "posted",
    "NID": "42",
    "MSG": "Notification body text",
    "PKGID": "com.example.app",
    "PKGNAME": "Example App",
    "category": "message",
    "chanel": "default",
    "icon": "icon.png",
    "end": "end"
  }
]
```

**Response**: `200 OK` with body `received`.

**Errors**:
- `400 Bad Request` — Malformed JSON body.
- `404 Not Found` — Unknown device.

### POST /launchers

Push the launcher list and notification permission status.

**Headers**:
- `notifStatus` — `true` or `false`.

**Request body**: JSON array.

```json
[
  {
    "LAUNCHER_PKG": "com.example.app",
    "LAUNCHER_ACTY": "com.example.app.MainActivity",
    "LAUNCHER_LABEL": "Example App"
  }
]
```

**Response**: `200 OK` with body `received`.

**Errors**:
- `400 Bad Request` — Malformed JSON body.
- `404 Not Found` — Unknown device.

### POST /launcher-icon

Upload a launcher icon. The desktop returns `204 No Content` when an icon with
the declared size is already cached, otherwise it stores the uploaded icon.

**Headers**:
- `pkgId` — Package name, for example `com.example.app`.
- `originalSize` — Decoded icon size in bytes.

**Request body**: Base64-encoded PNG bytes.

**Responses**:
- `200 OK` with body `received` — Icon uploaded.
- `204 No Content` — Matching icon already cached.

**Errors**:
- `400 Bad Request` — Invalid icon headers or malformed base64 body.
- `404 Not Found` — Unknown device.

### POST /notifStatus

Report Android notification permission status to the desktop.

**Request body**: JSON object.

```json
{
  "notifStatus": "true"
}
```

**Response**: `200 OK` with body `received`.

**Errors**:
- `400 Bad Request` — Malformed JSON body.
- `404 Not Found` — Unknown device.

## Desktop Routes

`GET /` and `GET /about` return a plain-text `200 OK` response. `OPTIONS`
requests return `204 No Content`. These routes are intended for diagnostics;
the Android client uses the POST endpoints above.

## Port Forwarding Setup

```bash
# Desktop listens on localhost:44333.
# ADB reverse forwarding exposes that listener to Android's localhost.
adb reverse tcp:44333 tcp:44333

# Verify
adb reverse --list
```

## Protocol Limits and Errors

- Request headers are limited to 64 KiB.
- Request bodies are limited to 16 MiB.
- An incomplete request times out after 10 seconds.
- The server closes the connection after one response.
- `400 Bad Request` is returned for malformed request syntax, JSON, or bodies.
- `404 Not Found` is returned for unknown routes and devices.
- `405 Method Not Allowed` is returned for unsupported methods.
- `413 Payload Too Large` is returned for oversized requests.

## JSON Field Conventions

- Field names use camelCase only where defined by the existing Android payload;
  launcher and notification payloads retain their existing uppercase fields.
- Timestamps are Unix epoch milliseconds when present.
- Launcher icons are base64-encoded PNG data.
- Empty strings are used instead of null for optional fields.

## Versioning

- The API is not explicitly versioned.
- New fields should be additive.
- Breaking changes require coordination between desktop and Android updates.

# Skill: Debug Connection Issues

## Trigger
When experiencing device connection problems, ADB issues, or HTTP communication failures.

## Diagnostic Flow

### Step 1: Check ADB Connectivity
```bash
# Verify ADB is installed and accessible
adb version

# List connected devices
adb devices

# Check device state
adb get-state
```

**Possible issues:**
- ADB not in PATH → Update config in `app/config.cpp`
- Device not authorized → Accept USB debugging on device
- Device offline → Restart ADB server: `adb kill-server && adb start-server`

### Step 2: Check Port Forwarding
```bash
# Verify reverse port forwarding
adb reverse --list

# Should show: tcp:44333 tcp:44333

# If missing, add it:
adb reverse tcp:44333 tcp:44333
```

### Step 3: Check HTTP Server
```bash
# Verify server is running
lsof -i :44333

# Test endpoint
curl http://localhost:44333/notifStatus
```

**Possible issues:**
- Server not running → Check `app/server.cpp` for errors
- Port conflict → Change port in QSettings
- Firewall blocking → Add exception for port 44333

### Step 4: Check Android App
```bash
# Verify app is installed
adb shell pm list packages | grep org.santech.fup

# Check notification access
adb shell settings get secure enabled_notification_listeners

# View app logs
adb logcat -s FUP:D
```

### Step 5: Check scrcpy
```bash
# Verify scrcpy is accessible
scrcpy --version

# Test scrcpy connection
scrcpy --serial=<device_serial>
```

## Common Fixes

| Issue | Solution |
|-------|----------|
| Device not detected | Check USB cable, enable USB debugging |
| ADB unauthorized | Accept RSA key on device |
| Port forwarding lost | Re-run `adb reverse tcp:44333 tcp:44333` |
| Server not starting | Check QSettings for correct port |
| Notifications not appearing | Grant notification access in Android settings |
| scrcpy fails | Verify scrcpy path in config, check device support |

## Logging
- Desktop: `qDebug()` output in `app/Device.cpp`, `app/server.cpp`
- Android: `Log.d("FUP", "message")` in Kotlin files
- ADB: `adb logcat` for device-side logs

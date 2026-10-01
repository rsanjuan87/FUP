# Skill: Add New Device Action

## Trigger
When adding a new ADB command, device action, or scrcpy feature to the desktop app.

## Workflow

### 1. Extend Device Class
File: `app/Device.h` / `app/Device.cpp`

```cpp
// In Device.h
public:
    void newAction(const QString &param);

// In Device.cpp
void Device::newAction(const QString &param) {
    if (nulled()) {
        throw DeviceDisconectedException();
    }
    QProcess *adb = new QProcess();
    adb->start(adbPath, {"shell", "new_command", param});
    connect(adb, QOverload<int>::of(&QProcess::finished), [=]() {
        // handle result
        adb->deleteLater();
    });
}
```

### 2. Add UI Action in MainWindow
File: `app/mainwindow.h` / `app/mainwindow.cpp` / `app/mainwindow.ui`

- Add QAction or QPushButton in the UI file
- Connect to a new slot in MainWindow
- Call the new Device method

### 3. Update HTTP Endpoints (if needed)
File: `app/server.h` / `app/server.cpp`

- Add new endpoint if Android app needs to trigger this action
- Update Android FeedBack.kt to call the new endpoint

### 4. Test
- Build desktop: `cd app && qmake fup.pro && make`
- Test on all supported platforms (macOS, Windows, Linux)
- Verify ADB command works on connected device

## Checklist
- [ ] Device class extended with new method
- [ ] UI action added and connected
- [ ] HTTP endpoint updated (if applicable)
- [ ] Android client updated (if applicable)
- [ ] Tested on device
- [ ] Documentation updated

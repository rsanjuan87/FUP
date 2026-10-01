# Skill: Add Notification Action

## Trigger
When adding new notification actions (reply, dismiss, etc.) or modifying notification behavior.

## Workflow

### 1. Update Notification Model
File: `app/notificationhelper.h` / `app/notificationhelper.cpp`

```cpp
// Add new action type
enum class NotificationAction {
    Reply,
    Dismiss,
    Archive,  // new
    MarkAsRead  // new
};
```

### 2. Update Android Notification Service
File: `server/app/src/main/java/org/santech/fup/NotificationService.kt`

```kotlin
// Handle new action in onNotificationPosted
when (action) {
    "reply" -> handleReply(notification)
    "dismiss" -> handleDismiss(notification)
    "archive" -> handleArchive(notification)  // new
    "mark_as_read" -> handleMarkAsRead(notification)  // new
}
```

### 3. Update HTTP Payload
File: `server/app/src/main/java/org/santech/fup/FeedBack.kt`

```kotlin
// Add action to notification data
data class NotificationData(
    val packageName: String,
    val title: String,
    val text: String,
    val actions: List<NotificationAction>
)

data class NotificationAction(
    val title: String,
    val action: String  // "reply", "dismiss", "archive", etc.
)
```

### 4. Update Desktop Display
File: `app/notificationhelper.cpp`

```cpp
// Handle new action in notification display
void NotificationHelper::onActionTriggered(const QString &action) {
    if (action == "archive") {
        // handle archive
    } else if (action == "mark_as_read") {
        // handle mark as read
    }
}
```

### 5. Test
- Build desktop: `cd app && qmake fup.pro && make`
- Build Android: `cd server && ./gradlew assembleDebug`
- Send test notification from Android
- Verify action appears on desktop
- Verify action triggers correct behavior on device

## Checklist
- [ ] Notification model updated
- [ ] Android service handles new action
- [ ] HTTP payload includes new action
- [ ] Desktop displays new action
- [ ] Action triggers correct behavior
- [ ] Tested end-to-end

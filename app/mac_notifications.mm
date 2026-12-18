#include "mac_notifications.h"
#include "mac_notifier_apps.h"

#ifdef Q_OS_MAC

#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>
#import <AppKit/AppKit.h>

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPixmap>
#include <QMetaObject>
#include <QPointer>
#include <QStandardPaths>
#include <QStringList>
#include <QUuid>
#include <vector>

namespace {

constexpr int kMaxActions = 4;
constexpr int kMaxCategories = 32;

QString cleanText(const QString &text, int maxLength)
{
    QString out;
    out.reserve(qMin(text.size(), maxLength));
    for (const QChar c : text) {
        if (c.category() == QChar::Other_Control && c != QLatin1Char('\n') && c != QLatin1Char('\t'))
            continue;
        out.append(c);
        if (out.size() >= maxLength)
            break;
    }
    out.replace(QLatin1Char('\t'), QLatin1Char(' '));
    out.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return out.trimmed();
}

NSString *toNSString(const QString &value)
{
    return [NSString stringWithUTF8String:value.toUtf8().constData()];
}

QString fromNSString(NSString *value)
{
    if (value == nil)
        return QString();
    return QString::fromUtf8([value UTF8String]);
}

struct PendingPost {
    QString identity;
    QString title;
    QString subtitle;
    QString body;
    QString threadId;
    QString iconPath;
    QList<MacNotifications::Action> actions;
    bool silent = false;
};

} // namespace

struct MacNotifications::Private {
    MacNotifications *q = nullptr;
    id<UNUserNotificationCenterDelegate> delegate = nil;
    NSMutableDictionary *categories = nil; // categoryId -> UNNotificationCategory
    NSMutableArray *categoryOrder = nil;   // categoryId strings, oldest first
    Permission permission = Permission::NotDetermined;
    bool soundAllowed = false;
    bool soundEnabled = true;
    std::vector<PendingPost> pending;
    std::vector<std::function<void(bool)>> authorizationCallbacks;
    bool requesting = false;
    MacNotifierApps *apps = nullptr;
};

@class FupNotificationDelegate;

@interface FupNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@property (nonatomic, assign) MacNotifications *owner;
@end

@implementation FupNotificationDelegate

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler
{
    Q_UNUSED(center)
    const bool silent = [notification.request.content.userInfo[@"fupSilent"] boolValue];
    if (@available(macOS 11.0, *)) {
        // Silent Android status notifications still appear in Notification Center, but never
        // create a banner or sound. Ordinary notifications keep banner + list presentation.
        completionHandler(silent ? UNNotificationPresentationOptionList
                                 : (UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList));
    } else {
        completionHandler(silent ? UNNotificationPresentationOptionNone : UNNotificationPresentationOptionAlert);
    }
}

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
didReceiveNotificationResponse:(UNNotificationResponse *)response
         withCompletionHandler:(void (^)(void))completionHandler
{
    Q_UNUSED(center)
    MacNotifications *owner = self.owner;
    NSString *identity = response.notification.request.identifier;
    NSString *actionId = response.actionIdentifier;
    const QString id = fromNSString(identity);
    if (owner == nullptr) {
        completionHandler();
        return;
    }
    if ([actionId isEqualToString:UNNotificationDismissActionIdentifier]) {
        emit owner->dismissed(id);
    } else if ([actionId isEqualToString:UNNotificationDefaultActionIdentifier]) {
        emit owner->activated(id);
    } else if ([actionId hasPrefix:@"act:"]) {
        const int index = [[actionId substringFromIndex:4] intValue];
        QString reply;
        if ([response isKindOfClass:[UNTextInputNotificationResponse class]]) {
            UNTextInputNotificationResponse *text = (UNTextInputNotificationResponse *)response;
            reply = fromNSString(text.userText);
        }
        emit owner->actionReceived(id, index, reply);
    }
    completionHandler();
}

@end

MacNotifications::MacNotifications(QObject *parent) : QObject(parent), d(new Private)
{
    d->q = this;
    if (!isSupported())
        return;
    d->categories = [[NSMutableDictionary alloc] init];
    d->categoryOrder = [[NSMutableArray alloc] init];
    auto *delegate = [[FupNotificationDelegate alloc] init];
    delegate.owner = this;
    d->delegate = delegate;
    [UNUserNotificationCenter currentNotificationCenter].delegate = delegate;

    d->apps = new MacNotifierApps(this);
    d->apps->setFupBundleId(fromNSString([[NSBundle mainBundle] bundleIdentifier]));
    connect(d->apps, &MacNotifierApps::fallback, this,
            [this](const MacNotifierApps::Origin &origin, const MacNotifierApps::Message &m) {
        postDirect(m.identity, m.title, m.subtitle, m.body, m.threadId, 0, origin.iconFile, m.actions, m.silent);
    });

    // Read the OS state immediately. This distinguishes NotDetermined (prompt is allowed)
    // from Authorized and Denied (do not prompt again).
    refreshPermission();
}

MacNotifications::~MacNotifications()
{
    if (d != nullptr) {
        if (d->delegate != nil) {
            [UNUserNotificationCenter currentNotificationCenter].delegate = nil;
            [d->delegate release];
            d->delegate = nil;
        }
        [d->categories release];
        [d->categoryOrder release];
        delete d;
        d = nullptr;
    }
}

bool MacNotifications::isSupported()
{
    if (@available(macOS 10.14, *))
        return true;
    return false;
}

MacNotifications::Permission MacNotifications::permission() const
{
    return d != nullptr ? d->permission : Permission::Denied;
}

bool MacNotifications::soundAllowed() const
{
    return d != nullptr && d->soundAllowed;
}

void MacNotifications::setSoundEnabled(bool enabled)
{
    if (d != nullptr)
        d->soundEnabled = enabled;
}

void MacNotifications::refreshPermission(std::function<void(Permission)> callback)
{
    if (!isSupported()) {
        d->permission = Permission::Denied;
        if (callback)
            callback(Permission::Denied);
        return;
    }

    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
    [center getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings *settings) {
        UNAuthorizationStatus status = settings.authorizationStatus;
        Permission value = Permission::Denied;
        if (status == UNAuthorizationStatusAuthorized
            || status == UNAuthorizationStatusProvisional)
            value = Permission::Allowed;
        else if (status == UNAuthorizationStatusNotDetermined)
            value = Permission::NotDetermined;
        d->permission = value;
        d->soundAllowed = settings.soundSetting == UNNotificationSettingEnabled;

        QPointer<MacNotifications> owner(d->q);
        QMetaObject::invokeMethod(d->q, [owner, value, callback]() {
            if (owner.isNull())
                return;
            emit owner->permissionChanged(value == Permission::Allowed);
            if (callback)
                callback(value);
        }, Qt::QueuedConnection);
    }];
}

void MacNotifications::requestAuthorization(std::function<void(bool)> callback)
{
    if (!isSupported()) {
        if (callback)
            callback(false);
        return;
    }
    if (callback)
        d->authorizationCallbacks.push_back(callback);
    if (d->requesting)
        return;
    if (d->permission == Permission::Allowed) {
        const std::vector<std::function<void(bool)>> callbacks = d->authorizationCallbacks;
        d->authorizationCallbacks.clear();
        QMetaObject::invokeMethod(d->q, [this, callbacks]() {
            for (const auto &done : callbacks) {
                if (done)
                    done(true);
            }
        }, Qt::QueuedConnection);
        return;
    }
    if (d->permission == Permission::Denied) {
        if (callback)
            callback(false);
        emit permissionChanged(false);
        return;
    }

    d->requesting = true;
    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
    [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
                          completionHandler:^(BOOL granted, NSError *error) {
        const bool ok = granted == YES;
        d->permission = ok ? Permission::Allowed : Permission::Denied;
        d->requesting = false;
        if (error != nil)
            qWarning("macOS notification authorization failed: %s", [[error localizedDescription] UTF8String]);

        const std::vector<PendingPost> queuedPosts = d->pending;
        d->pending.clear();
        for (const PendingPost &post : queuedPosts) {
            QPointer<MacNotifications> owner(d->q);
            QMetaObject::invokeMethod(d->q, [owner, post, ok]() {
                if (owner.isNull())
                    return;
                if (ok) {
                    owner->postImpl(post.identity, post.title, post.subtitle, post.body, post.threadId,
                                    post.iconPath, post.actions, post.silent);
                } else {
                    emit owner->deliveryFailed(post.identity);
                }
            }, Qt::QueuedConnection);
        }

        const std::vector<std::function<void(bool)>> callbacks = d->authorizationCallbacks;
        d->authorizationCallbacks.clear();
        QPointer<MacNotifications> owner(d->q);
        QMetaObject::invokeMethod(d->q, [owner, callbacks, ok]() {
            if (owner.isNull())
                return;
            emit owner->permissionChanged(ok);
            for (const auto &done : callbacks) {
                if (done)
                    done(ok);
            }
        }, Qt::QueuedConnection);
    }];
}

void MacNotifications::post(const QString &identity, const QString &title, const QString &subtitle,
                            const QString &body, const QString &threadId, qint64 postTimeMs,
                            const QString &iconPath, const QList<MacNotifications::Action> &actions,
                            bool silent, const Origin &origin)
{
    if (!isSupported())
        return;
    if (origin.isValid() && d->apps != nullptr) {
        MacNotifierApps::Message message;
        message.identity = identity;
        message.title = cleanText(title, 120);
        message.subtitle = cleanText(subtitle, 120);
        message.body = cleanText(body, 500);
        message.threadId = threadId;
        message.silent = silent;
        message.sound = d->soundEnabled;
        for (const Action &a : actions) {
            if (message.actions.size() >= kMaxActions)
                break;
            Action copy = a;
            copy.title = cleanText(a.title.isEmpty() ? QStringLiteral("OK") : a.title, 24);
            message.actions.append(copy);
        }
        MacNotifierApps::Origin from;
        from.deviceId = origin.deviceId;
        from.pkgId = origin.pkgId;
        from.label = origin.label;
        from.iconFile = origin.iconFile;
        if (d->apps->post(from, message))
            return;
    }
    postDirect(identity, title, subtitle, body, threadId, postTimeMs, iconPath, actions, silent);
}

void MacNotifications::setNotifierGeneration(int generation)
{
    if (d != nullptr && d->apps != nullptr)
        d->apps->setGeneration(generation);
}

void MacNotifications::resetNotifierApps(int newGeneration)
{
    if (d == nullptr || d->apps == nullptr)
        return;
    d->apps->setGeneration(newGeneration);
    d->apps->removeAll();
}

void MacNotifications::drainNotifierInbox()
{
    if (d == nullptr || d->apps == nullptr)
        return;
    const QList<MacNotifierApps::Response> responses = d->apps->takeResponses();
    for (const MacNotifierApps::Response &r : responses) {
        if (r.kind == QLatin1String("tap"))
            emit appActivated(r.deviceId, r.pkgId, r.identity);
        else if (r.kind == QLatin1String("denied"))
            emit notifierDenied(r.label, r.bundleId);
        else if (r.kind == QLatin1String("dismiss"))
            emit dismissed(r.identity);
        else if (r.kind == QLatin1String("act"))
            emit actionReceived(r.identity, r.index, r.reply);
    }
}

void MacNotifications::postDirect(const QString &identity, const QString &title, const QString &subtitle,
                                  const QString &body, const QString &threadId, qint64 postTimeMs,
                                  const QString &iconPath, const QList<MacNotifications::Action> &actions,
                                  bool silent)
{
    Q_UNUSED(postTimeMs)
    if (d->permission == Permission::Allowed) {
        postImpl(identity, title, subtitle, body, threadId, iconPath, actions, silent);
        return;
    }

    PendingPost pending;
    pending.identity = identity;
    pending.title = title;
    pending.subtitle = subtitle;
    pending.body = body;
    pending.threadId = threadId;
    pending.iconPath = iconPath;
    pending.actions = actions;
    pending.silent = silent;

    refreshPermission([this, pending](Permission value) {
        if (value == Permission::Allowed) {
            postImpl(pending.identity, pending.title, pending.subtitle, pending.body,
                     pending.threadId, pending.iconPath, pending.actions, pending.silent);
        } else if (value == Permission::NotDetermined) {
            d->pending.push_back(pending);
            requestAuthorization();
        } else {
            emit deliveryFailed(pending.identity);
        }
    });
}

static NSString *registerCategory(NSMutableDictionary *categories, NSMutableArray *categoryOrder,
                                  const QList<MacNotifications::Action> &actions);

void MacNotifications::postImpl(const QString &identity, const QString &title,
                                const QString &subtitle, const QString &body,
                                const QString &threadId, const QString &iconPath,
                                const QList<MacNotifications::Action> &actions, bool silent) const
{
    @autoreleasepool {
        UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
        UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
        content.title = toNSString(cleanText(title, 120));
        content.subtitle = toNSString(cleanText(subtitle, 120));
        content.body = toNSString(cleanText(body, 500));
        content.threadIdentifier = toNSString(threadId);
        content.userInfo = @{ @"fupSilent": @(silent) };
        // The user's default notification sound. Silent Android notifications never make one.
        if (!silent && d->soundEnabled)
            content.sound = [UNNotificationSound defaultSound];
        if (@available(macOS 12.0, *))
            content.interruptionLevel = silent ? UNNotificationInterruptionLevelPassive
                                               : UNNotificationInterruptionLevelActive;

        NSString *categoryId = registerCategory(d->categories, d->categoryOrder, actions);
        if (categoryId != nil)
            content.categoryIdentifier = categoryId;

        if (!iconPath.isEmpty() && QFileInfo::exists(iconPath)) {
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                                + QStringLiteral("/fup_notif_icons");
            QDir().mkpath(dir);
            const QString dest = dir + QLatin1Char('/')
                                 + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".png");
            if (QFile::copy(iconPath, dest)) {
                NSURL *url = [NSURL fileURLWithPath:toNSString(dest)];
                NSError *error = nil;
                UNNotificationAttachment *attachment =
                    [UNNotificationAttachment attachmentWithIdentifier:@"icon" URL:url options:nil error:&error];
                if (attachment != nil) {
                    content.attachments = @[attachment];
                }
                // The system moves the attachment once delivered; if creation failed remove the copy.
                if (attachment == nil)
                    QFile::remove(dest);
            }
        } else if (!iconPath.isEmpty() && iconPath.startsWith(QLatin1String(":/"))) {
            // Resource icon: materialize it once per notification.
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                                + QStringLiteral("/fup_notif_icons");
            QDir().mkpath(dir);
            const QString dest = dir + QLatin1Char('/')
                                 + QUuid::createUuid().toString(QUuid::WithoutBraces) + QStringLiteral(".png");
            QPixmap pm(iconPath);
            if (!pm.isNull() && pm.save(dest, "PNG")) {
                NSURL *url = [NSURL fileURLWithPath:toNSString(dest)];
                NSError *error = nil;
                UNNotificationAttachment *attachment =
                    [UNNotificationAttachment attachmentWithIdentifier:@"icon" URL:url options:nil error:&error];
                if (attachment != nil)
                    content.attachments = @[attachment];
                else
                    QFile::remove(dest);
            }
        }

        UNNotificationRequest *request =
            [UNNotificationRequest requestWithIdentifier:toNSString(identity) content:content trigger:nil];
        QPointer<MacNotifications> owner(d->q);
        const QString failedIdentity = identity;
        [center addNotificationRequest:request withCompletionHandler:^(NSError *error) {
            if (error == nil)
                return;
            qWarning("native notification failed: %s", [[error localizedDescription] UTF8String]);
            if (owner.isNull())
                return;
            QMetaObject::invokeMethod(owner.data(), [owner, failedIdentity]() {
                if (!owner.isNull())
                    emit owner->deliveryFailed(failedIdentity);
            }, Qt::QueuedConnection);
        }];
        [content release];
    }
}

static NSString *registerCategory(NSMutableDictionary *categories, NSMutableArray *categoryOrder,
                                  const QList<MacNotifications::Action> &allActions)
{
    if (allActions.isEmpty())
        return nil;
    QList<MacNotifications::Action> actions;
    for (const MacNotifications::Action &a : allActions) {
        if (actions.size() >= kMaxActions)
            break;
        actions.append(a);
    }
    if (actions.isEmpty())
        return nil;

    QStringList parts;
    for (const MacNotifications::Action &a : actions)
        parts << QStringLiteral("%1:%2").arg(a.hasReply ? 1 : 0).arg(a.title);
    const QString signature = parts.join(QLatin1Char('|'));
    const QString id = QStringLiteral("fup.act.")
                        + QString::fromLatin1(QCryptographicHash::hash(signature.toUtf8(),
                                                                        QCryptographicHash::Sha1)
                                                  .toHex()
                                                  .left(12));
    NSString *nsId = toNSString(id);
    if ([categories objectForKey:nsId] != nil)
        return nsId;

    NSMutableArray *nsActions = [NSMutableArray array];
    for (const MacNotifications::Action &a : actions) {
        NSString *actionId = toNSString(QStringLiteral("act:%1").arg(a.index));
        const QString title = cleanText(a.title.isEmpty() ? QStringLiteral("OK") : a.title, 24);
        if (a.hasReply) {
            UNTextInputNotificationAction *replyAction =
                [UNTextInputNotificationAction actionWithIdentifier:actionId
                                                              title:toNSString(title)
                                                            options:UNNotificationActionOptionNone
                                               textInputButtonTitle:@"Send"
                                               textInputPlaceholder:@"Write a reply"];
            [nsActions addObject:replyAction];
        } else {
            UNNotificationAction *plain =
                [UNNotificationAction actionWithIdentifier:actionId
                                                     title:toNSString(title)
                                                   options:UNNotificationActionOptionNone];
            [nsActions addObject:plain];
        }
    }
    UNNotificationCategory *category =
        [UNNotificationCategory categoryWithIdentifier:nsId
                                              actions:nsActions
                                    intentIdentifiers:@[]
                              options:UNNotificationCategoryOptionCustomDismissAction];
    [categories setObject:category forKey:nsId];
    [categoryOrder addObject:nsId];
    while ([categoryOrder count] > kMaxCategories) {
        NSString *old = [categoryOrder objectAtIndex:0];
        [categories removeObjectForKey:old];
        [categoryOrder removeObjectAtIndex:0];
    }
    NSMutableSet *all = [NSMutableSet set];
    for (NSUInteger i = 0; i < [categoryOrder count]; ++i) {
        NSString *key = [categoryOrder objectAtIndex:i];
        UNNotificationCategory *cat = [categories objectForKey:key];
        if (cat != nil)
            [all addObject:cat];
    }
    [[UNUserNotificationCenter currentNotificationCenter] setNotificationCategories:all];
    return nsId;
}

void MacNotifications::remove(const QString &identity)
{
    if (!isSupported())
        return;
    if (d->apps != nullptr && d->apps->owns(identity)) {
        d->apps->remove(identity);
        return;
    }
    NSString *nsIdentity = toNSString(identity);
    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
    [center removeDeliveredNotificationsWithIdentifiers:@[nsIdentity]];
    [center removePendingNotificationRequestsWithIdentifiers:@[nsIdentity]];
}

#else

struct MacNotifications::Private {};

MacNotifications::MacNotifications(QObject *parent) : QObject(parent) {}
MacNotifications::~MacNotifications() = default;
bool MacNotifications::isSupported() { return false; }
MacNotifications::Permission MacNotifications::permission() const { return Permission::Denied; }
void MacNotifications::requestAuthorization(std::function<void(bool)> callback)
{
    if (callback)
        callback(false);
}
void MacNotifications::post(const QString &, const QString &, const QString &, const QString &,
                            const QString &, qint64, const QString &, const QList<MacNotifications::Action> &, bool,
                            const Origin &)
{
}
void MacNotifications::remove(const QString &) {}
void MacNotifications::drainNotifierInbox() {}
void MacNotifications::setNotifierGeneration(int) {}
bool MacNotifications::soundAllowed() const { return false; }
void MacNotifications::setSoundEnabled(bool) {}
void MacNotifications::resetNotifierApps(int) {}

#endif

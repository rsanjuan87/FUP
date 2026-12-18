// FUP notifier: tiny helper that posts the notifications of ONE phone app.
//
// macOS always shows the icon of the process that posts a notification. FUP copies this binary
// into one bundle per phone app (with that app's icon and name), so the banner carries the icon
// of the app that raised it on the phone.
//
// It is not FUP: no Qt, no ports, no network, no settings. FUP hands it work through files:
//   spool dir (Info.plist FUPSpoolDir)  FUP -> helper   {"op":"post"|"remove", ...}
//   inbox dir (Info.plist FUPInboxDir)  helper -> FUP   {"kind":"tap"|"dismiss"|"act", ...}
// and wakes FUP by running the FUP executable with "fup://notify". That is a second launch of FUP
// for the single-instance layer: it forwards the message to the running FUP and exits, it never
// starts a second FUP while one is running.
//
// The helper lives only as long as it has work: it exits shortly after the last request, and the
// system starts it again when the user clicks one of its notifications.

#import <Cocoa/Cocoa.h>
#import <UserNotifications/UserNotifications.h>
#import <CommonCrypto/CommonDigest.h>

static const NSTimeInterval kLinger = 1.5;        // idle time before exiting
static const NSTimeInterval kFirstLinger = 4.0;   // after launch: a click response may still arrive
static const NSTimeInterval kMaxRequestAge = 300; // older requests are stale and dropped
static const NSUInteger kMaxFileBytes = 64 * 1024;
static const NSUInteger kMaxActions = 4;
static const NSUInteger kMaxCategories = 32;

@interface FupNotifier : NSObject <NSApplicationDelegate, UNUserNotificationCenterDelegate>
@property (nonatomic, copy) NSString *spoolDir;
@property (nonatomic, copy) NSString *inboxDir;
@property (nonatomic, copy) NSString *fupExecutable;
@property (nonatomic, copy) NSString *fupBundleId;
@property (nonatomic, strong) NSDate *deadline;
@property (nonatomic, assign) BOOL authChecked;
@property (nonatomic, assign) BOOL authorized;
@property (nonatomic, assign) BOOL deniedReported;
@end

static NSString *StringValue(id value, NSUInteger maxLength)
{
    if (![value isKindOfClass:[NSString class]])
        return @"";
    NSString *s = value;
    return s.length > maxLength ? [s substringToIndex:maxLength] : s;
}

static NSString *CategoryIdFor(NSArray *actions)
{
    NSMutableArray *parts = [NSMutableArray array];
    for (NSDictionary *a in actions)
        [parts addObject:[NSString stringWithFormat:@"%d:%@", [a[@"reply"] boolValue] ? 1 : 0, a[@"title"]]];
    NSData *data = [[parts componentsJoinedByString:@"|"] dataUsingEncoding:NSUTF8StringEncoding];
    unsigned char digest[CC_SHA1_DIGEST_LENGTH];
    CC_SHA1(data.bytes, (CC_LONG)data.length, digest);
    NSMutableString *hex = [NSMutableString string];
    for (int i = 0; i < 6; ++i)
        [hex appendFormat:@"%02x", digest[i]];
    return [@"fup.act." stringByAppendingString:hex];
}

@implementation FupNotifier

- (void)touch:(NSTimeInterval)seconds
{
    // Completion handlers run on system queues; the deadline is only touched on the main one.
    NSDate *candidate = [NSDate dateWithTimeIntervalSinceNow:seconds];
    dispatch_async(dispatch_get_main_queue(), ^{
        if (self.deadline == nil || [candidate compare:self.deadline] == NSOrderedDescending)
            self.deadline = candidate;
    });
}

- (void)applicationDidFinishLaunching:(NSNotification *)note
{
    NSDictionary *info = [[NSBundle mainBundle] infoDictionary];
    self.spoolDir = info[@"FUPSpoolDir"];
    self.inboxDir = info[@"FUPInboxDir"];
    self.fupExecutable = info[@"FUPExecutable"];
    self.fupBundleId = info[@"FUPAppBundleId"];
    [self touch:kFirstLinger];

    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
    [center getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings *settings) {
        if (settings.authorizationStatus == UNAuthorizationStatusNotDetermined) {
            // The user answers this once per app (System Settings > Notifications lists it by name).
            [center requestAuthorizationWithOptions:(UNAuthorizationOptionAlert | UNAuthorizationOptionSound)
                                  completionHandler:^(BOOL granted, NSError *error) {
                self.authorized = granted;
                self.authChecked = YES;
                [self touch:kLinger];
            }];
            [self touch:60]; // wait for the answer to the prompt
            return;
        }
        self.authorized = settings.authorizationStatus == UNAuthorizationStatusAuthorized
                          || settings.authorizationStatus == UNAuthorizationStatusProvisional;
        self.authChecked = YES;
    }];

    [NSTimer scheduledTimerWithTimeInterval:0.3 target:self selector:@selector(tick:) userInfo:nil repeats:YES];
}

- (void)tick:(NSTimer *)timer
{
    if (self.authChecked)
        [self processSpool];
    if ([self.deadline timeIntervalSinceNow] <= 0)
        exit(0);
}

- (BOOL)applicationShouldHandleReopen:(NSApplication *)sender hasVisibleWindows:(BOOL)flag
{
    [self touch:kLinger]; // woken again by `open`: the spool is rescanned by the timer
    return NO;
}

#pragma mark - FUP -> helper

- (void)processSpool
{
    if (self.spoolDir.length == 0)
        return;
    NSFileManager *fm = [NSFileManager defaultManager];
    NSArray *names = [[fm contentsOfDirectoryAtPath:self.spoolDir error:nil]
                      sortedArrayUsingSelector:@selector(compare:)];
    for (NSString *name in names) {
        if (![name hasSuffix:@".json"])
            continue;
        NSString *path = [self.spoolDir stringByAppendingPathComponent:name];
        NSDictionary *attrs = [fm attributesOfItemAtPath:path error:nil];
        // Only plain files owned by the current user.
        if (![attrs[NSFileType] isEqual:NSFileTypeRegular]
            || [attrs[NSFileOwnerAccountID] unsignedIntValue] != getuid()) {
            [fm removeItemAtPath:path error:nil];
            continue;
        }
        NSData *data = [attrs fileSize] <= kMaxFileBytes ? [NSData dataWithContentsOfFile:path] : nil;
        const NSTimeInterval age = -[attrs[NSFileModificationDate] timeIntervalSinceNow];
        [fm removeItemAtPath:path error:nil];
        if (data == nil || age > kMaxRequestAge)
            continue;
        id json = [NSJSONSerialization JSONObjectWithData:data options:0 error:nil];
        if (![json isKindOfClass:[NSDictionary class]])
            continue;
        [self touch:kLinger];
        NSString *op = json[@"op"];
        if ([op isEqual:@"post"])
            [self post:json];
        else if ([op isEqual:@"remove"])
            [self removeIdentity:StringValue(json[@"id"], 512)];
    }
}

- (void)removeIdentity:(NSString *)identity
{
    if (identity.length == 0)
        return;
    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
    [center removeDeliveredNotificationsWithIdentifiers:@[identity]];
    [center removePendingNotificationRequestsWithIdentifiers:@[identity]];
}

- (void)post:(NSDictionary *)req
{
    if (!self.authorized) {
        NSLog(@"fup notifier: notifications not allowed for this app, dropping");
        // Tell FUP once, so the user can turn the permission back on (FUP shows how).
        if (!self.deniedReported) {
            self.deniedReported = YES;
            NSBundle *bundle = [NSBundle mainBundle];
            NSString *label = [bundle objectForInfoDictionaryKey:@"CFBundleDisplayName"];
            [self deliverToFup:@{ @"kind": @"denied",
                                  @"id": @"",
                                  @"deviceId": StringValue(req[@"deviceId"], 256),
                                  @"pkgId": StringValue(req[@"pkgId"], 256),
                                  @"bundleId": bundle.bundleIdentifier ?: @"",
                                  @"label": StringValue(label, 128) }];
        }
        return;
    }
    NSString *identity = StringValue(req[@"id"], 512);
    if (identity.length == 0)
        return;

    UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
    content.title = StringValue(req[@"title"], 200);
    content.subtitle = StringValue(req[@"subtitle"], 200);
    content.body = StringValue(req[@"body"], 600);
    content.threadIdentifier = StringValue(req[@"thread"], 512);
    BOOL silent = [req[@"silent"] boolValue];
    content.userInfo = @{ @"fupSilent": @(silent),
                          @"deviceId": StringValue(req[@"deviceId"], 256),
                          @"pkgId": StringValue(req[@"pkgId"], 256) };
    if (!silent && [req[@"sound"] boolValue])
        content.sound = [UNNotificationSound defaultSound];
    if (@available(macOS 12.0, *))
        content.interruptionLevel = silent ? UNNotificationInterruptionLevelPassive
                                           : UNNotificationInterruptionLevelActive;

    NSMutableArray *actions = [NSMutableArray array];
    if ([req[@"actions"] isKindOfClass:[NSArray class]]) {
        for (id a in req[@"actions"]) {
            if (![a isKindOfClass:[NSDictionary class]] || actions.count >= kMaxActions)
                continue;
            [actions addObject:@{ @"index": @([a[@"index"] intValue]),
                                  @"title": StringValue(a[@"title"], 24).length ? StringValue(a[@"title"], 24) : @"OK",
                                  @"reply": @([a[@"reply"] boolValue]) }];
        }
    }

    UNUserNotificationCenter *center = [UNUserNotificationCenter currentNotificationCenter];
    UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:identity content:content trigger:nil];
    void (^add)(void) = ^{
        [center addNotificationRequest:request withCompletionHandler:^(NSError *error) {
            if (error != nil)
                NSLog(@"fup notifier: post failed: %@", error.localizedDescription);
            [self touch:kLinger];
        }];
    };
    if (actions.count == 0) {
        add();
        return;
    }

    NSString *categoryId = CategoryIdFor(actions);
    content.categoryIdentifier = categoryId;
    NSMutableArray *nsActions = [NSMutableArray array];
    for (NSDictionary *a in actions) {
        NSString *actionId = [NSString stringWithFormat:@"act:%d", [a[@"index"] intValue]];
        if ([a[@"reply"] boolValue]) {
            [nsActions addObject:[UNTextInputNotificationAction actionWithIdentifier:actionId
                                                                               title:a[@"title"]
                                                                             options:UNNotificationActionOptionNone
                                                                textInputButtonTitle:@"Send"
                                                                textInputPlaceholder:@"Write a reply"]];
        } else {
            [nsActions addObject:[UNNotificationAction actionWithIdentifier:actionId
                                                                      title:a[@"title"]
                                                                    options:UNNotificationActionOptionNone]];
        }
    }
    UNNotificationCategory *category =
        [UNNotificationCategory categoryWithIdentifier:categoryId
                                               actions:nsActions
                                     intentIdentifiers:@[]
                                               options:UNNotificationCategoryOptionCustomDismissAction];
    // Merge with the categories of notifications still on screen: replacing the whole set would
    // strip the buttons of older banners.
    [center getNotificationCategoriesWithCompletionHandler:^(NSSet<UNNotificationCategory *> *existing) {
        NSMutableSet *all = [NSMutableSet set];
        for (UNNotificationCategory *c in existing) {
            if (![c.identifier isEqual:categoryId])
                [all addObject:c];
        }
        while (all.count >= kMaxCategories)
            [all removeObject:[all anyObject]];
        [all addObject:category];
        [center setNotificationCategories:all];
        add();
    }];
}

#pragma mark - UNUserNotificationCenterDelegate

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler
{
    BOOL silent = [notification.request.content.userInfo[@"fupSilent"] boolValue];
    completionHandler(silent ? UNNotificationPresentationOptionList
                             : (UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList));
}

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
didReceiveNotificationResponse:(UNNotificationResponse *)response
         withCompletionHandler:(void (^)(void))completionHandler
{
    NSString *actionId = response.actionIdentifier;
    NSDictionary *info = response.notification.request.content.userInfo;
    NSMutableDictionary *out = [NSMutableDictionary dictionary];
    out[@"id"] = response.notification.request.identifier;
    out[@"deviceId"] = StringValue(info[@"deviceId"], 256);
    out[@"pkgId"] = StringValue(info[@"pkgId"], 256);
    if ([actionId isEqualToString:UNNotificationDismissActionIdentifier]) {
        out[@"kind"] = @"dismiss";
    } else if ([actionId isEqualToString:UNNotificationDefaultActionIdentifier]) {
        out[@"kind"] = @"tap";
    } else if ([actionId hasPrefix:@"act:"]) {
        out[@"kind"] = @"act";
        out[@"index"] = @([[actionId substringFromIndex:4] intValue]);
        if ([response isKindOfClass:[UNTextInputNotificationResponse class]])
            out[@"reply"] = StringValue(((UNTextInputNotificationResponse *)response).userText, 2000);
    } else {
        completionHandler();
        return;
    }
    [self touch:kLinger + 1];
    [self deliverToFup:out];
    completionHandler();
}

#pragma mark - helper -> FUP

- (void)deliverToFup:(NSDictionary *)message
{
    if (self.inboxDir.length == 0)
        return;
    NSFileManager *fm = [NSFileManager defaultManager];
    [fm createDirectoryAtPath:self.inboxDir withIntermediateDirectories:YES
                   attributes:@{ NSFilePosixPermissions: @0700 } error:nil];
    NSData *data = [NSJSONSerialization dataWithJSONObject:message options:0 error:nil];
    NSString *name = [[[NSUUID UUID] UUIDString] stringByAppendingString:@".json"];
    NSString *tmp = [self.inboxDir stringByAppendingPathComponent:[@"." stringByAppendingString:name]];
    NSString *path = [self.inboxDir stringByAppendingPathComponent:name];
    if (data == nil
        || ![fm createFileAtPath:tmp contents:data attributes:@{ NSFilePosixPermissions: @0600 }]
        || ![fm moveItemAtPath:tmp toPath:path error:nil])
        return;

    // A dismissal (or a denied permission) must not start FUP: it is only reported to a FUP that
    // is already running.
    BOOL fupRunning = self.fupBundleId.length > 0
        && [NSRunningApplication runningApplicationsWithBundleIdentifier:self.fupBundleId].count > 0;
    if (!fupRunning && ([message[@"kind"] isEqual:@"dismiss"] || [message[@"kind"] isEqual:@"denied"]))
        return;

    NSTask *task = [[NSTask alloc] init];
    if (self.fupExecutable.length > 0 && [fm isExecutableFileAtPath:self.fupExecutable]) {
        task.executableURL = [NSURL fileURLWithPath:self.fupExecutable];
        task.arguments = @[@"fup://notify"];
    } else {
        task.executableURL = [NSURL fileURLWithPath:@"/usr/bin/open"];
        task.arguments = @[@"fup://notify"];
    }
    task.standardOutput = [NSFileHandle fileHandleWithNullDevice];
    task.standardError = [NSFileHandle fileHandleWithNullDevice];
    NSError *error = nil;
    if (![task launchAndReturnError:&error])
        NSLog(@"fup notifier: cannot reach FUP: %@", error.localizedDescription);
}

@end

int main(int argc, const char *argv[])
{
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        FupNotifier *notifier = [[FupNotifier alloc] init];
        app.delegate = notifier;
        // Before run: a click that started this process delivers its response right away.
        [UNUserNotificationCenter currentNotificationCenter].delegate = notifier;
        [app run];
    }
    return 0;
}

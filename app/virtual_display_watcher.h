#ifndef VIRTUAL_DISPLAY_WATCHER_H
#define VIRTUAL_DISPLAY_WATCHER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QString>
#include <QTimer>

// One activity task living on an Android display, as printed by
// `adb shell cmd activity stack list`.
struct DisplayTask {
    int taskId = 0;
    QString component;  // "pkg/class", or "unknown" for an empty task
    QString package;    // validated package name, empty when it cannot be read
    bool live = false;  // the task still has an activity ("topActivity=" is printed)
};

// Pure text logic, no processes: easy to exercise with captured dumps.
class VirtualDisplayTaskParser {
public:
    // Returns false when the text does not look like a task list at all, so the caller can
    // fail safe. Tasks are grouped by the display id of the root task that holds them.
    static bool parse(const QString &text, QHash<int, QList<DisplayTask>> *out);

    // The "display id" of the scrcpy log line `New display: 1280x960/160 (id=3)`, or -1.
    static int displayIdFromScrcpyLine(const QString &line);

    // The secondary-display launcher is not an app the user opened.
    static bool isHomeTask(const DisplayTask &task);
};

// Decides, poll after poll, whether the app that was opened on a virtual display is gone.
//  - Keep:   do nothing.
//  - Close:  the app had a live task and the display has been without live tasks for
//            kEmptyPollsToClose consecutive polls.
//  - GiveUp: the package never showed up within kArmTimeoutMs; stop watching, leave the window.
// Output that cannot be parsed never closes anything and resets the empty streak.
class VirtualDisplayExitPolicy {
public:
    enum class Verdict { Keep, Close, GiveUp };

    static constexpr int kEmptyPollsToClose = 2;
    static constexpr qint64 kArmTimeoutMs = 15000;

    VirtualDisplayExitPolicy(const QString &package, int displayId);

    Verdict evaluate(const QString &stackListOutput, qint64 elapsedMs);
    // A poll that produced no usable output (adb error, timeout).
    Verdict pollFailed(qint64 elapsedMs);

    bool armed() const { return armed_; }
    int emptyStreak() const { return emptyStreak_; }

private:
    QString package_;
    int displayId_;
    bool armed_ = false;
    int emptyStreak_ = 0;
};

// Polls `adb shell cmd activity stack list` every ~1.5 s (one bounded QProcess at a time, never
// blocking the GUI thread) and emits appExited() once when the policy says the app is gone.
// Parent it to the scrcpy QProcess of the window: it dies with it.
class VirtualDisplayWatcher : public QObject {
    Q_OBJECT
public:
    static constexpr int kPollIntervalMs = 1500;
    static constexpr int kPollTimeoutMs = 4000;

    VirtualDisplayWatcher(const QString &adbPath, const QString &serial,
                          const QString &package, int displayId, QObject *parent);
    ~VirtualDisplayWatcher() override;

    void start();
    void stop();

signals:
    void appExited();

private:
    void scheduleNext();
    void poll();
    void handle(VirtualDisplayExitPolicy::Verdict verdict);

    QString adbPath_;
    QString serial_;
    VirtualDisplayExitPolicy policy_;
    QTimer pollTimer_;
    QTimer killTimer_;
    QPointer<QProcess> adb_;
    qint64 startedMs_ = 0;
    bool stopped_ = true;
};

#endif // VIRTUAL_DISPLAY_WATCHER_H

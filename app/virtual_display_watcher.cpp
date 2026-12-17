#include "virtual_display_watcher.h"

#include <QDateTime>
#include <QRegularExpression>

namespace {
// Root task header: "RootTask id=21 bounds=[...] displayId=3 userId=0" (Android 12+) or
// "Stack id=21 bounds=[...] displayId=3 userId=0" (older).
const QRegularExpression &headerRe() {
    static const QRegularExpression re(
        QStringLiteral("^\\s*(?:RootTask|Stack|Task)\\b.*\\bdisplayId=(\\d{1,9})\\b"));
    return re;
}
// Task line: "  taskId=21: com.android.settings/com.android.settings.Settings bounds=..."
const QRegularExpression &taskRe() {
    static const QRegularExpression re(
        QStringLiteral("^\\s*taskId=(\\d{1,9}):\\s*(\\S+)(.*)$"));
    return re;
}
const QRegularExpression &packageRe() {
    static const QRegularExpression re(
        QStringLiteral("^[A-Za-z][A-Za-z0-9_]*(?:\\.[A-Za-z0-9_]+)+$"));
    return re;
}
const QRegularExpression &scrcpyDisplayRe() {
    static const QRegularExpression re(
        QStringLiteral("^(?:\\[server\\] INFO: )?New display: \\d+x\\d+(?:/\\d+)? \\(id=(\\d{1,6})\\)$"));
    return re;
}
}  // namespace

bool VirtualDisplayTaskParser::parse(const QString &text, QHash<int, QList<DisplayTask>> *out) {
    if (out == nullptr)
        return false;
    out->clear();
    bool sawHeader = false;
    int currentDisplay = -1;
    const QStringList lines = text.split('\n');
    for (const QString &raw : lines) {
        const QString line = raw.trimmed().isEmpty() ? QString() : QString(raw).remove('\r');
        if (line.isEmpty())
            continue;
        const QRegularExpressionMatch h = headerRe().match(line);
        if (h.hasMatch()) {
            bool ok = false;
            const int d = h.captured(1).toInt(&ok);
            currentDisplay = ok ? d : -1;
            sawHeader = sawHeader || ok;
            continue;
        }
        const QRegularExpressionMatch t = taskRe().match(line);
        if (!t.hasMatch() || currentDisplay < 0)
            continue;
        DisplayTask task;
        task.taskId = t.captured(1).toInt();
        task.component = t.captured(2);
        const int slash = task.component.indexOf('/');
        if (slash > 0) {
            const QString pkg = task.component.left(slash);
            if (packageRe().match(pkg).hasMatch())
                task.package = pkg;
        }
        // An empty task (after force-stop or a process death) has no topActivity.
        task.live = t.captured(3).contains(QStringLiteral("topActivity=ComponentInfo{"));
        (*out)[currentDisplay].append(task);
    }
    return sawHeader;
}

int VirtualDisplayTaskParser::displayIdFromScrcpyLine(const QString &line) {
    const QRegularExpressionMatch m = scrcpyDisplayRe().match(line.trimmed());
    if (!m.hasMatch())
        return -1;
    bool ok = false;
    const int id = m.captured(1).toInt(&ok);
    return ok ? id : -1;
}

bool VirtualDisplayTaskParser::isHomeTask(const DisplayTask &task) {
    return task.component.contains(QStringLiteral("SecondaryDisplayLauncher"));
}

VirtualDisplayExitPolicy::VirtualDisplayExitPolicy(const QString &package, int displayId)
    : package_(package), displayId_(displayId) {}

VirtualDisplayExitPolicy::Verdict VirtualDisplayExitPolicy::pollFailed(qint64 elapsedMs) {
    emptyStreak_ = 0;
    return (!armed_ && elapsedMs >= kArmTimeoutMs) ? Verdict::GiveUp : Verdict::Keep;
}

VirtualDisplayExitPolicy::Verdict VirtualDisplayExitPolicy::evaluate(
    const QString &stackListOutput, qint64 elapsedMs) {
    QHash<int, QList<DisplayTask>> byDisplay;
    if (!VirtualDisplayTaskParser::parse(stackListOutput, &byDisplay))
        return pollFailed(elapsedMs);

    // A display without any task is not listed at all.
    bool anyLive = false;
    bool packageLive = false;
    for (const DisplayTask &task : byDisplay.value(displayId_)) {
        if (!task.live || VirtualDisplayTaskParser::isHomeTask(task))
            continue;
        anyLive = true;
        if (task.package == package_)
            packageLive = true;
    }

    if (!armed_) {
        if (!packageLive)
            return elapsedMs >= kArmTimeoutMs ? Verdict::GiveUp : Verdict::Keep;
        armed_ = true;
    }
    if (anyLive) {
        emptyStreak_ = 0;
        return Verdict::Keep;
    }
    return ++emptyStreak_ >= kEmptyPollsToClose ? Verdict::Close : Verdict::Keep;
}

VirtualDisplayWatcher::VirtualDisplayWatcher(const QString &adbPath, const QString &serial,
                                             const QString &package, int displayId,
                                             QObject *parent)
    : QObject(parent), adbPath_(adbPath), serial_(serial), policy_(package, displayId) {
    pollTimer_.setSingleShot(true);
    killTimer_.setSingleShot(true);
    connect(&pollTimer_, &QTimer::timeout, this, &VirtualDisplayWatcher::poll);
    connect(&killTimer_, &QTimer::timeout, this, [this]() {
        if (adb_ != nullptr && adb_->state() != QProcess::NotRunning)
            adb_->kill();
    });
}

VirtualDisplayWatcher::~VirtualDisplayWatcher() {
    stop();
}

void VirtualDisplayWatcher::start() {
    if (!stopped_)
        return;
    stopped_ = false;
    startedMs_ = QDateTime::currentMSecsSinceEpoch();
    scheduleNext();
}

void VirtualDisplayWatcher::stop() {
    stopped_ = true;
    pollTimer_.stop();
    killTimer_.stop();
    if (adb_ != nullptr) {
        QProcess *p = adb_.data();
        adb_.clear();
        QObject::disconnect(p, nullptr, this, nullptr);
        if (p->state() != QProcess::NotRunning) {
            connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                    p, &QObject::deleteLater);
            p->kill();
        } else {
            p->deleteLater();
        }
    }
}

void VirtualDisplayWatcher::scheduleNext() {
    if (!stopped_)
        pollTimer_.start(kPollIntervalMs);
}

void VirtualDisplayWatcher::poll() {
    if (stopped_ || adb_ != nullptr)
        return;
    QProcess *p = new QProcess(this);
    adb_ = p;
    p->setProcessChannelMode(QProcess::SeparateChannels);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, p](int exitCode, QProcess::ExitStatus status) {
        if (p != adb_.data())
            return;
        killTimer_.stop();
        const QString out = QString::fromUtf8(p->readAllStandardOutput());
        adb_.clear();
        p->deleteLater();
        if (stopped_)
            return;
        const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - startedMs_;
        const bool ok = status == QProcess::NormalExit && exitCode == 0;
        handle(ok ? policy_.evaluate(out, elapsed) : policy_.pollFailed(elapsed));
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || p != adb_.data())
            return;
        killTimer_.stop();
        adb_.clear();
        p->deleteLater();
        if (stopped_)
            return;
        const qint64 elapsed = QDateTime::currentMSecsSinceEpoch() - startedMs_;
        handle(policy_.pollFailed(elapsed));
    });
    killTimer_.start(kPollTimeoutMs);
    p->start(adbPath_, QStringList() << "-s" << serial_ << "shell" << "cmd" << "activity"
                                     << "stack" << "list");
}

void VirtualDisplayWatcher::handle(VirtualDisplayExitPolicy::Verdict verdict) {
    switch (verdict) {
    case VirtualDisplayExitPolicy::Verdict::Keep:
        scheduleNext();
        break;
    case VirtualDisplayExitPolicy::Verdict::GiveUp:
        stop();
        break;
    case VirtualDisplayExitPolicy::Verdict::Close:
        stop();
        emit appExited();
        break;
    }
}

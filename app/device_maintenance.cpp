#include "device_maintenance.h"

#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <memory>

namespace {

constexpr int kStepTimeoutMs = 30 * 1000;

struct Output { bool ok = false; QString text; };

/// One adb call, waited for (these actions are short and run from a button the user pressed).
Output adbCall(const QString &adb, const QStringList &args, int timeoutMs = kStepTimeoutMs)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(adb, args);
    Output out;
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(1000);
        out.text = QStringLiteral("timeout");
        return out;
    }
    out.ok = p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    out.text = QString::fromUtf8(p.readAll()).remove(QLatin1Char('\r')).trimmed();
    return out;
}

} // namespace

DeviceMaintenance::DeviceMaintenance(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<DeviceMaintenance::Result>();
}

bool DeviceMaintenance::isEmulatorSerial(const QString &serial)
{
    static const QRegularExpression emulator(QRegularExpression::anchoredPattern(QStringLiteral("emulator-\\d{4,5}")));
    return emulator.match(serial).hasMatch();
}

QString DeviceMaintenance::findEmulator()
{
    QStringList roots;
    for (const char *name : {"ANDROID_SDK_ROOT", "ANDROID_HOME"}) {
        const QString v = qEnvironmentVariable(name);
        if (!v.isEmpty())
            roots << v;
    }
    roots << QDir::homePath() + QStringLiteral("/Library/Android/sdk") << QDir::homePath() + QStringLiteral("/Android/Sdk")
          << QStringLiteral("C:/Users/Public/Android/Sdk");
#ifdef Q_OS_WIN
    const QString exe = QStringLiteral("/emulator/emulator.exe");
#else
    const QString exe = QStringLiteral("/emulator/emulator");
#endif
    for (const QString &root : std::as_const(roots)) {
        const QString candidate = root + exe;
        if (QFileInfo(candidate).isExecutable())
            return candidate;
    }
    return QStandardPaths::findExecutable(QStringLiteral("emulator"));
}

void DeviceMaintenance::run(const QString &adbPath, const QString &serial, Action action)
{
    // The adb calls block for a moment: they run after the button handler returned.
    QPointer<DeviceMaintenance> self(this);
    QTimer::singleShot(0, this, [self, adbPath, serial, action]() {
        if (self.isNull())
            return;
        switch (action) {
        case Action::ClearCache: self->clearCache(adbPath, serial); break;
        case Action::ClearTmp: self->clearTmp(adbPath, serial); break;
        case Action::WipeEmulator: self->wipeEmulator(adbPath, serial); break;
        case Action::Reboot: self->reboot(adbPath, serial); break;
        }
    });
}

void DeviceMaintenance::clearCache(const QString &adb, const QString &serial)
{
    Result r;
    r.action = Action::ClearCache;
    // Free space before and after, in KB, so the answer can say how much came back.
    auto freeKb = [&]() -> qint64 {
        const Output df = adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("shell"), QStringLiteral("df"), QStringLiteral("-k"), QStringLiteral("/data")});
        const QStringList lines = df.text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        if (lines.size() < 2)
            return -1;
        const QStringList cols = lines.last().simplified().split(QLatin1Char(' '));
        return cols.size() >= 4 ? cols.at(3).toLongLong() : -1;
    };
    const qint64 before = freeKb();
    // A request for more space than exists makes Android drop every app's cache.
    const Output trim = adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("shell"), QStringLiteral("pm"),
                                      QStringLiteral("trim-caches"), QStringLiteral("9999999999999")}, 60 * 1000);
    r.detail = trim.text;
    if (!trim.ok || trim.text.contains(QLatin1String("Exception")) || trim.text.contains(QLatin1String("Unknown command"))) {
        r.errorCode = trim.text == QLatin1String("timeout") ? QStringLiteral("timeout") : QStringLiteral("unsupported");
        r.message = trim.text == QLatin1String("timeout")
                        ? tr("The phone took too long and the action was stopped.", "app.err.timeout")
                        : tr("This Android version cannot clear all caches from the computer.", "maint.err.cache");
        emit finished(r);
        return;
    }
    const qint64 after = freeKb();
    r.ok = true;
    if (before >= 0 && after > before) {
        r.freedKb = after - before;
        r.message = tr("Caches cleared: %1 MB freed.", "maint.cache.done").arg((after - before) / 1024);
    } else {
        r.message = tr("Caches cleared.", "maint.cache.done_plain");
    }
    emit finished(r);
}

void DeviceMaintenance::clearTmp(const QString &adb, const QString &serial)
{
    Result r;
    r.action = Action::ClearTmp;
    auto sizeKb = [&]() -> qint64 {
        const Output du = adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("shell"), QStringLiteral("du"), QStringLiteral("-sk"), QStringLiteral("/data/local/tmp")});
        return du.ok ? du.text.section(QRegularExpression(QStringLiteral("\\s")), 0, 0).toLongLong() : -1;
    };
    const qint64 before = sizeKb();
    // Only what is inside the folder, never the folder itself.
    const Output rm = adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("shell"),
                                    QStringLiteral("find /data/local/tmp -mindepth 1 -maxdepth 1 -exec rm -rf {} +")});
    r.detail = rm.text;
    if (!rm.ok) {
        r.errorCode = QStringLiteral("rm");
        r.message = rm.text == QLatin1String("timeout") ? tr("The phone took too long and the action was stopped.", "app.err.timeout")
                                                        : tr("Could not empty the temporary folder.", "maint.err.tmp");
        emit finished(r);
        return;
    }
    const qint64 after = sizeKb();
    r.ok = true;
    if (before >= 0 && after >= 0 && before > after) {
        r.freedKb = before - after;
        r.message = tr("Temporary folder emptied: %1 MB freed.", "maint.tmp.done").arg((before - after) / 1024);
    } else {
        r.message = tr("Temporary folder emptied.", "maint.tmp.done_plain");
    }
    emit finished(r);
}

void DeviceMaintenance::reboot(const QString &adb, const QString &serial)
{
    Result r;
    r.action = Action::Reboot;
    const Output out = adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("reboot")}, 15000);
    r.detail = out.text;
    r.ok = out.ok;
    r.message = out.ok ? tr("The device is restarting.", "maint.reboot.done") : tr("Could not restart the device.", "maint.err.reboot");
    if (!out.ok)
        r.errorCode = QStringLiteral("reboot");
    emit finished(r);
}

void DeviceMaintenance::wipeEmulator(const QString &adb, const QString &serial)
{
    Result r;
    r.action = Action::WipeEmulator;
    if (!isEmulatorSerial(serial)) {
        r.errorCode = QStringLiteral("not_emulator");
        r.message = tr("Only an emulator can be wiped from here.", "maint.err.not_emulator");
        emit finished(r);
        return;
    }
    const QString emulator = findEmulator();
    if (emulator.isEmpty()) {
        r.errorCode = QStringLiteral("no_emulator");
        r.message = tr("The Android emulator program was not found. Set ANDROID_SDK_ROOT or install the Android SDK emulator.", "maint.err.no_emulator");
        emit finished(r);
        return;
    }
    // The name of the virtual device ("Pixel_8_API_35"): first line of `adb emu avd name`.
    const Output name = adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("emu"), QStringLiteral("avd"), QStringLiteral("name")});
    const QString avd = name.text.split(QLatin1Char('\n'), Qt::SkipEmptyParts).value(0).trimmed();
    static const QRegularExpression valid(QRegularExpression::anchoredPattern(QStringLiteral("[A-Za-z0-9._ -]{1,80}")));
    if (!name.ok || !valid.match(avd).hasMatch()) {
        r.errorCode = QStringLiteral("no_avd");
        r.detail = name.text;
        r.message = tr("Could not read the name of the emulator.", "maint.err.no_avd");
        emit finished(r);
        return;
    }
    // Stop it, wait until adb no longer lists it, then start it again with its data wiped.
    adbCall(adb, {QStringLiteral("-s"), serial, QStringLiteral("emu"), QStringLiteral("kill")}, 15000);
    for (int i = 0; i < 30; ++i) {
        const Output devices = adbCall(adb, {QStringLiteral("devices")}, 5000);
        if (!devices.text.contains(serial))
            break;
        QProcess::execute(QStringLiteral("/bin/sleep"), {QStringLiteral("1")});
    }
    const bool started = QProcess::startDetached(emulator, {QStringLiteral("-avd"), avd, QStringLiteral("-wipe-data")});
    r.ok = started;
    r.detail = avd;
    r.message = started ? tr("%1 is restarting with its data wiped.", "maint.wipe.done").arg(avd)
                        : tr("Could not start the emulator again.", "maint.err.start");
    if (!started)
        r.errorCode = QStringLiteral("start");
    emit finished(r);
}

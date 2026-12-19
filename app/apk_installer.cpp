#include "apk_installer.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

namespace {

QString lastLineOnly(const QString &output);

constexpr qint64 kMaxFileBytes = 4LL * 1024 * 1024 * 1024;   // adb itself refuses far less than this
constexpr int kInstallTimeoutMs = 10 * 60 * 1000;
constexpr int kBuildTimeoutMs = 5 * 60 * 1000;

QString baseName(const QString &path)
{
    return QFileInfo(path).fileName();
}

/// First "Failure [CODE ...]" / "INSTALL_FAILED_..." found in the tool output.
QString failureCode(const QString &output)
{
    static const QRegularExpression code(QStringLiteral("(INSTALL_[A-Z_]+|INSTALL_PARSE_FAILED_[A-Z_]+)"));
    const QRegularExpressionMatch m = code.match(output);
    return m.hasMatch() ? m.captured(1) : QString();
}

/// The line of a tool's output that says what went wrong. A Java stack trace ends in "... 13 more",
/// which says nothing, so the first line that names a failure or an exception wins.
QString lastLine(const QString &output)
{
    const QStringList all = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QString exception, plainLine;
    for (const QString &raw : all) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1String("at ")) || line.startsWith(QLatin1String("..."))
            || line.startsWith(QLatin1String("Performing")))
            continue;
        if (line.startsWith(QLatin1String("Failure")) || line.contains(QLatin1String("INSTALL_"))
            || line.startsWith(QLatin1String("adb: error"), Qt::CaseInsensitive) || line.startsWith(QLatin1String("error:"), Qt::CaseInsensitive))
            return line.left(300);
        if (exception.isEmpty() && line.contains(QLatin1String("Exception")))
            exception = line.left(300);
        if (plainLine.isEmpty() && !line.startsWith(QLatin1String("Caused by")))
            plainLine = line.left(300);
    }
    // "Exception occurred while executing 'install':" is followed by the actual reason.
    auto withNext = [&all](const QString &line) {
        if (!line.endsWith(QLatin1Char(':')))
            return line;
        bool seen = false;
        for (const QString &raw : all) {
            const QString next = raw.trimmed();
            if (seen && !next.isEmpty() && !next.startsWith(QLatin1String("at ")))
                return (line + QLatin1Char(' ') + next).left(300);
            if (next.startsWith(line.left(40)))
                seen = true;
        }
        return line;
    };
    if (!exception.isEmpty())
        return withNext(exception);
    if (!plainLine.isEmpty())
        return withNext(plainLine);
    return lastLineOnly(output);
}

QString trimmedDetail(const QString &output)
{
    QString text = output;
    text.remove(QLatin1Char('\r'));
    text = text.trimmed();
    return text.size() > 8000 ? text.left(8000) + QStringLiteral("\n...") : text;
}

QString lastLineOnly(const QString &output)
{
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (int i = lines.size() - 1; i >= 0; --i) {
        const QString line = lines.at(i).trimmed();
        if (!line.isEmpty())
            return line.left(300);
    }
    return QString();
}

} // namespace

ApkInstaller::ApkInstaller(QObject *parent) : QObject(parent)
{
    qRegisterMetaType<ApkInstaller::Result>();
}

bool ApkInstaller::isInstallable(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    return suffix == QLatin1String("apk") || suffix == QLatin1String("aab");
}

bool ApkInstaller::isBundle(const QString &path)
{
    return QFileInfo(path).suffix().compare(QLatin1String("aab"), Qt::CaseInsensitive) == 0;
}

QStringList ApkInstaller::filterInstallable(const QStringList &paths)
{
    QStringList out;
    for (const QString &path : paths) {
        const QFileInfo info(path);
        if (!isInstallable(path) || !info.isFile() || info.size() <= 0 || info.size() > kMaxFileBytes)
            continue;
        const QString absolute = info.absoluteFilePath();
        if (!out.contains(absolute))
            out << absolute;
    }
    return out;
}

QString ApkInstaller::findBundletool()
{
    QString found = QStandardPaths::findExecutable(QStringLiteral("bundletool"));
    if (!found.isEmpty())
        return found;
    const QStringList usual = {
        QStringLiteral("/opt/homebrew/bin/bundletool"), QStringLiteral("/usr/local/bin/bundletool"),
        QStringLiteral("/usr/bin/bundletool"), QDir::homePath() + QStringLiteral("/.local/bin/bundletool"),
        QDir::homePath() + QStringLiteral("/bin/bundletool")};
    for (const QString &candidate : usual) {
        if (QFileInfo(candidate).isExecutable())
            return candidate;
    }
    return QString();
}

QString ApkInstaller::describeFailure(const QString &code, const QString &fallback)
{
    // Worded for the person at the computer; the raw code stays in `errorCode`.
    if (code == QLatin1String("INSTALL_FAILED_UPDATE_INCOMPATIBLE"))
        return tr("The phone has this app signed with a different key. Uninstall it from the phone first.", "apk.err.incompatible");
    if (code == QLatin1String("INSTALL_FAILED_VERSION_DOWNGRADE"))
        return tr("The phone already has a newer version of this app.", "apk.err.downgrade");
    if (code == QLatin1String("INSTALL_FAILED_INSUFFICIENT_STORAGE"))
        return tr("The phone does not have enough free storage.", "apk.err.storage");
    if (code == QLatin1String("INSTALL_FAILED_USER_RESTRICTED") || code == QLatin1String("INSTALL_FAILED_ABORTED"))
        return tr("The phone refused the installation. On Xiaomi and some other phones, turn on \"Install via USB\" in the developer options.", "apk.err.restricted");
    if (code == QLatin1String("INSTALL_FAILED_OLDER_SDK"))
        return tr("This app needs a newer Android version than the phone has.", "apk.err.old_sdk");
    if (code == QLatin1String("INSTALL_FAILED_NO_MATCHING_ABIS"))
        return tr("This app is not built for the phone's processor.", "apk.err.abi");
    if (code == QLatin1String("INSTALL_FAILED_ALREADY_EXISTS"))
        return tr("The app is already installed.", "apk.err.exists");
    if (code.startsWith(QLatin1String("INSTALL_PARSE_FAILED")))
        return tr("The file is not a valid Android package.", "apk.err.parse");
    if (code == QLatin1String("no_bundletool"))
        return tr("Installing an .aab file needs bundletool and Java. Install bundletool (for example \"brew install bundletool\") and try again.", "apk.err.no_bundletool");
    if (code == QLatin1String("bad_file"))
        return tr("The file cannot be read.", "apk.err.bad_file");
    if (code == QLatin1String("timeout"))
        return tr("The installation took too long and was stopped.", "apk.err.timeout");
    return fallback.isEmpty() ? tr("The installation failed.", "apk.err.generic")
                              : tr("The installation failed: %1", "apk.err.generic_detail").arg(fallback);
}

void ApkInstaller::report(const Result &result)
{
    emit finished(result);
}

void ApkInstaller::install(const QString &adbPath, const QString &serial, const QString &deviceName,
                           const QString &file)
{
    const QFileInfo info(file);
    Result bad;
    bad.file = baseName(file);
    bad.deviceName = deviceName;
    if (!isInstallable(file) || !info.isFile() || !info.isReadable()) {
        bad.errorCode = QStringLiteral("bad_file");
        bad.error = describeFailure(bad.errorCode, QString());
        report(bad);
        return;
    }
    emit started(baseName(file), deviceName);
    if (isBundle(file))
        installBundle(adbPath, serial, deviceName, info.absoluteFilePath());
    else
        installApk(adbPath, serial, deviceName, info.absoluteFilePath());
}

// Two stages, so the progress is real: the file is sent to the phone (the percentage comes from the size
// of the copy on the phone) and then installed from there with `pm install`.
void ApkInstaller::installApk(const QString &adbPath, const QString &serial, const QString &deviceName,
                              const QString &file)
{
    Result base;
    base.file = baseName(file);
    base.deviceName = deviceName;
    const QString name = baseName(file);
    const qint64 total = QFileInfo(file).size();
    // A name of our own on the phone: nothing in the user's folders is touched, and it is removed at the end.
    const QString remote = QStringLiteral("/data/local/tmp/fup_install_%1.apk")
                               .arg(QString::number(QDateTime::currentMSecsSinceEpoch(), 36));
    const QStringList adb = {QStringLiteral("-s"), serial};
    auto done = std::make_shared<bool>(false);

    auto cleanup = [adbPath, adb, remote]() {
        // Best effort, never blocks the answer.
        QProcess::startDetached(adbPath, QStringList(adb) << QStringLiteral("shell") << QStringLiteral("rm") << QStringLiteral("-f") << remote);
    };
    auto finish = [this, done, cleanup](const Result &result) {
        if (*done)
            return;
        *done = true;
        cleanup();
        report(result);
    };

    emit progress(name, QStringLiteral("push"), 0);
    auto *push = new QProcess(this);
    push->setProcessChannelMode(QProcess::MergedChannels);
    auto *poll = new QTimer(push);
    poll->setInterval(350);
    auto polling = std::make_shared<bool>(false);
    connect(poll, &QTimer::timeout, this, [this, adbPath, adb, remote, name, total, polling, push]() {
        if (*polling || push->state() == QProcess::NotRunning || total <= 0)
            return;
        *polling = true;
        auto *stat = new QProcess(this);
        connect(stat, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, stat, name, total, polling](int code, QProcess::ExitStatus) {
            *polling = false;
            const qint64 size = QString::fromUtf8(stat->readAllStandardOutput()).trimmed().toLongLong();
            stat->deleteLater();
            if (code == 0 && size > 0)
                emit progress(name, QStringLiteral("push"), int(qBound<qint64>(0, size * 100 / total, 99)));
        });
        stat->start(adbPath, QStringList(adb) << QStringLiteral("shell") << QStringLiteral("stat") << QStringLiteral("-c")
                                              << QStringLiteral("%s") << remote);
    });

    connect(push, &QProcess::errorOccurred, this, [base, finish](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        Result r = base;
        r.error = tr("adb could not start.", "apk.err.adb");
        r.errorCode = QStringLiteral("adb");
        finish(r);
    });
    connect(push, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, push, base, finish, adbPath, adb, remote, name, done](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(push->readAll());
        push->deleteLater();
        if (*done)
            return;
        if (status != QProcess::NormalExit || code != 0) {
            Result r = base;
            if (output.contains(QLatin1String("No space left"), Qt::CaseInsensitive)) {
                r.errorCode = QStringLiteral("INSTALL_FAILED_INSUFFICIENT_STORAGE");
                r.error = describeFailure(r.errorCode, QString());
            } else {
                r.error = describeFailure(QString(), lastLine(output));
            }
            r.detail = trimmedDetail(output);
            finish(r);
            return;
        }
        emit progress(name, QStringLiteral("push"), 100);
        // Stage 2: the phone installs the copy it now has.
        emit progress(name, QStringLiteral("install"), -1);
        auto *install = new QProcess(this);
        install->setProcessChannelMode(QProcess::MergedChannels);
        connect(install, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [install, base, finish](int installCode, QProcess::ExitStatus installStatus) {
            const QString installOutput = QString::fromUtf8(install->readAll());
            Result r = base;
            if (installStatus == QProcess::NormalExit && installCode == 0 && installOutput.contains(QLatin1String("Success"))) {
                r.ok = true;
            } else {
                r.errorCode = failureCode(installOutput);
                r.error = describeFailure(r.errorCode, lastLine(installOutput));
                r.detail = trimmedDetail(installOutput);
            }
            install->deleteLater();
            finish(r);
        });
        // -r: replace an installed copy, keeping its data. -t: allow test packages (debug builds).
        install->start(adbPath, QStringList(adb) << QStringLiteral("shell") << QStringLiteral("pm") << QStringLiteral("install")
                                                 << QStringLiteral("-r") << QStringLiteral("-t") << remote);
        QTimer::singleShot(kInstallTimeoutMs, install, [install, base, finish]() {
            if (install->state() == QProcess::NotRunning)
                return;
            install->kill();
            Result r = base;
            r.errorCode = QStringLiteral("timeout");
            r.error = describeFailure(r.errorCode, QString());
            finish(r);
        });
    });
    push->start(adbPath, QStringList(adb) << QStringLiteral("push") << file << remote);
    poll->start();
    QTimer::singleShot(kInstallTimeoutMs, push, [push, base, finish]() {
        if (push->state() == QProcess::NotRunning)
            return;
        push->kill();
        Result r = base;
        r.errorCode = QStringLiteral("timeout");
        r.error = describeFailure(r.errorCode, QString());
        finish(r);
    });
}

void ApkInstaller::installBundle(const QString &adbPath, const QString &serial, const QString &deviceName,
                                 const QString &file)
{
    Result base;
    base.file = baseName(file);
    base.deviceName = deviceName;
    const QString bundletool = findBundletool();
    if (bundletool.isEmpty()) {
        Result r = base;
        r.errorCode = QStringLiteral("no_bundletool");
        r.error = describeFailure(r.errorCode, QString());
        report(r);
        return;
    }
    emit progress(baseName(file), QStringLiteral("build"), -1);
    // Step 1: an .apks set made for this phone only (its CPU, screen density, languages and SDK): just the
    // splits it needs, not a universal APK. It lives in a folder that goes away afterwards.
    auto tmp = std::make_shared<QTemporaryDir>();
    if (!tmp->isValid()) {
        Result r = base;
        r.errorCode = QStringLiteral("bad_file");
        r.error = describeFailure(r.errorCode, QString());
        report(r);
        return;
    }
    const QString apks = tmp->path() + QStringLiteral("/bundle.apks");
    auto *build = new QProcess(this);
    build->setProcessChannelMode(QProcess::MergedChannels);
    QStringList buildArgs = {QStringLiteral("build-apks"), QStringLiteral("--bundle=") + file,
                             QStringLiteral("--output=") + apks, QStringLiteral("--connected-device"),
                             QStringLiteral("--device-id=") + serial,
                             QStringLiteral("--adb=") + adbPath, QStringLiteral("--overwrite")};
    connect(build, &QProcess::errorOccurred, this, [this, build, base](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        Result r = base;
        r.errorCode = QStringLiteral("no_bundletool");
        r.error = describeFailure(r.errorCode, QString());
        build->deleteLater();
        report(r);
    });
    connect(build, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, build, base, apks, adbPath, serial, tmp, bundletool](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(build->readAll());
        build->deleteLater();
        if (status != QProcess::NormalExit || code != 0 || !QFileInfo::exists(apks)) {
            Result r = base;
            r.error = describeFailure(QString(), lastLine(output));
            r.detail = trimmedDetail(output);
            report(r);
            return;
        }
        // Step 2: install the set on that one phone.
        emit progress(base.file, QStringLiteral("install"), -1);
        auto *install = new QProcess(this);
        install->setProcessChannelMode(QProcess::MergedChannels);
        connect(install, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
                [this, install, base, tmp](int installCode, QProcess::ExitStatus installStatus) {
            const QString installOutput = QString::fromUtf8(install->readAll());
            Result r = base;
            if (installStatus == QProcess::NormalExit && installCode == 0) {
                r.ok = true;
            } else {
                r.errorCode = failureCode(installOutput);
                r.error = describeFailure(r.errorCode, lastLine(installOutput));
                r.detail = trimmedDetail(installOutput);
            }
            install->deleteLater();
            Q_UNUSED(tmp)   // the temporary folder lives until here
            report(r);
        });
        install->start(bundletool, {QStringLiteral("install-apks"), QStringLiteral("--apks=") + apks,
                                    QStringLiteral("--device-id=") + serial, QStringLiteral("--adb=") + adbPath});
    });
    build->start(bundletool, buildArgs);
    QTimer::singleShot(kBuildTimeoutMs, build, [build]() {
        if (build->state() != QProcess::NotRunning)
            build->kill();
    });
}

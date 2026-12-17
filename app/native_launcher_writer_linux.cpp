#include "native_launcher_writer.h"

#if defined(Q_OS_LINUX) || defined(FUP_FORCE_LINUX_LAUNCHERS)

#include "native_launcher_format.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

namespace Fmt = NativeLauncherFormat;

const char kHandlerFile[] = "fup-url-handler.desktop";
const qint64 kMaxDesktopFileBytes = 64 * 1024;
const qint64 kMaxIconBytes = 1024 * 1024;

QString dataHome()
{
    const QString xdg = qEnvironmentVariable("XDG_DATA_HOME");
    if (!xdg.isEmpty() && QDir::isAbsolutePath(xdg))
        return QDir::cleanPath(xdg);
    return QDir::cleanPath(QDir::homePath() + QStringLiteral("/.local/share"));
}

QString applicationsDir() { return dataHome() + QStringLiteral("/applications"); }
// Own copy of the icons: the phone-icon cache has no extension and is wiped on reload.
QString iconsDir() { return dataHome() + QStringLiteral("/fup/launcher_icons"); }

QString runningBinary()
{
    // An AppImage runs from a temporary mount; the launcher must point at the image itself.
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty() && QDir::isAbsolutePath(appImage) && QFileInfo(appImage).isFile())
        return appImage;
    return QCoreApplication::applicationFilePath();
}

bool isValidPackage(const QString &pkg)
{
    if (pkg.isEmpty() || pkg.size() > 255 || !pkg.contains(QLatin1Char('.')))
        return false;
    for (const QChar c : pkg) {
        if (!(c.isLetterOrNumber() && c.unicode() < 128) && c != QLatin1Char('.') && c != QLatin1Char('_'))
            return false;
    }
    return true;
}

QString baseName(const QString &deviceId, const QString &pkgId)
{
    return QStringLiteral("fup-") + Fmt::sanitizeIdComponent(deviceId) + QLatin1Char('-') + pkgId;
}

bool readSmallFile(const QString &path, QByteArray *out)
{
    const QFileInfo info(path);
    if (info.isSymLink() || !info.isFile() || info.size() > kMaxDesktopFileBytes)
        return false;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    *out = f.readAll();
    return true;
}

bool writeFile(const QString &path, const QByteArray &data)
{
    {
        QSaveFile f(path);
        if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size() || !f.commit())
            return false;
    }
    return QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                           | QFileDevice::ReadGroup | QFileDevice::ReadOther);
}

// Copies the phone icon to <icons>/<base>.png when it really is a PNG; "" otherwise.
QString copyIcon(const QString &src, const QString &base)
{
    const QFileInfo info(src);
    if (src.isEmpty() || !info.isFile() || info.size() <= 0 || info.size() > kMaxIconBytes)
        return QString();
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray bytes = in.readAll();
    static const char sig[8] = {char(0x89), 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    if (bytes.left(8) != QByteArray(sig, 8))
        return QString();
    if (!QDir().mkpath(iconsDir()))
        return QString();
    const QString dst = iconsDir() + QLatin1Char('/') + base + QStringLiteral(".png");
    if (QFileInfo(dst).isSymLink())
        return QString();
    return writeFile(dst, bytes) ? dst : QString();
}

// Runs a tool with an argument list (no shell); failures are only logged.
void runOptionalTool(const QString &name, const QStringList &args)
{
    const QString exe = QStandardPaths::findExecutable(name);
    if (exe.isEmpty())
        return;
    QProcess p;
    p.start(exe, args);
    if (!p.waitForFinished(5000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        qWarning() << name << "failed (ignored):" << QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        p.kill();
    }
}

class LinuxNativeLauncherWriter : public NativeLauncherWriter
{
public:
    bool isSupported() const override { return true; }

    NativeLauncherResult createLaunchers(const QString &deviceId,
                                         const QList<NativeLauncherSpec> &apps) override
    {
        NativeLauncherResult result;
        if (deviceId.isEmpty() || deviceId.size() > 256 || Fmt::hasControlChars(deviceId)) {
            result.failed = apps.size();
            result.errorText = QStringLiteral("invalid device id");
            return result;
        }
        const QString dir = applicationsDir();
        if (!QDir().mkpath(dir)) {
            result.failed = apps.size();
            result.errorText = QStringLiteral("cannot create ") + dir;
            return result;
        }
        const QString exe = runningBinary();
        if (exe.isEmpty() || !QDir::isAbsolutePath(exe) || Fmt::hasControlChars(exe)) {
            result.failed = apps.size();
            result.errorText = QStringLiteral("cannot locate the FUP binary");
            return result;
        }
        QString handlerErr;
        if (!ensureUrlHandler(dir, exe, &handlerErr))
            qWarning() << "native launchers: URL handler not registered:" << handlerErr;

        for (const NativeLauncherSpec &app : apps) {
            QString err;
            if (createOne(dir, exe, deviceId, app, &err)) {
                ++result.succeeded;
            } else {
                ++result.failed;
                result.errorText = err;
                qWarning() << "native launcher failed for" << app.pkgId << err;
            }
        }
        return result;
    }

    NativeLauncherResult removeLaunchers(const QString &deviceId) override
    {
        NativeLauncherResult result;
        const QDir dir(applicationsDir());
        const QStringList files = dir.entryList({QStringLiteral("fup-*.desktop")},
                                                QDir::Files | QDir::NoSymLinks);
        int remaining = 0;  // launchers of other devices
        for (const QString &name : files) {
            if (name == QLatin1String(kHandlerFile))
                continue;
            const QString path = dir.filePath(name);
            QByteArray content;
            QString dev, pkg;
            // Only files FUP wrote (marker present) are ever touched.
            if (!readSmallFile(path, &content) || !Fmt::parseDesktopMarker(content, &dev, &pkg))
                continue;
            if (dev != deviceId) {
                ++remaining;
                continue;
            }
            if (QFile::remove(path)) {
                ++result.succeeded;
                QFile::remove(iconsDir() + QLatin1Char('/') + QFileInfo(name).completeBaseName()
                              + QStringLiteral(".png"));
            } else {
                ++result.failed;
            }
        }
        if (remaining == 0)
            removeUrlHandler(dir.path());
        // Only empty folders go away.
        QDir().rmdir(iconsDir());
        QDir().rmdir(dataHome() + QStringLiteral("/fup"));
        return result;
    }

private:
    static bool createOne(const QString &dir, const QString &exe, const QString &deviceId,
                          const NativeLauncherSpec &app, QString *error)
    {
        if (!isValidPackage(app.pkgId)) {
            *error = QStringLiteral("invalid package id");
            return false;
        }
        const QString base = baseName(deviceId, app.pkgId);
        const QString path = dir + QLatin1Char('/') + base + QStringLiteral(".desktop");
        if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
            QByteArray existing;
            QString dev, pkg;
            // A file we did not write (or of another device whose id sanitizes the same) stays.
            if (!readSmallFile(path, &existing) || !Fmt::parseDesktopMarker(existing, &dev, &pkg)
                || dev != deviceId || pkg != app.pkgId) {
                *error = QStringLiteral("not replacing foreign file ") + path;
                return false;
            }
        }
        Fmt::DesktopEntry entry;
        entry.name = app.label;
        entry.exePath = exe;
        entry.url = launchUrl(deviceId, app.pkgId);
        entry.iconPath = copyIcon(app.iconPath, base);
        entry.deviceId = deviceId;
        entry.pkgId = app.pkgId;
        if (!writeFile(path, Fmt::buildDesktopEntry(entry))) {
            *error = QStringLiteral("cannot write ") + path;
            return false;
        }
        return true;
    }

    // Registers x-scheme-handler/fup once; a handler file that is not ours stays untouched.
    static bool ensureUrlHandler(const QString &dir, const QString &exe, QString *error)
    {
        const QString path = dir + QLatin1Char('/') + QLatin1String(kHandlerFile);
        const QByteArray wanted = Fmt::buildUrlHandlerEntry(exe);
        if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
            QByteArray existing;
            if (!readSmallFile(path, &existing) || !Fmt::isUrlHandlerEntry(existing)) {
                *error = QStringLiteral("foreign file ") + path;
                return false;
            }
            if (existing == wanted)
                return true;  // already registered
        }
        if (!writeFile(path, wanted)) {
            *error = QStringLiteral("cannot write ") + path;
            return false;
        }
        runOptionalTool(QStringLiteral("update-desktop-database"), {dir});
        runOptionalTool(QStringLiteral("xdg-mime"),
                        {QStringLiteral("default"), QLatin1String(kHandlerFile),
                         QStringLiteral("x-scheme-handler/fup")});
        return true;
    }

    static void removeUrlHandler(const QString &dir)
    {
        const QString path = dir + QLatin1Char('/') + QLatin1String(kHandlerFile);
        QByteArray existing;
        if (readSmallFile(path, &existing) && Fmt::isUrlHandlerEntry(existing)) {
            QFile::remove(path);
            runOptionalTool(QStringLiteral("update-desktop-database"), {dir});
        }
    }
};

} // namespace

std::unique_ptr<NativeLauncherWriter> NativeLauncherWriter::create()
{
    return std::make_unique<LinuxNativeLauncherWriter>();
}

#endif // Q_OS_LINUX || FUP_FORCE_LINUX_LAUNCHERS

#include "native_launcher_writer.h"

#if defined(Q_OS_LINUX) || defined(FUP_FORCE_LINUX_LAUNCHERS)

#include "native_launcher_format.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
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

// Home launcher file name; ownership is decided by the marker, never by the name alone.
QString homeBaseName(const QString &deviceId)
{
    return QStringLiteral("fup-home-") + Fmt::sanitizeIdComponent(deviceId);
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

// Writes the phone icon as <icons>/<base>.png, padded to a centered transparent square so
// a wide PNG is not stretched; "" when the source is not a readable PNG.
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
    const QImage square = NativeLauncherWriter::squaredIcon(QImage::fromData(bytes, "PNG"));
    if (square.isNull() || !QDir().mkpath(iconsDir()))
        return QString();
    const QString dst = iconsDir() + QLatin1Char('/') + base + QStringLiteral(".png");
    if (QFileInfo(dst).isSymLink())
        return QString();
    QByteArray out;
    QBuffer buffer(&out);
    if (!buffer.open(QIODevice::WriteOnly) || !square.save(&buffer, "PNG"))
        return QString();
    return writeFile(dst, out) ? dst : QString();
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
            if (dev != deviceId || pkg == homeMarkerPkg()) {
                ++remaining;  // other devices, and this device's Home launcher, stay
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

    NativeLauncherResult createLauncher(const QString &deviceId,
                                        const NativeLauncherSpec &spec) override
    {
        return createLaunchers(deviceId, {spec});
    }

    NativeLauncherResult removeLauncher(const QString &deviceId, const QString &pkgId) override
    {
        NativeLauncherResult result;
        if (!isValidPackage(pkgId) || !isOwn(deviceId, pkgId))
            return result;
        const QString base = baseName(deviceId, pkgId);
        if (QFile::remove(applicationsDir() + QLatin1Char('/') + base + QStringLiteral(".desktop"))) {
            ++result.succeeded;
            QFile::remove(iconsDir() + QLatin1Char('/') + base + QStringLiteral(".png"));
        } else {
            ++result.failed;
        }
        // Keep the URL handler while any other FUP launcher remains.
        const QDir dir(applicationsDir());
        bool others = false;
        for (const QString &name : dir.entryList({QStringLiteral("fup-*.desktop")},
                                                 QDir::Files | QDir::NoSymLinks)) {
            QByteArray content;
            QString dev, pkg;
            if (name != QLatin1String(kHandlerFile) && readSmallFile(dir.filePath(name), &content)
                && Fmt::parseDesktopMarker(content, &dev, &pkg)) {
                others = true;
                break;
            }
        }
        if (!others)
            removeUrlHandler(dir.path());
        QDir().rmdir(iconsDir());
        QDir().rmdir(dataHome() + QStringLiteral("/fup"));
        return result;
    }

    bool hasLauncher(const QString &deviceId, const QString &pkgId) const override
    {
        return isValidPackage(pkgId) && isOwn(deviceId, pkgId);
    }

    NativeLauncherResult createHomeLauncher(const QString &deviceId, const QString &deviceName,
                                            const QString &iconPath) override
    {
        NativeLauncherResult result;
        result.failed = 1;
        if (deviceId.isEmpty() || deviceId.size() > 256 || Fmt::hasControlChars(deviceId)) {
            result.errorText = QStringLiteral("invalid device id");
            return result;
        }
        const QString dir = applicationsDir();
        const QString exe = runningBinary();
        if (!QDir().mkpath(dir) || exe.isEmpty() || !QDir::isAbsolutePath(exe)
            || Fmt::hasControlChars(exe)) {
            result.errorText = QStringLiteral("cannot prepare the launcher folder or locate FUP");
            return result;
        }
        QString handlerErr;
        if (!ensureUrlHandler(dir, exe, &handlerErr))
            qWarning() << "native launchers: URL handler not registered:" << handlerErr;
        const QString base = homeBaseName(deviceId);
        const QString path = dir + QLatin1Char('/') + base + QStringLiteral(".desktop");
        if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
            QByteArray existing;
            QString dev, pkg;
            if (!readSmallFile(path, &existing) || !Fmt::parseDesktopMarker(existing, &dev, &pkg)
                || dev != deviceId || pkg != homeMarkerPkg()) {
                result.errorText = QStringLiteral("not replacing foreign file ") + path;
                return result;
            }
        }
        const QString name = resolveDeviceName(deviceId, deviceName);
        Fmt::DesktopEntry entry;
        entry.name = QCoreApplication::translate("NativeLauncherWriter", "Apps of %1",
                                                 "launcher.home.name").arg(name);
        entry.exePath = exe;
        entry.url = homeUrl(deviceId);
        entry.iconPath = copyIcon(iconPath, base);
        entry.deviceId = deviceId;
        entry.pkgId = homeMarkerPkg();
        if (!writeFile(path, Fmt::buildDesktopEntry(entry))) {
            result.errorText = QStringLiteral("cannot write ") + path;
            return result;
        }
        result.failed = 0;
        result.succeeded = 1;
        return result;
    }

    NativeLauncherResult removeHomeLauncher(const QString &deviceId) override
    {
        NativeLauncherResult result;
        if (!hasHomeLauncher(deviceId))
            return result;
        const QString base = homeBaseName(deviceId);
        if (QFile::remove(applicationsDir() + QLatin1Char('/') + base + QStringLiteral(".desktop"))) {
            ++result.succeeded;
            QFile::remove(iconsDir() + QLatin1Char('/') + base + QStringLiteral(".png"));
        } else {
            ++result.failed;
        }
        const QDir dir(applicationsDir());
        bool others = false;
        for (const QString &name : dir.entryList({QStringLiteral("fup-*.desktop")},
                                                 QDir::Files | QDir::NoSymLinks)) {
            QByteArray content;
            QString dev, pkg;
            if (name != QLatin1String(kHandlerFile) && readSmallFile(dir.filePath(name), &content)
                && Fmt::parseDesktopMarker(content, &dev, &pkg)) {
                others = true;
                break;
            }
        }
        if (!others)
            removeUrlHandler(dir.path());
        QDir().rmdir(iconsDir());
        QDir().rmdir(dataHome() + QStringLiteral("/fup"));
        return result;
    }

    bool hasHomeLauncher(const QString &deviceId) const override
    {
        const QString path = applicationsDir() + QLatin1Char('/') + homeBaseName(deviceId)
                             + QStringLiteral(".desktop");
        QByteArray content;
        QString dev, pkg;
        return readSmallFile(path, &content) && Fmt::parseDesktopMarker(content, &dev, &pkg)
               && dev == deviceId && pkg == homeMarkerPkg();
    }

private:
    // True when the launcher file exists, is a regular file and carries our marker.
    static bool isOwn(const QString &deviceId, const QString &pkgId)
    {
        const QString path = applicationsDir() + QLatin1Char('/') + baseName(deviceId, pkgId)
                             + QStringLiteral(".desktop");
        QByteArray content;
        QString dev, pkg;
        return readSmallFile(path, &content) && Fmt::parseDesktopMarker(content, &dev, &pkg)
               && dev == deviceId && pkg == pkgId;
    }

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

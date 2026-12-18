#include "native_launcher_writer.h"
#include "native_launcher_format.h"

#ifdef Q_OS_MAC

#include "mac_effects.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDebug>
#include <QHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QXmlStreamWriter>

namespace {

const char kMarkerFile[] = "Contents/Resources/fup_launcher.txt";
// Marker kept inside every device folder: it is what ties the folder to a device id, so the
// folder can be found (and renamed) whatever its display name is.
const char kFolderMarkerFile[] = ".fup_device";
// Hidden file Finder keeps inside a folder with a custom icon ("Icon" + carriage return).
const char kFolderIconFile[] = "Icon\r";
const qint64 kMaxIconSourceBytes = 8 * 1024 * 1024;
const int kMaxIconSourceSide = 8192;

// ~/Applications/Apps de FUP : one sub-folder per device, one .app per launcher.
// Never the system-wide /Applications. The Spanish name is the product's folder name and is
// intentionally not translated (a language change must not orphan the folder).
QString launchersRoot()
{
    return QDir::homePath() + QStringLiteral("/Applications/Apps de FUP");
}

// Where FUP 1.1.0 and earlier wrote launchers (flat, no device folders).
QString legacyRoot()
{
    return QDir::homePath() + QStringLiteral("/Applications/FUP");
}

bool isValidDeviceId(const QString &id)
{
    return !id.isEmpty() && id.size() <= 256 && !NativeLauncherFormat::hasControlChars(id);
}

// Renames a path; a case-only change goes through a temporary name because the default
// macOS file system is case-insensitive and would report the target as existing.
bool renamePath(const QString &from, const QString &to)
{
    if (from == to)
        return true;
    if (from.compare(to, Qt::CaseInsensitive) == 0) {
        const QString tmp = from + QStringLiteral(".fup_tmp");
        return !QFileInfo::exists(tmp) && QDir().rename(from, tmp) && QDir().rename(tmp, to);
    }
    return QDir().rename(from, to);
}

// Runs a tool with an argument list (no shell involved).
bool runTool(const QString &program, const QStringList &args, QString *error)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(20000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
        if (error)
            *error = program + QStringLiteral(" failed: ")
                     + QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        p.kill();
        return false;
    }
    return true;
}

// Builds icon.icns from the PNG the phone sent. The source is padded to a centered
// transparent square first, so a wide or tall PNG is never stretched.
bool buildIcns(const QString &srcPng, const QString &icnsPath, QString *error)
{
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        *error = QStringLiteral("no temporary directory");
        return false;
    }
    const QFileInfo srcInfo(srcPng);
    if (!srcInfo.isFile() || srcInfo.size() <= 0 || srcInfo.size() > kMaxIconSourceBytes) {
        *error = QStringLiteral("icon source missing or too large");
        return false;
    }
    const QImage original(srcPng);
    if (original.isNull() || original.width() > kMaxIconSourceSide
        || original.height() > kMaxIconSourceSide) {
        *error = QStringLiteral("icon source unreadable");
        return false;
    }
    const QImage square = NativeLauncherWriter::squaredIcon(original);
    const QString squarePng = tmp.path() + QStringLiteral("/square.png");
    if (!square.save(squarePng, "PNG")) {
        *error = QStringLiteral("cannot write squared icon");
        return false;
    }
    const QString iconset = tmp.path() + QStringLiteral("/icon.iconset");
    if (!QDir().mkpath(iconset)) {
        *error = QStringLiteral("cannot create iconset");
        return false;
    }
    struct Entry { int px; const char *name; };
    static const Entry entries[] = {
        {16, "icon_16x16.png"},     {32, "icon_16x16@2x.png"},
        {32, "icon_32x32.png"},     {64, "icon_32x32@2x.png"},
        {128, "icon_128x128.png"},  {256, "icon_128x128@2x.png"},
        {256, "icon_256x256.png"},  {512, "icon_256x256@2x.png"},
        {512, "icon_512x512.png"},  {1024, "icon_512x512@2x.png"},
    };
    for (const Entry &e : entries) {
        const QString px = QString::number(e.px);
        if (!runTool(QStringLiteral("/usr/bin/sips"),
                     {QStringLiteral("-s"), QStringLiteral("format"), QStringLiteral("png"),
                      QStringLiteral("-z"), px, px, squarePng,
                      QStringLiteral("--out"), iconset + QLatin1Char('/') + QLatin1String(e.name)},
                     error))
            return false;
    }
    return runTool(QStringLiteral("/usr/bin/iconutil"),
                   {QStringLiteral("-c"), QStringLiteral("icns"), iconset,
                    QStringLiteral("-o"), icnsPath},
                   error);
}

QString bundleIdFor(const QString &pkgKey, const QString &deviceId)
{
    if (pkgKey == NativeLauncherWriter::homeMarkerPkg())
        return QStringLiteral("org.santech.fup.home.")
               + NativeLauncherFormat::sanitizeIdComponent(deviceId).replace(QLatin1Char('_'), QLatin1Char('-'));
    QString id = pkgKey;
    id.replace(QLatin1Char('_'), QLatin1Char('-'));
    return QStringLiteral("org.santech.fup.launcher.") + id;
}

bool writeInfoPlist(const QString &path, const QString &name, const QString &bundleId, bool hasIcon)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QXmlStreamWriter w(&f);
    w.setAutoFormatting(true);
    w.writeStartDocument(QStringLiteral("1.0"));
    w.writeDTD(QStringLiteral("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                              "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"));
    w.writeStartElement(QStringLiteral("plist"));
    w.writeAttribute(QStringLiteral("version"), QStringLiteral("1.0"));
    w.writeStartElement(QStringLiteral("dict"));
    auto str = [&w](const char *key, const QString &value) {
        w.writeTextElement(QStringLiteral("key"), QLatin1String(key));
        w.writeTextElement(QStringLiteral("string"), value);
    };
    str("CFBundleExecutable", QStringLiteral("launch"));
    str("CFBundleIdentifier", bundleId);
    str("CFBundleName", name);
    str("CFBundleDisplayName", name);
    str("CFBundlePackageType", QStringLiteral("APPL"));
    str("CFBundleVersion", QStringLiteral("1"));
    str("CFBundleShortVersionString", QStringLiteral("1.0"));
    if (hasIcon)
        str("CFBundleIconFile", QStringLiteral("icon"));
    w.writeTextElement(QStringLiteral("key"), QStringLiteral("LSUIElement"));
    w.writeEmptyElement(QStringLiteral("true"));
    w.writeEndElement(); // dict
    w.writeEndElement(); // plist
    w.writeEndDocument();
    return !w.hasError() && f.error() == QFile::NoError;
}

// The phone controls both values, so they only ever appear percent-encoded inside single quotes.
bool writeLaunchScript(const QString &path, const QString &url)
{
    QString quoted = url;
    quoted.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    // Run FUP itself with the link (a running instance receives it): no Launch Services prompt
    // about which app opens fup://. `open` stays as the fallback when FUP moved.
    QString exe = QCoreApplication::applicationFilePath();
    exe.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    const QByteArray script = QByteArray("#!/bin/sh\nU='") + quoted.toUtf8() + "'\nE='" + exe.toUtf8()
        + "'\n[ -x \"$E\" ] && exec \"$E\" \"$U\"\nexec /usr/bin/open \"$U\"\n";
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate) || f.write(script) != script.size())
        return false;
    f.close();
    return f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                            | QFileDevice::ReadGroup | QFileDevice::ExeGroup
                            | QFileDevice::ReadOther | QFileDevice::ExeOther);
}

struct Marker { QString deviceId; QString pkgId; };

bool readMarker(const QString &bundlePath, Marker *m)
{
    QFile f(bundlePath + QLatin1Char('/') + QLatin1String(kMarkerFile));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QList<QByteArray> lines = f.readAll().split('\n');
    if (lines.size() < 3 || lines.first() != "fup-launcher-v1")
        return false;
    m->deviceId = QString::fromUtf8(lines.at(1));
    m->pkgId = QString::fromUtf8(lines.at(2));
    return true;
}

bool writeMarker(const QString &bundlePath, const QString &deviceId, const QString &pkgKey)
{
    QFile f(bundlePath + QLatin1Char('/') + QLatin1String(kMarkerFile));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    // Device ids are adb serials; control characters are rejected before this point.
    f.write("fup-launcher-v1\n" + deviceId.toUtf8() + "\n" + pkgKey.toUtf8() + "\n");
    return true;
}

// Device folder marker: "fup-device-v1\n<deviceId>\n<display name>\n".
bool readFolderMarker(const QString &folder, QString *deviceId)
{
    const QFileInfo fi(folder);
    if (!fi.isDir() || fi.isSymLink())
        return false;
    QFile f(folder + QLatin1Char('/') + QLatin1String(kFolderMarkerFile));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QList<QByteArray> lines = f.read(4096).split('\n');
    if (lines.size() < 2 || lines.first() != "fup-device-v1" || lines.at(1).isEmpty())
        return false;
    *deviceId = QString::fromUtf8(lines.at(1));
    return true;
}

bool writeFolderMarker(const QString &folder, const QString &deviceId, const QString &name)
{
    QFile f(folder + QLatin1Char('/') + QLatin1String(kFolderMarkerFile));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QString oneLine = name;
    oneLine.replace(QLatin1Char('\n'), QLatin1Char(' '));
    f.write("fup-device-v1\n" + deviceId.toUtf8() + "\n" + oneLine.toUtf8() + "\n");
    return true;
}

// Folder (under the root) tied to this device by its marker; "" when there is none.
QString findDeviceFolder(const QString &deviceId)
{
    const QDir root(launchersRoot());
    const QStringList dirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QString &name : dirs) {
        QString id;
        if (readFolderMarker(root.filePath(name), &id) && id == deviceId)
            return root.filePath(name);
    }
    return QString();
}

// Folder name for a device: the sanitized display name, or the id when the name is empty;
// when that name is taken by something that is not this device's folder, a short id suffix
// (then the whole id, then a counter) keeps both apart. Existing folders of this device are
// reused as they are.
QString pickDeviceFolderName(const QString &deviceId, const QString &displayName)
{
    const QString root = launchersRoot();
    QString base = NativeLauncherWriter::sanitizeFileName(displayName);
    const QString safeId = NativeLauncherFormat::sanitizeIdComponent(deviceId);
    if (base.isEmpty())
        base = safeId.isEmpty() ? QStringLiteral("device") : safeId;
    auto usable = [&](const QString &candidate) {
        const QString path = root + QLatin1Char('/') + candidate;
        if (!QFileInfo::exists(path) && !QFileInfo(path).isSymLink())
            return true;
        QString id;
        return readFolderMarker(path, &id) && id == deviceId;
    };
    if (usable(base))
        return base;
    const QString shortId = safeId.right(6);
    const QString withShort = base + QStringLiteral(" (") + shortId + QLatin1Char(')');
    if (usable(withShort))
        return withShort;
    const QString withFull = base + QStringLiteral(" (") + safeId + QLatin1Char(')');
    if (usable(withFull))
        return withFull;
    for (int i = 2; i < 100; ++i) {
        const QString numbered = withShort + QLatin1Char(' ') + QString::number(i);
        if (usable(numbered))
            return numbered;
    }
    return QString();
}

// Folder of this device, created (with its marker) when missing.
QString ensureDeviceFolder(const QString &deviceId, const QString &displayName, QString *error)
{
    const QString existing = findDeviceFolder(deviceId);
    if (!existing.isEmpty())
        return existing;
    const QString name = pickDeviceFolderName(deviceId, displayName);
    if (name.isEmpty()) {
        *error = QStringLiteral("no free folder name for the device");
        return QString();
    }
    const QString path = launchersRoot() + QLatin1Char('/') + name;
    if (!QDir().mkpath(path)) {
        *error = QStringLiteral("cannot create ") + path;
        return QString();
    }
    if (!writeFolderMarker(path, deviceId, displayName)) {
        QDir().rmdir(path);
        *error = QStringLiteral("cannot write the device folder marker");
        return QString();
    }
    return path;
}

// Removes the device folder when only FUP's own files remain in it, then the root when it
// is empty. Anything else in there (apps FUP did not create, user files) keeps the folder.
void cleanupFolders(const QString &deviceFolder)
{
    auto onlyOurs = [](const QString &dir, const QStringList &ours) {
        const QStringList all = QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::System
                                                    | QDir::NoDotAndDotDot);
        for (const QString &n : all) {
            if (!ours.contains(n))
                return false;
        }
        return true;
    };
    if (!deviceFolder.isEmpty() && QFileInfo(deviceFolder).isDir()
        && !QFileInfo(deviceFolder).isSymLink()
        && onlyOurs(deviceFolder, {QString::fromLatin1(kFolderMarkerFile), QStringLiteral(".DS_Store"),
                                   QString::fromLatin1(kFolderIconFile)})) {
        QFile::remove(deviceFolder + QLatin1Char('/') + QLatin1String(kFolderMarkerFile));
        QFile::remove(deviceFolder + QStringLiteral("/.DS_Store"));
        QFile::remove(deviceFolder + QLatin1Char('/') + QLatin1String(kFolderIconFile));
        QDir().rmdir(deviceFolder);
    }
    const QString root = launchersRoot();
    if (QFileInfo(root).isDir() && !QFileInfo(root).isSymLink()
        && onlyOurs(root, {QStringLiteral(".DS_Store"), QString::fromLatin1(kFolderIconFile)})) {
        QFile::remove(root + QStringLiteral("/.DS_Store"));
        QFile::remove(root + QLatin1Char('/') + QLatin1String(kFolderIconFile));
        QDir().rmdir(root);
    }
}

// Defence in depth: the caller validates with Device::isValidPackageId as well.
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

// Bundles in folder carrying our marker for exactly this device and package key (no symlinks).
// An empty pkgKey matches every launcher of the device except the Home one.
QStringList findOwnBundles(const QString &folder, const QString &deviceId, const QString &pkgKey)
{
    QStringList found;
    const QDir dir(folder);
    const QStringList bundles = dir.entryList({QStringLiteral("*.app")},
                                              QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
    for (const QString &name : bundles) {
        const QString path = dir.filePath(name);
        Marker m;
        if (!readMarker(path, &m) || m.deviceId != deviceId)
            continue;
        if (pkgKey.isEmpty() ? m.pkgId != NativeLauncherWriter::homeMarkerPkg() : m.pkgId == pkgKey)
            found.append(path);
    }
    return found;
}

bool ownedByOther(const QString &folder, const QString &name, const QString &deviceId,
                  const QString &pkgKey)
{
    const QString path = folder + QLatin1Char('/') + name + QStringLiteral(".app");
    if (!QFileInfo::exists(path))
        return false;
    Marker m;
    // An app we did not write must never be replaced.
    if (!readMarker(path, &m))
        return true;
    return m.deviceId != deviceId || m.pkgId != pkgKey;
}

// Everything that differs between an app launcher and the Home launcher.
struct BundleSpec {
    QString pkgKey;      // pkg id, or homeMarkerPkg()
    QString label;       // text the file name derives from
    QString fallback;    // file name when the label sanitizes to nothing
    QString suffixHint;  // second candidate: "Label (hint)"
    QString iconPath;
    QString url;
};

bool createBundle(const QString &folder, const QString &deviceId, const BundleSpec &spec,
                  QSet<QString> *usedNames, QString *error)
{
    QString base = NativeLauncherWriter::sanitizeFileName(spec.label);
    if (base.isEmpty())
        base = spec.fallback;
    // Candidates, most readable first: "Label", "Label (hint)", "Label (hint - device)".
    // A candidate is usable when it is free, or it is our own bundle for this very
    // device and key. A bundle of another device (or not ours) is never replaced.
    const QString safeDevice = NativeLauncherFormat::sanitizeIdComponent(deviceId);
    const QStringList candidates = {
        base,
        base + QStringLiteral(" (") + spec.suffixHint + QLatin1Char(')'),
        base + QStringLiteral(" (") + spec.suffixHint + QStringLiteral(" - ") + safeDevice
            + QLatin1Char(')')};
    QString name;
    for (const QString &candidate : candidates) {
        if (usedNames->contains(candidate.toLower())
            || ownedByOther(folder, candidate, deviceId, spec.pkgKey))
            continue;
        name = candidate;
        break;
    }
    if (name.isEmpty()) {
        *error = QStringLiteral("no free launcher name for ") + spec.fallback;
        return false;
    }
    usedNames->insert(name.toLower());

    const QString bundle = folder + QLatin1Char('/') + name + QStringLiteral(".app");
    if (QFileInfo::exists(bundle)) {
        Marker existing;
        // Never delete something FUP did not create, nor a bundle of another device.
        if (!readMarker(bundle, &existing) || existing.deviceId != deviceId
            || QFileInfo(bundle).isSymLink() || !QDir(bundle).removeRecursively()) {
            *error = QStringLiteral("cannot replace ") + bundle;
            return false;
        }
    }
    const QString macos = bundle + QStringLiteral("/Contents/MacOS");
    const QString resources = bundle + QStringLiteral("/Contents/Resources");
    if (!QDir().mkpath(macos) || !QDir().mkpath(resources)) {
        *error = QStringLiteral("cannot create bundle folders");
        return false;
    }
    bool hasIcon = false;
    if (!spec.iconPath.isEmpty() && QFileInfo::exists(spec.iconPath)) {
        QString iconErr;
        hasIcon = buildIcns(spec.iconPath, resources + QStringLiteral("/icon.icns"), &iconErr);
        if (!hasIcon)
            qWarning() << "native launcher icon skipped for" << spec.fallback << iconErr;
    }
    if (!writeInfoPlist(bundle + QStringLiteral("/Contents/Info.plist"), name,
                        bundleIdFor(spec.pkgKey, deviceId), hasIcon)
        || !writeLaunchScript(macos + QStringLiteral("/launch"), spec.url)
        || !writeMarker(bundle, deviceId, spec.pkgKey)) {
        QDir(bundle).removeRecursively();
        *error = QStringLiteral("cannot write bundle files");
        return false;
    }
    return true;
}

BundleSpec appSpec(const QString &deviceId, const NativeLauncherSpec &app)
{
    BundleSpec b;
    b.pkgKey = app.pkgId;
    b.label = app.label;
    b.fallback = app.pkgId;
    b.suffixHint = app.pkgId;
    b.iconPath = app.iconPath;
    b.url = NativeLauncherWriter::launchUrl(deviceId, app.pkgId);
    return b;
}

QString homeLabel(const QString &deviceName)
{
    return QCoreApplication::translate("NativeLauncherWriter", "Apps of %1", "launcher.home.name")
        .arg(deviceName);
}

class MacNativeLauncherWriter : public NativeLauncherWriter
{
public:
    bool isSupported() const override { return true; }

    NativeLauncherResult createLaunchers(const QString &deviceId,
                                         const QList<NativeLauncherSpec> &apps) override
    {
        NativeLauncherResult result;
        QString err;
        QString specName;
        for (const NativeLauncherSpec &a : apps) {
            if (!a.deviceName.trimmed().isEmpty()) {
                specName = a.deviceName;
                break;
            }
        }
        const QString folder = prepareFolder(deviceId, specName, &err);
        if (folder.isEmpty()) {
            result.failed = apps.size();
            result.errorText = err;
            return result;
        }
        QSet<QString> usedNames;
        for (const NativeLauncherSpec &app : apps) {
            if (!isValidPackage(app.pkgId)) {
                ++result.failed;
                result.errorText = QStringLiteral("invalid package id");
                continue;
            }
            if (createBundle(folder, deviceId, appSpec(deviceId, app), &usedNames, &err)) {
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
        const QString folder = findDeviceFolder(deviceId);
        if (folder.isEmpty())
            return result;
        // Only bundles FUP wrote for this device; the Home launcher and anything else stay.
        for (const QString &path : findOwnBundles(folder, deviceId, QString())) {
            if (QDir(path).removeRecursively())
                ++result.succeeded;
            else
                ++result.failed;
        }
        cleanupFolders(folder);
        return result;
    }

    NativeLauncherResult createLauncher(const QString &deviceId,
                                        const NativeLauncherSpec &spec) override
    {
        NativeLauncherResult result;
        if (!isValidPackage(spec.pkgId)) {
            result.failed = 1;
            result.errorText = QStringLiteral("invalid package id");
            return result;
        }
        QString err;
        const QString folder = prepareFolder(deviceId, spec.deviceName, &err);
        if (folder.isEmpty()) {
            result.failed = 1;
            result.errorText = err;
            return result;
        }
        // Drop our own bundle for this app first so a renamed label leaves no duplicate.
        for (const QString &path : findOwnBundles(folder, deviceId, spec.pkgId))
            QDir(path).removeRecursively();
        QSet<QString> usedNames;
        if (createBundle(folder, deviceId, appSpec(deviceId, spec), &usedNames, &err)) {
            result.succeeded = 1;
        } else {
            result.failed = 1;
            result.errorText = err;
        }
        return result;
    }

    NativeLauncherResult removeLauncher(const QString &deviceId, const QString &pkgId) override
    {
        NativeLauncherResult result;
        if (!isValidPackage(pkgId))
            return result;
        const QString folder = findDeviceFolder(deviceId);
        if (folder.isEmpty())
            return result;
        for (const QString &path : findOwnBundles(folder, deviceId, pkgId)) {
            if (QDir(path).removeRecursively())
                ++result.succeeded;
            else
                ++result.failed;
        }
        cleanupFolders(folder);
        return result;
    }

    bool hasLauncher(const QString &deviceId, const QString &pkgId) const override
    {
        if (!isValidPackage(pkgId))
            return false;
        const QString folder = findDeviceFolder(deviceId);
        return !folder.isEmpty() && !findOwnBundles(folder, deviceId, pkgId).isEmpty();
    }

    NativeLauncherResult renameDevice(const QString &deviceId, const QString &newName) override
    {
        NativeLauncherResult result;
        const QString folder = findDeviceFolder(deviceId);
        if (folder.isEmpty())
            return result;  // nothing of ours for this device
        const QString wanted = pickDeviceFolderName(deviceId, newName);
        if (wanted.isEmpty()) {
            result.failed = 1;
            result.errorText = QStringLiteral("no free folder name for the device");
            return result;
        }
        QString current = folder;
        const QString target = launchersRoot() + QLatin1Char('/') + wanted;
        if (QFileInfo(folder).fileName() != wanted) {
            if (!renamePath(folder, target)) {
                result.failed = 1;
                result.errorText = QStringLiteral("cannot rename the device folder");
                return result;
            }
            current = target;
        }
        writeFolderMarker(current, deviceId, newName);
        // The Home launcher carries the device name: rename its bundle and plist.
        const QStringList homes = findOwnBundles(current, deviceId, homeMarkerPkg());
        for (const QString &home : homes) {
            QString err;
            if (!renameHome(current, home, deviceId, newName, &err)) {
                ++result.failed;
                result.errorText = err;
            }
        }
        ++result.succeeded;
        return result;
    }

    void updateFolderIcons(const QString &deviceId, const QImage &deviceIcon) override
    {
        // Root: the FUP glyph, engraved. Written once per run (it also replaces older icons).
        const QString root = launchersRoot();
        static bool rootDone = false;
        if (!rootDone && QFileInfo(root).isDir() && !QFileInfo(root).isSymLink()) {
            const QImage glyph(QStringLiteral(":/folder_glyph"));
            const QImage phone(QStringLiteral(":/folder_glyph_phone"));
            if (!glyph.isNull() && mac_effects::setFolderIcon(root, glyph, 0.62, 0.42, true, phone))
                rootDone = true;
            else
                qWarning() << "could not set the icon of" << root;
        }
        // Device folder: the device icon, rewritten only when the image changed.
        const QString folder = findDeviceFolder(deviceId);
        if (folder.isEmpty() || deviceIcon.isNull())
            return;
        const QImage square = squaredIcon(deviceIcon);
        QImage argb = square.convertToFormat(QImage::Format_ARGB32);
        const QByteArray digest = QCryptographicHash::hash(
            QByteArray::fromRawData(reinterpret_cast<const char *>(argb.constBits()), argb.sizeInBytes()),
            QCryptographicHash::Sha1).toHex();
        static QHash<QString, QByteArray> applied;
        const bool hasIcon = QFileInfo::exists(folder + QLatin1Char('/') + QLatin1String(kFolderIconFile));
        if (hasIcon && applied.value(folder) == digest)
            return;
        if (mac_effects::setFolderIcon(folder, square))
            applied.insert(folder, digest);
        else
            qWarning() << "could not set the icon of" << folder;
    }

    NativeLauncherResult migrateLegacyLaunchers(const QString &deviceId,
                                                const QString &deviceName) override
    {
        NativeLauncherResult result;
        const QString legacy = legacyRoot();
        const QFileInfo li(legacy);
        if (!li.isDir() || li.isSymLink() || !isValidDeviceId(deviceId))
            return result;
        const QDir dir(legacy);
        QStringList mine;
        for (const QString &name : dir.entryList({QStringLiteral("*.app")},
                                                 QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            Marker m;
            // Only bundles that carry the FUP marker for this device are ever moved.
            if (readMarker(dir.filePath(name), &m) && m.deviceId == deviceId && isValidPackage(m.pkgId))
                mine.append(name);
        }
        if (mine.isEmpty())
            return result;
        QString err;
        const QString folder = prepareFolder(deviceId, resolveDeviceName(deviceId, deviceName), &err);
        if (folder.isEmpty()) {
            result.failed = mine.size();
            result.errorText = err;
            return result;
        }
        for (const QString &name : mine) {
            const QString from = dir.filePath(name);
            Marker m;
            readMarker(from, &m);
            // A same-named bundle already in the new folder is never overwritten.
            QString to = folder + QLatin1Char('/') + name;
            if (QFileInfo::exists(to)) {
                to = folder + QLatin1Char('/') + QFileInfo(name).completeBaseName() + QStringLiteral(" (")
                     + m.pkgId + QStringLiteral(").app");
                if (QFileInfo::exists(to)) {
                    ++result.failed;
                    result.errorText = QStringLiteral("target exists for ") + name;
                    continue;
                }
            }
            if (QDir().rename(from, to))
                ++result.succeeded;
            else
                ++result.failed;
        }
        QDir().rmdir(legacy);  // only when empty
        return result;
    }

    NativeLauncherResult createHomeLauncher(const QString &deviceId, const QString &deviceName,
                                            const QString &iconPath) override
    {
        NativeLauncherResult result;
        QString err;
        const QString name = resolveDeviceName(deviceId, deviceName);
        const QString folder = prepareFolder(deviceId, name, &err);
        if (folder.isEmpty()) {
            result.failed = 1;
            result.errorText = err;
            return result;
        }
        for (const QString &path : findOwnBundles(folder, deviceId, homeMarkerPkg()))
            QDir(path).removeRecursively();
        BundleSpec b;
        b.pkgKey = homeMarkerPkg();
        b.label = homeLabel(name);
        b.fallback = QStringLiteral("home");
        b.suffixHint = QStringLiteral("home");
        b.iconPath = iconPath;
        b.url = homeUrl(deviceId);
        QSet<QString> usedNames;
        if (createBundle(folder, deviceId, b, &usedNames, &err)) {
            result.succeeded = 1;
        } else {
            result.failed = 1;
            result.errorText = err;
        }
        return result;
    }

    NativeLauncherResult removeHomeLauncher(const QString &deviceId) override
    {
        NativeLauncherResult result;
        const QString folder = findDeviceFolder(deviceId);
        if (folder.isEmpty())
            return result;
        for (const QString &path : findOwnBundles(folder, deviceId, homeMarkerPkg())) {
            if (QDir(path).removeRecursively())
                ++result.succeeded;
            else
                ++result.failed;
        }
        cleanupFolders(folder);
        return result;
    }

    bool hasHomeLauncher(const QString &deviceId) const override
    {
        const QString folder = findDeviceFolder(deviceId);
        return !folder.isEmpty() && !findOwnBundles(folder, deviceId, homeMarkerPkg()).isEmpty();
    }

private:
    // Validates the id, creates the root and the device folder.
    QString prepareFolder(const QString &deviceId, const QString &specName, QString *error) const
    {
        if (!isValidDeviceId(deviceId)) {
            *error = QStringLiteral("invalid device id");
            return QString();
        }
        return ensureDeviceFolder(deviceId, resolveDeviceName(deviceId, specName), error);
    }

    static bool renameHome(const QString &folder, const QString &bundle, const QString &deviceId,
                           const QString &deviceName, QString *error)
    {
        QString base = sanitizeFileName(homeLabel(deviceName));
        if (base.isEmpty())
            base = QStringLiteral("home");
        QString name = base;
        if (ownedByOther(folder, name, deviceId, homeMarkerPkg())
            || (QFileInfo::exists(folder + QLatin1Char('/') + name + QStringLiteral(".app"))
                && QFileInfo(bundle).fileName().compare(name + QStringLiteral(".app"), Qt::CaseInsensitive) != 0))
            name = base + QStringLiteral(" (home)");
        const QString target = folder + QLatin1Char('/') + name + QStringLiteral(".app");
        if (QFileInfo(bundle).fileName() != name + QStringLiteral(".app") && !renamePath(bundle, target)) {
            *error = QStringLiteral("cannot rename the Home launcher");
            return false;
        }
        const bool hasIcon = QFileInfo::exists(target + QStringLiteral("/Contents/Resources/icon.icns"));
        if (!writeInfoPlist(target + QStringLiteral("/Contents/Info.plist"), name,
                            bundleIdFor(homeMarkerPkg(), deviceId), hasIcon)) {
            *error = QStringLiteral("cannot update the Home launcher");
            return false;
        }
        return true;
    }
};

} // namespace

std::unique_ptr<NativeLauncherWriter> NativeLauncherWriter::create()
{
    return std::make_unique<MacNativeLauncherWriter>();
}

#endif // Q_OS_MAC

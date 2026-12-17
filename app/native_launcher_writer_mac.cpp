#include "native_launcher_writer.h"
#include "native_launcher_format.h"

#ifdef Q_OS_MAC

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QXmlStreamWriter>

namespace {

const char kMarkerFile[] = "Contents/Resources/fup_launcher.txt";

QString launchersRoot()
{
    // ~/Applications/FUP, never the system-wide /Applications.
    return QDir::homePath() + QStringLiteral("/Applications/FUP");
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

// Builds icon.icns from the PNG the phone sent.
bool buildIcns(const QString &srcPng, const QString &icnsPath, QString *error)
{
    QTemporaryDir tmp;
    if (!tmp.isValid()) {
        *error = QStringLiteral("no temporary directory");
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
                      QStringLiteral("-z"), px, px, srcPng,
                      QStringLiteral("--out"), iconset + QLatin1Char('/') + QLatin1String(e.name)},
                     error))
            return false;
    }
    return runTool(QStringLiteral("/usr/bin/iconutil"),
                   {QStringLiteral("-c"), QStringLiteral("icns"), iconset,
                    QStringLiteral("-o"), icnsPath},
                   error);
}

QString bundleIdFor(const QString &pkgId)
{
    QString id = pkgId;
    id.replace(QLatin1Char('_'), QLatin1Char('-'));
    return QStringLiteral("org.santech.fup.launcher.") + id;
}

bool writeInfoPlist(const QString &path, const QString &name, const QString &pkgId, bool hasIcon)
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
    str("CFBundleIdentifier", bundleIdFor(pkgId));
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
    if (lines.size() < 2 || lines.first() != "fup-launcher-v1")
        return false;
    if (lines.size() < 3)
        return false;
    m->deviceId = QString::fromUtf8(lines.at(1));
    m->pkgId = QString::fromUtf8(lines.at(2));
    return true;
}

bool writeMarker(const QString &bundlePath, const QString &deviceId, const QString &pkgId)
{
    QFile f(bundlePath + QLatin1Char('/') + QLatin1String(kMarkerFile));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    // Device ids are adb serials; a newline in one would only make the marker unreadable.
    f.write("fup-launcher-v1\n" + deviceId.toUtf8() + "\n" + pkgId.toUtf8() + "\n");
    return true;
}

class MacNativeLauncherWriter : public NativeLauncherWriter
{
public:
    bool isSupported() const override { return true; }

    NativeLauncherResult createLaunchers(const QString &deviceId,
                                         const QList<NativeLauncherSpec> &apps) override
    {
        NativeLauncherResult result;
        const QString root = launchersRoot();
        if (!QDir().mkpath(root)) {
            result.failed = apps.size();
            result.errorText = QStringLiteral("cannot create ") + root;
            return result;
        }
        QSet<QString> usedNames;
        for (const NativeLauncherSpec &app : apps) {
            QString err;
            if (createOne(root, deviceId, app, &usedNames, &err)) {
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
        const QString root = launchersRoot();
        const QDir dir(root);
        const QStringList bundles = dir.entryList({QStringLiteral("*.app")},
                                                  QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString &name : bundles) {
            const QString path = dir.filePath(name);
            if (QFileInfo(path).isSymLink())
                continue;
            Marker m;
            // Only bundles FUP wrote for this device; anything else in the folder is left alone.
            if (!readMarker(path, &m) || m.deviceId != deviceId)
                continue;
            if (QDir(path).removeRecursively())
                ++result.succeeded;
            else
                ++result.failed;
        }
        // Drop the folder only when it is empty, so ~/Applications stays as it was.
        QDir().rmdir(root);
        return result;
    }

private:
    static bool createOne(const QString &root, const QString &deviceId, const NativeLauncherSpec &app,
                          QSet<QString> *usedNames, QString *error)
    {
        if (!isValidPackage(app.pkgId)) {
            *error = QStringLiteral("invalid package id");
            return false;
        }
        QString base = sanitizeFileName(app.label);
        if (base.isEmpty())
            base = app.pkgId;
        // Candidates, most readable first: "Label", "Label (pkg)", "Label (pkg - device)".
        // A candidate is usable when it is free, or it is our own bundle for this very
        // device and package. A bundle of another device (or not ours) is never replaced.
        const QString safeDevice = NativeLauncherFormat::sanitizeIdComponent(deviceId);
        const QStringList candidates = {
            base,
            base + QStringLiteral(" (") + app.pkgId + QLatin1Char(')'),
            base + QStringLiteral(" (") + app.pkgId + QStringLiteral(" - ") + safeDevice
                + QLatin1Char(')')};
        QString name;
        for (const QString &candidate : candidates) {
            if (usedNames->contains(candidate.toLower()) || ownedByOther(root, candidate, deviceId, app.pkgId))
                continue;
            name = candidate;
            break;
        }
        if (name.isEmpty()) {
            *error = QStringLiteral("no free launcher name for ") + app.pkgId;
            return false;
        }
        usedNames->insert(name.toLower());

        const QString bundle = root + QLatin1Char('/') + name + QStringLiteral(".app");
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
        if (QFileInfo::exists(app.iconPath)) {
            QString iconErr;
            hasIcon = buildIcns(app.iconPath, resources + QStringLiteral("/icon.icns"), &iconErr);
            if (!hasIcon)
                qWarning() << "native launcher icon skipped for" << app.pkgId << iconErr;
        }
        if (!writeInfoPlist(bundle + QStringLiteral("/Contents/Info.plist"), name, app.pkgId, hasIcon)
            || !writeLaunchScript(macos + QStringLiteral("/launch"), launchUrl(deviceId, app.pkgId))
            || !writeMarker(bundle, deviceId, app.pkgId)) {
            QDir(bundle).removeRecursively();
            *error = QStringLiteral("cannot write bundle files");
            return false;
        }
        return true;
    }

    // Defence in depth: the caller validates with Device::isValidPackageId as well.
    static bool isValidPackage(const QString &pkg)
    {
        if (pkg.isEmpty() || pkg.size() > 255 || !pkg.contains(QLatin1Char('.')))
            return false;
        for (const QChar c : pkg) {
            if (!(c.isLetterOrNumber() && c.unicode() < 128) && c != QLatin1Char('.') && c != QLatin1Char('_'))
                return false;
        }
        return true;
    }

    static bool ownedByOther(const QString &root, const QString &name, const QString &deviceId,
                             const QString &pkgId)
    {
        const QString path = root + QLatin1Char('/') + name + QStringLiteral(".app");
        if (!QFileInfo::exists(path))
            return false;
        Marker m;
        // An app we did not write must never be replaced.
        if (!readMarker(path, &m))
            return true;
        return m.deviceId != deviceId || m.pkgId != pkgId;
    }
};

} // namespace

std::unique_ptr<NativeLauncherWriter> NativeLauncherWriter::create()
{
    return std::make_unique<MacNativeLauncherWriter>();
}

#endif // Q_OS_MAC

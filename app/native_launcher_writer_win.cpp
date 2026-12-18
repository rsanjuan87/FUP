#include "native_launcher_writer.h"

#ifdef Q_OS_WIN

#include "native_launcher_format.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSaveFile>
#include <QSet>

#include <windows.h>
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlguid.h>

// NOTE: this file could not be built or run on the machine where it was written (macOS);
// the platform-independent parts live in native_launcher_format.cpp and are verified there.

namespace {

namespace Fmt = NativeLauncherFormat;

const qint64 kMaxIconBytes = 1024 * 1024;
const int kMaxMarkerChars = 1000;  // IShellLink description limit is INFOTIPSIZE (1024)

std::wstring wide(const QString &s) { return s.toStdWString(); }

QString knownFolder(REFKNOWNFOLDERID id)
{
    PWSTR raw = nullptr;
    QString out;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw)) && raw)
        out = QString::fromWCharArray(raw);
    CoTaskMemFree(raw);
    return QDir::fromNativeSeparators(out);
}

// <Start menu>\Programs\FUP : own folder, so nothing foreign ever lives next to our files.
QString launchersRoot()
{
    const QString programs = knownFolder(FOLDERID_Programs);
    return programs.isEmpty() ? QString() : programs + QStringLiteral("/FUP");
}

// Own folder for the .ico files: the phone-icon cache has no extension and is wiped on reload.
QString iconsDir()
{
    const QString roaming = knownFolder(FOLDERID_RoamingAppData);
    return roaming.isEmpty() ? QString() : roaming + QStringLiteral("/FUP/launcher_icons");
}

QString iconFileFor(const QString &deviceId, const QString &pkgId)
{
    const QString dir = iconsDir();
    if (dir.isEmpty())
        return QString();
    return dir + QStringLiteral("/fup-") + Fmt::sanitizeIdComponent(deviceId) + QLatin1Char('-')
           + pkgId + QStringLiteral(".ico");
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

// File name safe on NTFS: no <>"|?* (sanitizeFileName already removed / \ : and controls),
// no trailing dot/space, no reserved device names.
QString windowsFileName(const QString &label)
{
    QString name = NativeLauncherWriter::sanitizeFileName(label);
    for (QChar &c : name) {
        if (QStringLiteral("<>\"|?*").contains(c))
            c = QLatin1Char(' ');
    }
    name = name.simplified();
    while (name.endsWith(QLatin1Char('.')) || name.endsWith(QLatin1Char(' ')))
        name.chop(1);
    static const QStringList reserved = {
        "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
        "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    const QString stem = name.section(QLatin1Char('.'), 0, 0).trimmed().toUpper();
    if (reserved.contains(stem))
        name.prepend(QLatin1Char('_'));
    return name;
}

// COM apartment guard: balances CoInitializeEx unless the thread already had another mode.
class ComScope
{
public:
    ComScope() : hr(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)) {}
    ~ComScope() { if (SUCCEEDED(hr)) CoUninitialize(); }
    bool usable() const { return SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE; }
private:
    HRESULT hr;
};

template <typename T> struct ComPtr {
    T *p = nullptr;
    ~ComPtr() { if (p) p->Release(); }
    T **out() { return &p; }
    T *operator->() const { return p; }
    explicit operator bool() const { return p != nullptr; }
};

bool readLnkDescription(const QString &path, QString *description)
{
    ComPtr<IShellLinkW> link;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void **>(link.out()))))
        return false;
    ComPtr<IPersistFile> file;
    if (FAILED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(file.out()))))
        return false;
    const std::wstring wpath = wide(QDir::toNativeSeparators(path));
    if (FAILED(file->Load(wpath.c_str(), STGM_READ)))
        return false;
    WCHAR buf[INFOTIPSIZE] = {};
    if (FAILED(link->GetDescription(buf, INFOTIPSIZE)))
        return false;
    *description = QString::fromWCharArray(buf);
    return true;
}

bool readOwnMarker(const QString &path, QString *deviceId, QString *pkgId)
{
    QString description;
    return readLnkDescription(path, &description)
           && Fmt::parseLnkMarker(description, deviceId, pkgId);
}

bool writeLnk(const QString &path, const QString &exe, const QString &arguments,
              const QString &description, const QString &iconFile)
{
    ComPtr<IShellLinkW> link;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW,
                                reinterpret_cast<void **>(link.out()))))
        return false;
    const std::wstring wexe = wide(QDir::toNativeSeparators(exe));
    const std::wstring wargs = wide(arguments);
    const std::wstring wdesc = wide(description);
    const std::wstring wdir = wide(QDir::toNativeSeparators(QFileInfo(exe).absolutePath()));
    if (FAILED(link->SetPath(wexe.c_str())) || FAILED(link->SetArguments(wargs.c_str()))
        || FAILED(link->SetDescription(wdesc.c_str()))
        || FAILED(link->SetWorkingDirectory(wdir.c_str())))
        return false;
    if (!iconFile.isEmpty()) {
        const std::wstring wicon = wide(QDir::toNativeSeparators(iconFile));
        link->SetIconLocation(wicon.c_str(), 0);  // best effort
    }
    ComPtr<IPersistFile> file;
    if (FAILED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void **>(file.out()))))
        return false;
    const std::wstring wpath = wide(QDir::toNativeSeparators(path));
    return SUCCEEDED(file->Save(wpath.c_str(), TRUE));
}

// PNG-in-ICO from whatever image the phone sent (decoded, bounded to 256x256, re-encoded).
QString writeIcon(const QString &srcPath, const QString &icoPath)
{
    const QFileInfo info(srcPath);
    if (srcPath.isEmpty() || icoPath.isEmpty() || !info.isFile() || info.size() <= 0
        || info.size() > kMaxIconBytes)
        return QString();
    QImage image(srcPath);
    if (image.isNull() || image.width() <= 0 || image.height() <= 0)
        return QString();
    image = NativeLauncherWriter::squaredIcon(image);  // never stretch a wide icon
    if (image.width() > 256 || image.height() > 256)
        image = image.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray png;
    QBuffer buffer(&png);
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG"))
        return QString();
    const QByteArray ico = Fmt::buildPngIco(png);
    if (ico.isEmpty() || !QDir().mkpath(QFileInfo(icoPath).absolutePath()))
        return QString();
    QSaveFile f(icoPath);
    if (!f.open(QIODevice::WriteOnly) || f.write(ico) != ico.size() || !f.commit())
        return QString();
    return icoPath;
}

// ---- URL scheme under HKCU\Software\Classes\fup (no admin rights) -------------------------

const wchar_t kSchemeKey[] = L"Software\\Classes\\fup";
const wchar_t kCommandKey[] = L"Software\\Classes\\fup\\shell\\open\\command";

bool setRegString(const wchar_t *subKey, const wchar_t *valueName, const std::wstring &value)
{
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key,
                        nullptr) != ERROR_SUCCESS)
        return false;
    const LSTATUS st = RegSetValueExW(key, valueName, 0, REG_SZ,
                                      reinterpret_cast<const BYTE *>(value.c_str()),
                                      DWORD((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    return st == ERROR_SUCCESS;
}

// Returns false when the key or value does not exist.
bool getRegString(const wchar_t *subKey, const wchar_t *valueName, QString *out)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    WCHAR buf[2048] = {};
    DWORD size = sizeof(buf) - sizeof(WCHAR);
    DWORD type = 0;
    const LSTATUS st = RegQueryValueExW(key, valueName, nullptr, &type,
                                        reinterpret_cast<LPBYTE>(buf), &size);
    RegCloseKey(key);
    if (st != ERROR_SUCCESS || type != REG_SZ)
        return false;
    *out = QString::fromWCharArray(buf);
    return true;
}

bool keyExists(const wchar_t *subKey)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, subKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    RegCloseKey(key);
    return true;
}

// A handler is "ours" when it has the shape we write (any FUP location), nothing else.
bool schemeIsOurs()
{
    QString description, command;
    if (!getRegString(kSchemeKey, L"", &description) || description != QLatin1String("URL:FUP"))
        return false;
    if (!getRegString(kCommandKey, L"", &command))
        return false;
    return !Fmt::windowsUrlHandlerExe(command).isEmpty();
}

bool registerUrlScheme(const QString &exe, QString *error)
{
    if (keyExists(kSchemeKey) && !schemeIsOurs()) {
        *error = QStringLiteral("the fup: scheme is registered by another program");
        return false;
    }
    const std::wstring cmd = wide(Fmt::windowsUrlHandlerCommand(QDir::toNativeSeparators(exe)));
    if (!setRegString(kSchemeKey, L"", L"URL:FUP") || !setRegString(kSchemeKey, L"URL Protocol", L"")
        || !setRegString(kCommandKey, L"", cmd)) {
        *error = QStringLiteral("cannot write the fup: scheme");
        return false;
    }
    return true;
}

// Removes the scheme only when its command points at this exe.
void unregisterUrlScheme(const QString &exe)
{
    QString command;
    if (!schemeIsOurs() || !getRegString(kCommandKey, L"", &command))
        return;
    if (QDir::fromNativeSeparators(Fmt::windowsUrlHandlerExe(command)).compare(
            QDir::fromNativeSeparators(exe), Qt::CaseInsensitive) != 0)
        return;
    RegDeleteTreeW(HKEY_CURRENT_USER, kSchemeKey);
}

class WinNativeLauncherWriter : public NativeLauncherWriter
{
public:
    bool isSupported() const override { return true; }

    NativeLauncherResult createLaunchers(const QString &deviceId,
                                         const QList<NativeLauncherSpec> &apps) override
    {
        NativeLauncherResult result;
        auto failAll = [&](const QString &why) {
            result.failed = apps.size();
            result.errorText = why;
            return result;
        };
        if (deviceId.isEmpty() || deviceId.size() > 256 || Fmt::hasControlChars(deviceId))
            return failAll(QStringLiteral("invalid device id"));
        const QString root = launchersRoot();
        const QString exe = QCoreApplication::applicationFilePath();
        if (root.isEmpty() || exe.isEmpty())
            return failAll(QStringLiteral("cannot locate Start menu or the FUP binary"));
        ComScope com;
        if (!com.usable())
            return failAll(QStringLiteral("COM unavailable"));
        if (!QDir().mkpath(root))
            return failAll(QStringLiteral("cannot create ") + root);

        QString schemeErr;
        if (!registerUrlScheme(exe, &schemeErr))
            qWarning() << "native launchers: URL scheme not registered:" << schemeErr;

        // Re-creating: drop our own shortcuts of this device for these packages first, so a
        // renamed label does not leave a stale duplicate behind.
        QSet<QString> pkgs;
        for (const NativeLauncherSpec &a : apps)
            pkgs.insert(a.pkgId);
        removeOwned(root, deviceId, &pkgs, nullptr);

        QSet<QString> usedNames;
        for (const NativeLauncherSpec &app : apps) {
            QString err;
            if (createOne(root, exe, deviceId, app, &usedNames, &err)) {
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
        if (root.isEmpty())
            return result;
        ComScope com;
        if (!com.usable())
            return result;
        int others = 0;
        removeOwned(root, deviceId, nullptr, &result, &others);
        if (others == 0)
            unregisterUrlScheme(QCoreApplication::applicationFilePath());
        // Only empty folders go away.
        QDir().rmdir(root);
        const QString icons = iconsDir();
        if (!icons.isEmpty()) {
            QDir().rmdir(icons);
            QDir().rmdir(QFileInfo(icons).absolutePath());
        }
        return result;
    }

    NativeLauncherResult createLauncher(const QString &deviceId,
                                        const NativeLauncherSpec &spec) override
    {
        // createLaunchers already removes our own shortcut for the package first.
        return createLaunchers(deviceId, {spec});
    }

    NativeLauncherResult removeLauncher(const QString &deviceId, const QString &pkgId) override
    {
        NativeLauncherResult result;
        const QString root = launchersRoot();
        if (root.isEmpty() || !isValidPackage(pkgId))
            return result;
        ComScope com;
        if (!com.usable())
            return result;
        const QSet<QString> pkgs{pkgId};
        int others = 0;
        removeOwned(root, deviceId, &pkgs, &result, &others);
        if (others == 0 && QDir(root).entryList({QStringLiteral("*.lnk")}, QDir::Files).isEmpty())
            unregisterUrlScheme(QCoreApplication::applicationFilePath());
        QDir().rmdir(root);  // only when empty
        return result;
    }

    bool hasLauncher(const QString &deviceId, const QString &pkgId) const override
    {
        return isValidPackage(pkgId) && hasOwn(deviceId, pkgId);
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
        const QString root = launchersRoot();
        const QString exe = QCoreApplication::applicationFilePath();
        if (root.isEmpty() || exe.isEmpty()) {
            result.errorText = QStringLiteral("cannot locate Start menu or the FUP binary");
            return result;
        }
        ComScope com;
        if (!com.usable() || !QDir().mkpath(root)) {
            result.errorText = QStringLiteral("COM or Start menu folder unavailable");
            return result;
        }
        QString schemeErr;
        if (!registerUrlScheme(exe, &schemeErr))
            qWarning() << "native launchers: URL scheme not registered:" << schemeErr;
        const QSet<QString> only{homeMarkerPkg()};
        removeOwned(root, deviceId, &only, nullptr);

        const QString marker = Fmt::lnkMarker(deviceId, homeMarkerPkg());
        if (marker.size() > kMaxMarkerChars) {
            result.errorText = QStringLiteral("device id too long");
            return result;
        }
        const QString name = resolveDeviceName(deviceId, deviceName);
        QString base = windowsFileName(QCoreApplication::translate(
            "NativeLauncherWriter", "Apps of %1", "launcher.home.name").arg(name));
        if (base.isEmpty())
            base = QStringLiteral("FUP home");
        const QStringList candidates = {base, base + QStringLiteral(" (home)"),
                                        base + QStringLiteral(" (home - ")
                                            + Fmt::sanitizeIdComponent(deviceId) + QLatin1Char(')')};
        QString path;
        for (const QString &c : candidates) {
            const QString p = root + QLatin1Char('/') + c + QStringLiteral(".lnk");
            if (!QFileInfo::exists(p)) {
                path = p;
                break;
            }
        }
        if (path.isEmpty()) {
            result.errorText = QStringLiteral("not replacing existing shortcut");
            return result;
        }
        const QString icon = writeIcon(iconPath, homeIconFile(deviceId));
        if (!writeLnk(path, exe, Fmt::windowsQuoteArg(homeUrl(deviceId)), marker, icon)) {
            QFile::remove(path);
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
        const QString root = launchersRoot();
        if (root.isEmpty())
            return result;
        ComScope com;
        if (!com.usable())
            return result;
        const QSet<QString> only{homeMarkerPkg()};
        int others = 0;
        removeOwned(root, deviceId, &only, &result, &others);
        const QString ico = homeIconFile(deviceId);
        if (!ico.isEmpty())
            QFile::remove(ico);
        if (others == 0 && QDir(root).entryList({QStringLiteral("*.lnk")}, QDir::Files).isEmpty())
            unregisterUrlScheme(QCoreApplication::applicationFilePath());
        QDir().rmdir(root);  // only when empty
        return result;
    }

    bool hasHomeLauncher(const QString &deviceId) const override
    {
        return hasOwn(deviceId, homeMarkerPkg());
    }

private:
    static bool hasOwn(const QString &deviceId, const QString &pkgKey)
    {
        const QString root = launchersRoot();
        if (root.isEmpty())
            return false;
        ComScope com;
        if (!com.usable())
            return false;
        const QDir dir(root);
        for (const QString &name : dir.entryList({QStringLiteral("*.lnk")}, QDir::Files)) {
            QString dev, pkg;
            if (readOwnMarker(dir.filePath(name), &dev, &pkg) && dev == deviceId && pkg == pkgKey)
                return true;
        }
        return false;
    }

    static QString homeIconFile(const QString &deviceId)
    {
        const QString dir = iconsDir();
        return dir.isEmpty() ? QString()
                             : dir + QStringLiteral("/fup-home-") + Fmt::sanitizeIdComponent(deviceId)
                                   + QStringLiteral(".ico");
    }

    // Removes shortcuts carrying our marker for this device (all, or only the given packages).
    // othersLeft counts our shortcuts of other devices.
    static void removeOwned(const QString &root, const QString &deviceId, const QSet<QString> *onlyPkgs,
                            NativeLauncherResult *result, int *othersLeft = nullptr)
    {
        const QDir dir(root);
        for (const QString &name : dir.entryList({QStringLiteral("*.lnk")}, QDir::Files)) {
            const QString path = dir.filePath(name);
            QString dev, pkg;
            if (!readOwnMarker(path, &dev, &pkg))
                continue;  // foreign shortcut: never touched
            if (dev != deviceId) {
                if (othersLeft)
                    ++*othersLeft;
                continue;
            }
            // The Home launcher goes only when asked for by its marker key.
            if (onlyPkgs ? !onlyPkgs->contains(pkg) : pkg == NativeLauncherWriter::homeMarkerPkg()) {
                if (!onlyPkgs && othersLeft)
                    ++*othersLeft;
                continue;
            }
            if (QFile::remove(path)) {
                if (result)
                    ++result->succeeded;
                const QString ico = iconFileFor(deviceId, pkg);
                if (!ico.isEmpty())
                    QFile::remove(ico);
            } else if (result) {
                ++result->failed;
            }
        }
    }

    static bool createOne(const QString &root, const QString &exe, const QString &deviceId,
                          const NativeLauncherSpec &app, QSet<QString> *usedNames, QString *error)
    {
        if (!isValidPackage(app.pkgId)) {
            *error = QStringLiteral("invalid package id");
            return false;
        }
        const QString marker = Fmt::lnkMarker(deviceId, app.pkgId);
        if (marker.size() > kMaxMarkerChars) {
            *error = QStringLiteral("device id too long");
            return false;
        }
        QString base = windowsFileName(app.label);
        if (base.isEmpty())
            base = app.pkgId;
        // Same label twice, or a shortcut we did not create (or of another device):
        // "Label", then "Label (pkg)", then "Label (pkg - device)". Never replaced.
        const QString safeDevice = Fmt::sanitizeIdComponent(deviceId);
        const QStringList candidates = {
            base,
            base + QStringLiteral(" (") + app.pkgId + QLatin1Char(')'),
            base + QStringLiteral(" (") + app.pkgId + QStringLiteral(" - ") + safeDevice
                + QLatin1Char(')')};
        QString name;
        for (const QString &candidate : candidates) {
            if (!usedNames->contains(candidate.toLower())
                    && !QFileInfo::exists(root + QLatin1Char('/') + candidate + QStringLiteral(".lnk"))) {
                name = candidate;
                break;
            }
        }
        const QString path = root + QLatin1Char('/') + name + QStringLiteral(".lnk");
        if (name.isEmpty()) {
            *error = QStringLiteral("not replacing existing shortcut for ") + app.pkgId;
            return false;
        }
        usedNames->insert(name.toLower());

        const QString icon = writeIcon(app.iconPath, iconFileFor(deviceId, app.pkgId));
        if (!writeLnk(path, exe, Fmt::windowsQuoteArg(launchUrl(deviceId, app.pkgId)), marker, icon)) {
            QFile::remove(path);
            *error = QStringLiteral("cannot write ") + path;
            return false;
        }
        return true;
    }
};

} // namespace

std::unique_ptr<NativeLauncherWriter> NativeLauncherWriter::create()
{
    return std::make_unique<WinNativeLauncherWriter>();
}

#endif // Q_OS_WIN

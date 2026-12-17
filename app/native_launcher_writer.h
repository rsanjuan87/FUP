#ifndef NATIVE_LAUNCHER_WRITER_H
#define NATIVE_LAUNCHER_WRITER_H

#include <QList>
#include <QString>
#include <memory>

// One phone app to expose as a native OS launcher.
struct NativeLauncherSpec {
    QString pkgId;     // validated Android package id
    QString label;     // label as reported by the phone (untrusted text)
    QString iconPath;  // local PNG written by AppAdder (may be missing)
};

// Result of a create/remove run, used for the tray message.
struct NativeLauncherResult {
    int succeeded = 0;
    int failed = 0;
    QString errorText;
};

// Writes (and removes) OS-native launchers that open "fup://launch?device=..&pkg=.."
// so a phone app can be started from Launchpad/Spotlight/Start menu/app grid.
// Implementations are chosen at compile time by NativeLauncherWriter::create().
class NativeLauncherWriter
{
public:
    virtual ~NativeLauncherWriter() = default;

    // False on platforms whose writer is still a stub.
    virtual bool isSupported() const = 0;

    virtual NativeLauncherResult createLaunchers(const QString &deviceId,
                                                 const QList<NativeLauncherSpec> &apps) = 0;
    // Removes only launchers that FUP created for this device.
    virtual NativeLauncherResult removeLaunchers(const QString &deviceId) = 0;

    static std::unique_ptr<NativeLauncherWriter> create();

    // Shared helper: "fup://launch?device=<enc>&pkg=<enc>" with every value percent-encoded.
    static QString launchUrl(const QString &deviceId, const QString &pkgId);
    // Shared helper: safe file name from untrusted text (no '/', ':', control chars, leading '.').
    static QString sanitizeFileName(const QString &label);
};

#endif // NATIVE_LAUNCHER_WRITER_H

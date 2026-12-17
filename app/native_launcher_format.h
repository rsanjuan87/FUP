#ifndef NATIVE_LAUNCHER_FORMAT_H
#define NATIVE_LAUNCHER_FORMAT_H

#include <QByteArray>
#include <QString>

// Platform-independent text/binary formats used by the Linux and Windows native launcher
// writers. Plain functions on purpose: they compile on every platform and are checked
// off-device with a Qt-core-only harness.
namespace NativeLauncherFormat {

// ---- Shared -------------------------------------------------------------------------

// Untrusted label -> single-line display text: control, format and line/paragraph separator
// characters become spaces, whitespace is collapsed, the result is cut to maxLen characters.
QString sanitizeDisplayName(const QString &label, int maxLen = 120);

// Keeps [A-Za-z0-9._-], everything else becomes '_' (file name component, no path chars).
QString sanitizeIdComponent(const QString &text, int maxLen = 80);

// True when the text contains a control character (C0, DEL, C1).
bool hasControlChars(const QString &text);

// ---- Linux: Desktop Entry Specification 1.5 ----------------------------------------

// Value of type "string": escapes \\ \n \r \t, drops any other control character.
QString desktopEscapeString(const QString &text);
QString desktopUnescapeString(const QString &text);

// One Exec argument, always double-quoted: inside the quotes '"', '`', '$' and '\' get a
// backslash, then '%' is doubled (so no field code can be formed), then the whole text goes
// through desktopEscapeString (the spec applies the string escape after the quoting rule).
QString desktopExecArgument(const QString &arg);

struct DesktopEntry {
    QString name;       // display name (already sanitized or not; it is escaped here)
    QString exePath;    // absolute path of the FUP binary
    QString url;        // fup://launch?... (percent-encoded)
    QString iconPath;   // absolute path of a PNG; empty = no Icon key
    QString deviceId;   // ownership marker X-FUP-Device
    QString pkgId;      // ownership marker X-FUP-Package
};

QByteArray buildDesktopEntry(const DesktopEntry &entry);
// ~/.local/share/applications/fup-url-handler.desktop: Exec="<exe>" %u, x-scheme-handler/fup.
QByteArray buildUrlHandlerEntry(const QString &exePath);

// Reads X-FUP-Device / X-FUP-Package from the [Desktop Entry] group. False if either is
// missing or empty.
bool parseDesktopMarker(const QByteArray &content, QString *deviceId, QString *pkgId);
// True when the [Desktop Entry] group carries X-FUP-UrlHandler=true.
bool isUrlHandlerEntry(const QByteArray &content);

// ---- Windows --------------------------------------------------------------------------

// ICONDIR + one ICONDIRENTRY + the PNG bytes (PNG-in-ICO, valid for Vista and later).
// The PNG must have a valid signature and an IHDR with both sides in 1..256.
// Returns an empty array and sets *error otherwise.
QByteArray buildPngIco(const QByteArray &png, QString *error = nullptr);

// One argument for a command line parsed by CommandLineToArgvW (always quoted).
QString windowsQuoteArg(const QString &arg);
// "<exe>" "%1" for HKCU\Software\Classes\fup\shell\open\command.
QString windowsUrlHandlerCommand(const QString &exePath);
// Pulls the executable out of a command written by windowsUrlHandlerCommand ("" if not ours).
QString windowsUrlHandlerExe(const QString &command);

// Description stored in the .lnk: "FUP:<percent-encoded device>:<percent-encoded package>".
QString lnkMarker(const QString &deviceId, const QString &pkgId);
bool parseLnkMarker(const QString &description, QString *deviceId, QString *pkgId);

} // namespace NativeLauncherFormat

#endif // NATIVE_LAUNCHER_FORMAT_H

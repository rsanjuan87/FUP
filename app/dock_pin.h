#ifndef DOCK_PIN_H
#define DOCK_PIN_H

#include <QProcess>
#include <QString>
#include <QStringList>
#include <QUrl>

// Pins an .app bundle in the macOS Dock. Header-only on purpose: pure string helpers plus one
// function that runs `defaults` and `killall`. Never call it without an explicit user
// confirmation: it edits the user's Dock and restarts it.
namespace dock_pin {

// file:// URL the Dock stores for a bundle, with the trailing slash it adds to directories.
inline QString dockUrl(const QString &bundlePath)
{
    QString url = QUrl::fromLocalFile(bundlePath).toString(QUrl::FullyEncoded);
    if (!url.endsWith(QLatin1Char('/')))
        url += QLatin1Char('/');
    return url;
}

// One `persistent-apps` entry (XML plist fragment for `defaults write -array-add`).
inline QString entryXml(const QString &bundlePath)
{
    return QStringLiteral("<dict><key>tile-data</key><dict><key>file-data</key><dict>"
                          "<key>_CFURLString</key><string>%1</string>"
                          "<key>_CFURLStringType</key><integer>15</integer>"
                          "</dict></dict></dict>").arg(dockUrl(bundlePath).toHtmlEscaped());
}

// `defaults read com.apple.dock persistent-apps` output already lists the bundle.
inline bool isListed(const QString &defaultsOutput, const QString &bundlePath)
{
    return defaultsOutput.contains(dockUrl(bundlePath));
}

// Adds the bundle when it is not there yet. restartDock = false leaves the running Dock alone
// (used by checks). Returns false with a short reason in *error.
inline bool pin(const QString &bundlePath, QString *error, bool restartDock = true)
{
    QProcess read;
    read.start(QStringLiteral("/usr/bin/defaults"),
               {QStringLiteral("read"), QStringLiteral("com.apple.dock"), QStringLiteral("persistent-apps")});
    // A missing key makes `defaults read` fail: treat it as an empty Dock list.
    if (!read.waitForFinished(5000)) {
        read.kill();
        *error = QStringLiteral("defaults did not answer");
        return false;
    }
    if (isListed(QString::fromUtf8(read.readAllStandardOutput()), bundlePath))
        return true;  // already pinned: nothing to do
    QProcess write;
    write.start(QStringLiteral("/usr/bin/defaults"),
                {QStringLiteral("write"), QStringLiteral("com.apple.dock"), QStringLiteral("persistent-apps"),
                 QStringLiteral("-array-add"), entryXml(bundlePath)});
    if (!write.waitForFinished(5000) || write.exitStatus() != QProcess::NormalExit || write.exitCode() != 0) {
        write.kill();
        *error = QString::fromUtf8(write.readAllStandardError()).trimmed();
        return false;
    }
    if (restartDock)
        QProcess::execute(QStringLiteral("/usr/bin/killall"), {QStringLiteral("Dock")});
    return true;
}

} // namespace dock_pin

#endif // DOCK_PIN_H

#include "linux_theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyleFactory>

#ifdef Q_OS_LINUX

#include <QByteArray>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QString>
#include <QStyle>

#include "platform_style.h"

namespace linux_theme {
namespace {

/// Output of `gsettings get <schema> <key>` without quotes; empty when gsettings is missing or
/// slow. The wait is short and only runs once at startup.
QString gsettingsValue(const QString &schema, const QString &key)
{
    if (QStandardPaths::findExecutable(QStringLiteral("gsettings")).isEmpty())
        return QString();
    QProcess proc;
    proc.start(QStringLiteral("gsettings"), {QStringLiteral("get"), schema, key});
    if (!proc.waitForFinished(600)) {
        proc.kill();
        proc.waitForFinished(200);
        return QString();
    }
    if (proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0)
        return QString();
    QString out = QString::fromUtf8(proc.readAllStandardOutput()).trimmed();
    if (out.size() >= 2 && out.startsWith(QLatin1Char('\'')) && out.endsWith(QLatin1Char('\'')))
        out = out.mid(1, out.size() - 2);
    return out;
}

bool isKde()
{
    return qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE"), Qt::CaseInsensitive)
           || qEnvironmentVariableIsSet("KDE_FULL_SESSION");
}

} // namespace

bool prefersDark()
{
    const QString gtkTheme = qEnvironmentVariable("GTK_THEME");
    if (!gtkTheme.isEmpty())
        return gtkTheme.endsWith(QLatin1String(":dark"), Qt::CaseInsensitive)
               || gtkTheme.contains(QLatin1String("dark"), Qt::CaseInsensitive);
    if (isKde()) {
        // KDE: the color scheme name in kdeglobals ("BreezeDark", "Breeze Dark", ...).
        QSettings kde(QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("kdeglobals")),
                      QSettings::IniFormat);
        return kde.value(QStringLiteral("General/ColorScheme")).toString().contains(QLatin1String("dark"),
                                                                                  Qt::CaseInsensitive);
    }
    const QString scheme = gsettingsValue(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("color-scheme"));
    if (!scheme.isEmpty())
        return scheme == QLatin1String("prefer-dark");
    return gsettingsValue(QStringLiteral("org.gnome.desktop.interface"), QStringLiteral("gtk-theme"))
        .contains(QLatin1String("dark"), Qt::CaseInsensitive);
}

void install(QApplication &app)
{
    // The user chose the look explicitly (qt5ct, a style override): respect it.
    if (qEnvironmentVariableIsSet("QT_QPA_PLATFORMTHEME") || qEnvironmentVariableIsSet("QT_STYLE_OVERRIDE"))
        return;
    // The platform theme already gives a dark palette: nothing to fix.
    if (QApplication::palette().color(QPalette::Window).lightness() < 128)
        return;
    if (!prefersDark())
        return;
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        app.setStyle(fusion);
    QApplication::setPalette(platform_style::darkPalette());
}

} // namespace linux_theme

#else // !Q_OS_LINUX: stubs

namespace linux_theme {

bool prefersDark() { return false; }
void install(QApplication &) {}

} // namespace linux_theme

#endif

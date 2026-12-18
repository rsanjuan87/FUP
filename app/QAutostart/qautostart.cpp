#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QSaveFile>
#include <QSettings>
#include <QString>
#include <QTextStream>
#include <QXmlStreamWriter>
#include "qautostart.h"

QString QAutostart::hiddenArgument() {
    return QStringLiteral("--background");
}

QString QAutostart::appPath() const {
#ifdef Q_OS_LINUX
    // Inside an AppImage the executable lives in a mount that changes on every run.
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty() && QFileInfo(appImage).isFile())
        return appImage;
#endif
    return QCoreApplication::applicationFilePath();
}

#if defined(Q_OS_WIN)

#define REG_KEY "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"

bool QAutostart::isSupported() { return true; }

QString QAutostart::entryName() const { return QStringLiteral("FUP"); }

bool QAutostart::isAutostart() const {
    QSettings settings(REG_KEY, QSettings::NativeFormat);
    return !settings.value(entryName()).isNull();
}

bool QAutostart::startsHidden() const {
    QSettings settings(REG_KEY, QSettings::NativeFormat);
    return settings.value(entryName()).toString().contains(hiddenArgument());
}

bool QAutostart::setAutostart(bool autostart, bool hidden) {
    QSettings settings(REG_KEY, QSettings::NativeFormat);
    if (autostart) {
        // Quoted: the path may have spaces ("Program Files").
        QString command = QStringLiteral("\"") + appPath().replace(QLatin1Char('/'), QLatin1Char('\\'))
                          + QStringLiteral("\"");
        if (hidden)
            command += QLatin1Char(' ') + hiddenArgument();
        settings.setValue(entryName(), command);
    } else {
        settings.remove(entryName());
    }
    settings.sync();
    return settings.status() == QSettings::NoError;
}

#elif defined(Q_OS_MAC)

static QString plistPath(const QString &label) {
    return QDir::homePath() + QStringLiteral("/Library/LaunchAgents/") + label + QStringLiteral(".plist");
}

bool QAutostart::isSupported() { return true; }

QString QAutostart::entryName() const { return QStringLiteral("org.santech.fup.autostart"); }

bool QAutostart::isAutostart() const {
    return QFileInfo::exists(plistPath(entryName()));
}

bool QAutostart::startsHidden() const {
    QFile file(plistPath(entryName()));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    return QString::fromUtf8(file.readAll()).contains(hiddenArgument());
}

bool QAutostart::setAutostart(bool autostart, bool hidden) {
    const QString path = plistPath(entryName());
    if (!autostart)
        return !QFileInfo::exists(path) || QFile::remove(path);

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QXmlStreamWriter w(&file);
    w.setAutoFormatting(true);
    w.writeStartDocument(QStringLiteral("1.0"));
    w.writeDTD(QStringLiteral("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                              "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"));
    w.writeStartElement(QStringLiteral("plist"));
    w.writeAttribute(QStringLiteral("version"), QStringLiteral("1.0"));
    w.writeStartElement(QStringLiteral("dict"));
    auto key = [&w](const char *name) { w.writeTextElement(QStringLiteral("key"), QLatin1String(name)); };
    key("Label");
    w.writeTextElement(QStringLiteral("string"), entryName());
    key("ProgramArguments");
    w.writeStartElement(QStringLiteral("array"));
    w.writeTextElement(QStringLiteral("string"), appPath());
    if (hidden)
        w.writeTextElement(QStringLiteral("string"), hiddenArgument());
    w.writeEndElement();   // array
    key("RunAtLoad");
    w.writeEmptyElement(QStringLiteral("true"));
    key("KeepAlive");
    w.writeEmptyElement(QStringLiteral("false"));
    key("ProcessType");
    w.writeTextElement(QStringLiteral("string"), QStringLiteral("Interactive"));
    key("LimitLoadToSessionType");
    w.writeTextElement(QStringLiteral("string"), QStringLiteral("Aqua"));
    w.writeEndElement();   // dict
    w.writeEndElement();   // plist
    w.writeEndDocument();
    if (w.hasError())
        return false;
    return file.commit();
}

#elif defined(Q_OS_LINUX)

static QString desktopPath(const QString &name) {
    return QDir::homePath() + QStringLiteral("/.config/autostart/") + name + QStringLiteral(".desktop");
}

// Desktop Entry spec: an Exec argument with spaces or special characters is double quoted, and
// inside the quotes `"`, backtick, `$` and backslash are escaped with a backslash.
static QString execQuoted(const QString &arg) {
    QString out;
    for (const QChar c : arg) {
        if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$') || c == QLatin1Char('\\'))
            out += QLatin1Char('\\');
        out += c;
    }
    return QStringLiteral("\"") + out + QStringLiteral("\"");
}

bool QAutostart::isSupported() { return true; }

QString QAutostart::entryName() const { return QStringLiteral("org.santech.FUP"); }

bool QAutostart::isAutostart() const {
    const QFileInfo info(desktopPath(entryName()));
    return info.exists() && info.isFile();
}

bool QAutostart::startsHidden() const {
    QFile file(desktopPath(entryName()));
    if (!file.open(QIODevice::ReadOnly))
        return false;
    for (const QByteArray &line : file.readAll().split('\n')) {
        if (line.startsWith("Exec=") && QString::fromUtf8(line).contains(hiddenArgument()))
            return true;
    }
    return false;
}

bool QAutostart::setAutostart(bool autostart, bool hidden) {
    const QString path = desktopPath(entryName());
    if (!autostart)
        return !QFileInfo::exists(path) || QFile::remove(path);

    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    QTextStream stream(&file);
    stream.setCodec("UTF-8");
    stream << "[Desktop Entry]\n"
           << "Type=Application\n"
           << "Name=FUP\n"
           << "Comment=Android phone on your computer\n"
           << "Exec=" << execQuoted(appPath()) << (hidden ? QStringLiteral(" ") + hiddenArgument() : QString()) << "\n"
           << "Icon=fup\n"
           << "Terminal=false\n"
           << "X-GNOME-Autostart-enabled=true\n";
    stream.flush();
    return file.commit();
}

#else

bool QAutostart::isSupported() { return false; }
QString QAutostart::entryName() const { return QString(); }
bool QAutostart::isAutostart() const { return false; }
bool QAutostart::startsHidden() const { return false; }
bool QAutostart::setAutostart(bool, bool) { return false; }

#endif

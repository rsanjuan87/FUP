#include "native_launcher_writer.h"
#include "Defs.h"

#include <QDebug>
#include <QPainter>
#include <QUrl>

QString NativeLauncherWriter::homeUrl(const QString &deviceId)
{
    // Host "home" is Defs::UrlHostHome when that constant exists; kept literal here because
    // Defs.* is not owned by this file.
    return Defs::UrlScheme + QStringLiteral("://home?device=")
           + QString::fromLatin1(QUrl::toPercentEncoding(deviceId));
}

QString NativeLauncherWriter::homeMarkerPkg()
{
    return QStringLiteral("@home");
}

QImage NativeLauncherWriter::squaredIcon(const QImage &src)
{
    if (src.isNull() || src.width() <= 0 || src.height() <= 0)
        return QImage();
    const int side = qMax(src.width(), src.height());
    QImage out(side, side, QImage::Format_ARGB32);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawImage((side - src.width()) / 2, (side - src.height()) / 2, src);
    p.end();
    return out;
}

void NativeLauncherWriter::setDeviceName(const QString &deviceId, const QString &name)
{
    if (name.trimmed().isEmpty())
        m_deviceNames.remove(deviceId);
    else
        m_deviceNames.insert(deviceId, name);
}

QString NativeLauncherWriter::resolveDeviceName(const QString &deviceId, const QString &specName) const
{
    if (!specName.trimmed().isEmpty())
        return specName;
    const QString registered = m_deviceNames.value(deviceId);
    return registered.trimmed().isEmpty() ? deviceId : registered;
}

NativeLauncherResult NativeLauncherWriter::renameDevice(const QString &, const QString &)
{
    return NativeLauncherResult();
}

NativeLauncherResult NativeLauncherWriter::migrateLegacyLaunchers(const QString &, const QString &)
{
    return NativeLauncherResult();
}

void NativeLauncherWriter::updateFolderIcons(const QString &, const QImage &)
{
}

NativeLauncherResult NativeLauncherWriter::createHomeLauncher(const QString &, const QString &,
                                                              const QString &)
{
    NativeLauncherResult r;
    r.failed = 1;
    r.errorText = QStringLiteral("not implemented yet");
    return r;
}

NativeLauncherResult NativeLauncherWriter::removeHomeLauncher(const QString &)
{
    return NativeLauncherResult();
}

bool NativeLauncherWriter::hasHomeLauncher(const QString &) const
{
    return false;
}

QString NativeLauncherWriter::launchUrl(const QString &deviceId, const QString &pkgId)
{
    return Defs::UrlScheme + QStringLiteral("://") + Defs::UrlHostLaunch
           + QStringLiteral("?device=") + QString::fromLatin1(QUrl::toPercentEncoding(deviceId))
           + QStringLiteral("&pkg=") + QString::fromLatin1(QUrl::toPercentEncoding(pkgId));
}

QString NativeLauncherWriter::sanitizeFileName(const QString &label)
{
    QString out;
    out.reserve(label.size());
    for (const QChar c : label) {
        if (c == QLatin1Char('/') || c == QLatin1Char('\\') || c == QLatin1Char(':')
            || c.unicode() < 0x20 || c.unicode() == 0x7f || c.category() == QChar::Other_Control
            || c.category() == QChar::Other_Format) {
            out.append(QLatin1Char(' '));
        } else {
            out.append(c);
        }
    }
    out = out.simplified();
    while (out.startsWith(QLatin1Char('.')))
        out.remove(0, 1);
    out = out.trimmed();
    if (out.size() > 80)
        out = out.left(80).trimmed();
    return out;
}

#if !defined(Q_OS_MAC) && !defined(Q_OS_LINUX) && !defined(Q_OS_WIN) && !defined(FUP_FORCE_LINUX_LAUNCHERS)
// Only reached on platforms without a writer (macOS, Linux and Windows have their own).
class StubNativeLauncherWriter : public NativeLauncherWriter
{
public:
    bool isSupported() const override { return false; }

    NativeLauncherResult createLaunchers(const QString &, const QList<NativeLauncherSpec> &) override
    {
        qWarning() << "native launchers: not implemented yet on this platform";
        NativeLauncherResult r;
        r.errorText = QStringLiteral("not implemented yet");
        return r;
    }

    NativeLauncherResult removeLaunchers(const QString &) override
    {
        qWarning() << "native launchers: not implemented yet on this platform";
        NativeLauncherResult r;
        r.errorText = QStringLiteral("not implemented yet");
        return r;
    }

    NativeLauncherResult createLauncher(const QString &, const NativeLauncherSpec &) override
    {
        NativeLauncherResult r;
        r.errorText = QStringLiteral("not implemented yet");
        return r;
    }

    NativeLauncherResult removeLauncher(const QString &, const QString &) override
    {
        NativeLauncherResult r;
        r.errorText = QStringLiteral("not implemented yet");
        return r;
    }

    bool hasLauncher(const QString &, const QString &) const override { return false; }
};

std::unique_ptr<NativeLauncherWriter> NativeLauncherWriter::create()
{
    return std::make_unique<StubNativeLauncherWriter>();
}
#endif

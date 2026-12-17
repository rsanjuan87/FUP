#include "native_launcher_writer.h"
#include "Defs.h"

#include <QDebug>
#include <QUrl>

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
};

std::unique_ptr<NativeLauncherWriter> NativeLauncherWriter::create()
{
    return std::make_unique<StubNativeLauncherWriter>();
}
#endif

#include "mac_icns.h"
#include "native_launcher_writer.h"

#ifdef Q_OS_MAC

#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QTemporaryDir>

namespace {
const qint64 kMaxIconSourceBytes = 8 * 1024 * 1024;
const int kMaxIconSourceSide = 8192;
}

namespace MacIcns {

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

bool build(const QString &srcPng, const QString &icnsPath, QString *error)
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

} // namespace MacIcns

#endif // Q_OS_MAC

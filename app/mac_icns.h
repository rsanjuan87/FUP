#ifndef MAC_ICNS_H
#define MAC_ICNS_H

#include <QString>

/// Helpers shared by the macOS bundle writers (launchers and notifier apps).
namespace MacIcns {

/// Runs a tool with an argument list (no shell involved); false with `error` set on failure.
bool runTool(const QString &program, const QStringList &args, QString *error);

/// Builds `icnsPath` from a PNG. The source is padded to a centered transparent square first, so
/// a wide or tall PNG is never stretched. Sources over 8 MB or 8192 px are refused.
bool build(const QString &srcPng, const QString &icnsPath, QString *error);

} // namespace MacIcns

#endif // MAC_ICNS_H

#include "launchpad_settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>
#include <QtGlobal>

namespace launchpad {

QString styleId(LaunchpadStyle style)
{
    switch (style) {
    case LaunchpadStyle::Grid: return QStringLiteral("grid");
    case LaunchpadStyle::Start: return QStringLiteral("start");
    case LaunchpadStyle::List: return QStringLiteral("list");
    case LaunchpadStyle::Search: return QStringLiteral("search");
    }
    return QStringLiteral("grid");
}

LaunchpadStyle styleFromId(const QString &id)
{
    if (id == QLatin1String("grid")) return LaunchpadStyle::Grid;
    if (id == QLatin1String("start")) return LaunchpadStyle::Start;
    if (id == QLatin1String("list")) return LaunchpadStyle::List;
    if (id == QLatin1String("search")) return LaunchpadStyle::Search;
    return defaultStyle();
}

LaunchpadStyle defaultStyle()
{
#if defined(Q_OS_MAC)
    return LaunchpadStyle::Grid;
#elif defined(Q_OS_WIN)
    return LaunchpadStyle::Start;
#else
    return LaunchpadStyle::List;
#endif
}

bool isValidPackageId(const QString &pkgId)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9._]{1,255}$"));
    return re.match(pkgId).hasMatch();
}

} // namespace launchpad

namespace {
QString encodeKey(const QString &value)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(value));
}

QStringList cleanIds(const QVariant &value, int maxCount)
{
    QStringList out;
    const QStringList raw = value.toStringList();
    for (const QString &id : raw) {
        if (launchpad::isValidPackageId(id) && !out.contains(id) && out.size() < maxCount)
            out << id;
    }
    return out;
}
} // namespace

LaunchpadSettings::LaunchpadSettings(const QString &deviceId) : m_deviceId(deviceId) {}

QString LaunchpadSettings::settingsFilePath()
{
    return QDir::homePath() + "/.config/org.santech.FUP";
}

void LaunchpadSettings::load()
{
    QSettings set(settingsFilePath(), QSettings::IniFormat);
    set.beginGroup(QStringLiteral("launchpad"));
    set.beginGroup(encodeKey(m_deviceId));
    style = launchpad::styleFromId(set.value(QStringLiteral("style")).toString());
    iconSize = set.value(QStringLiteral("iconSize"), launchpad::kDefaultIconSize).toInt();
    showLabels = set.value(QStringLiteral("showLabels"), true).toBool();
    sort = set.value(QStringLiteral("sort"), QStringLiteral("alpha")).toString();
    pinned = cleanIds(set.value(QStringLiteral("pinned")), launchpad::kMaxPinned);
    recents = cleanIds(set.value(QStringLiteral("recents")), launchpad::kMaxRecents);
    closeOnOpen = set.value(QStringLiteral("closeOnOpen"), true).toBool();
    const QVariant pos = set.value(QStringLiteral("lastPosition"));
    hasLastPosition = false;
    if (pos.isValid()) {
        const QStringList parts = pos.toString().split(QLatin1Char(','));
        bool okX = false, okY = false;
        if (parts.size() == 2) {
            const int x = parts[0].toInt(&okX);
            const int y = parts[1].toInt(&okY);
            if (okX && okY) {
                lastPosition = QPoint(x, y);
                hasLastPosition = true;
            }
        }
    }
    set.endGroup();
    set.endGroup();
    normalize();
}

void LaunchpadSettings::save() const
{
    const QString path = settingsFilePath();
    if (!QFileInfo::exists(path)) {
        // The file also holds pairing tokens: create it owner-only before QSettings writes.
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (file.open(QIODevice::WriteOnly))
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
    }
    {
        QSettings set(path, QSettings::IniFormat);
        set.beginGroup(QStringLiteral("launchpad"));
        set.beginGroup(encodeKey(m_deviceId));
        set.setValue(QStringLiteral("style"), launchpad::styleId(style));
        set.setValue(QStringLiteral("iconSize"), iconSize);
        set.setValue(QStringLiteral("showLabels"), showLabels);
        set.setValue(QStringLiteral("sort"), sort);
        set.setValue(QStringLiteral("pinned"), pinned);
        set.setValue(QStringLiteral("recents"), recents);
        set.setValue(QStringLiteral("closeOnOpen"), closeOnOpen);
        if (hasLastPosition)
            set.setValue(QStringLiteral("lastPosition"),
                         QStringLiteral("%1,%2").arg(lastPosition.x()).arg(lastPosition.y()));
        else
            set.remove(QStringLiteral("lastPosition"));
        set.endGroup();
        set.endGroup();
        set.sync();
    }
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
}

bool LaunchpadSettings::setPinnedFlag(const QString &pkgId, bool pin)
{
    if (!launchpad::isValidPackageId(pkgId))
        return false;
    if (pin) {
        if (pinned.contains(pkgId) || pinned.size() >= launchpad::kMaxPinned)
            return false;
        pinned << pkgId;
        return true;
    }
    return pinned.removeAll(pkgId) > 0;
}

void LaunchpadSettings::noteOpened(const QString &pkgId)
{
    if (!launchpad::isValidPackageId(pkgId))
        return;
    recents.removeAll(pkgId);
    recents.prepend(pkgId);
    while (recents.size() > launchpad::kMaxRecents)
        recents.removeLast();
}

void LaunchpadSettings::normalize()
{
    iconSize = qBound(launchpad::kMinIconSize, iconSize, launchpad::kMaxIconSize);
    if (sort != QLatin1String("alpha") && sort != QLatin1String("recent"))
        sort = QStringLiteral("alpha");
}

#include "Defs.h"
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <limits>
#include "notificationhelper.h"

namespace {
constexpr int kMaxElementsPerBatch = 200;
constexpr int kMaxActiveNotifications = 512;
constexpr int kMaxActions = 5;
constexpr int kMaxKeyLength = 1024;
constexpr int kMaxTextLength = 2000;
constexpr int kMaxOtpContextLength = 8192;
constexpr int kMaxTitleLength = 64;

/// The payload is tolerant: a number or a bool where a string is expected still works.
QString asString(const QJsonValue &value)
{
    switch (value.type()) {
    case QJsonValue::String:
        return value.toString();
    case QJsonValue::Double:
        return QString::number(static_cast<qint64>(value.toDouble()));
    case QJsonValue::Bool:
        return value.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    default:
        return QString();
    }
}

QString sanitizeOtpContext(const QString &text)
{
    QString sanitized;
    sanitized.reserve(qMin(text.size(), kMaxOtpContextLength));
    for (const QChar character : text.left(kMaxOtpContextLength)) {
        const ushort codePoint = character.unicode();
        const bool control = codePoint < 0x20 || codePoint == 0x7f
                             || (codePoint >= 0x80 && codePoint < 0xa0);
        if (character == QLatin1Char('\n'))
            sanitized.append(character);
        else if (character == QLatin1Char('\t') || character == QLatin1Char('\r'))
            sanitized.append(QLatin1Char(' '));
        else if (!control)
            sanitized.append(character);
    }
    return sanitized;
}

bool asBool(const QJsonValue &value)
{
    switch (value.type()) {
    case QJsonValue::Bool:
        return value.toBool();
    case QJsonValue::String:
        return value.toString() == QLatin1String("true") || value.toString() == QLatin1String("1");
    case QJsonValue::Double:
        return value.toDouble() != 0.0;
    default:
        return false;
    }
}

QList<NotificationHelper::Action> parseActions(const QJsonValue &value)
{
    QList<NotificationHelper::Action> actions;
    if (!value.isArray())
        return actions;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &item : array) {
        if (actions.size() >= kMaxActions)
            break;
        if (!item.isObject())
            continue;
        const QJsonObject object = item.toObject();
        NotificationHelper::Action action;
        action.index = object.value("index").toInt(-1);
        if (action.index < 0 || action.index > 1000)
            continue;
        action.title = asString(object.value("title")).left(kMaxTitleLength);
        action.hasReply = asBool(object.value("hasReply"));
        actions.append(action);
    }
    return actions;
}
} // namespace

NotificationHelper::NotificationHelper(QString devId, QSystemTrayIcon *t, QObject *parent)
    : QObject(parent),
      id(devId),
      tray(t)
{
}

void NotificationHelper::parse(const QString &data, const QString &deviceId)
{
    const QJsonDocument document = QJsonDocument::fromJson(data.toUtf8());
    if (!document.isArray())
        return;
    int count = 0;
    const QJsonArray array = document.array();
    for (const QJsonValue &value : array) {
        if (++count > kMaxElementsPerBatch)
            break;
        if (value.isObject())
            handleElement(value.toObject(), deviceId);
    }
}

void NotificationHelper::handleElement(const QJsonObject &object, const QString &deviceId)
{
    const QString status = asString(object.value("status"));
    const QString key = asString(object.value("key"));
    const QString nid = asString(object.value("NID"));
    const QString pkgId = asString(object.value("PKGID"));
    if (key.size() > kMaxKeyLength || pkgId.size() > kMaxKeyLength)
        return;

    const QString identity = key.isEmpty()
            ? deviceId + "/legacy:" + pkgId + ":" + nid
            : deviceId + "/" + key;

    if (status == QLatin1String("removed")) {
        if (notifications.remove(identity) > 0)
            emit notificationRemoved(identity);
        // The tray balloon of a removed notification cannot be taken back.
        return;
    }
    if (status != QLatin1String("posted"))
        return;

    // Group summaries only repeat their children.
    if (asBool(object.value("isGroupSummary")))
        return;

    Entry entry;
    entry.actions = parseActions(object.value("actions"));
    entry.msg = asString(object.value("MSG")).left(kMaxTextLength);
    entry.otpContext = sanitizeOtpContext(asString(object.value("otpContext")));
    entry.pkgName = asString(object.value("PKGNAME")).left(kMaxTitleLength * 4);
    entry.otp = OtpDetector::detect(entry.pkgName, entry.msg + QLatin1Char('\n') + entry.otpContext);
    // The phone posts empty placeholders (NID 0, MSG "") that carry nothing to show.
    if (entry.msg.isEmpty() && entry.actions.isEmpty())
        return;

    entry.identity = identity;
    entry.key = key;
    entry.nid = nid;
    entry.pkgId = pkgId;
    entry.pkgName = asString(object.value("PKGNAME")).left(kMaxTitleLength * 4);
    entry.category = asString(object.value("category"));
    entry.channel = asString(object.value("chanel"));
    entry.icon = asString(object.value("icon"));
    entry.postTime = static_cast<qint64>(object.value("postTime").toDouble(0));
    entry.ongoing = asBool(object.value("ongoing"));
    entry.persistent = asBool(object.value("persistent"));
    entry.silent = asBool(object.value("silent"));

    const auto previous = notifications.constFind(identity);
    const bool isUpdate = previous != notifications.constEnd();
    // An update of a notification that is already shown replaces it: it only pops up again
    // when the text changed. Ongoing notifications (music player, VPN...) never pop up.
    // Persistent notifications are state/controls, not transient alerts. They stay in
    // Notification Center only and must never be re-posted as noisy macOS banners.
    // A silent notification still appears in macOS Notification Center; its silent flag only
    // changes presentation (no banner/sound), not whether the native request is created.
    const bool showToast = !entry.ongoing && !entry.persistent
                           && (!isUpdate || previous->msg != entry.msg);
    entry.seq = isUpdate ? previous->seq : nextSeq++;

    // A popup card needs the raw phone key (the actions are addressed with it).
    const bool hasOtp = entry.otp.confidence != OtpConfidence::Low && !entry.otp.code.isEmpty();
    Route route = router ? router(hasOtp, entry.pkgId) : Route::Tray;
    if (route == Route::Popup && key.isEmpty())
        route = Route::Tray;
    entry.popup = showToast && !entry.silent && route == Route::Popup;
    entry.native = showToast && route == Route::Native;

    entry.tray = showToast && !entry.silent && route == Route::Tray && tray != nullptr;
    if (entry.tray) {
        // The icon name comes from the phone: only a plain file inside the device icons
        // folder is ever opened.
        QString iconPath = Defs::safeIconFile(deviceId, entry.icon);
        if (iconPath.isEmpty())
            iconPath = Defs::safeIconFile(deviceId, entry.pkgId);
        if (iconPath.isEmpty())
            iconPath = ":/imgs/tray/tray_dark";
        tray->showMessage(entry.pkgName.isEmpty() ? entry.pkgId : entry.pkgName, entry.msg,
                          QIcon(iconPath));
    }

    notifications.insert(identity, entry);
    if (notifications.size() > kMaxActiveNotifications) {
        QString oldest;
        qint64 oldestSeq = std::numeric_limits<qint64>::max();
        for (auto it = notifications.constBegin(); it != notifications.constEnd(); ++it) {
            if (it->seq < oldestSeq && it.key() != identity) {
                oldestSeq = it->seq;
                oldest = it.key();
            }
        }
        if (!oldest.isEmpty())
            notifications.remove(oldest);
    }
    emit notificationPosted(entry, isUpdate);
}

bool NotificationHelper::find(const QString &identity, Entry *out) const
{
    const auto it = notifications.constFind(identity);
    if (it == notifications.constEnd())
        return false;
    if (out != nullptr)
        *out = *it;
    return true;
}

QList<NotificationHelper::Entry> NotificationHelper::active() const
{
    return notifications.values();
}

void NotificationHelper::showInfo(const QString &title, const QString &text)
{
    if (tray != nullptr)
        tray->showMessage(title, text, QSystemTrayIcon::Warning, 8000);
}

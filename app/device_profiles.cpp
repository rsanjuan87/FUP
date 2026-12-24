#include "device_profiles.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

namespace {
const char kGroup[] = "deviceProfiles";
const char kPresetPrefix[] = "preset:";
constexpr qint64 kMaxPixels = 100LL * 1000 * 1000;
constexpr int kMaxIdLength = 256;
/// lastSeen is rewritten at most once a minute per device: noteSeen runs on every poll.
constexpr qint64 kLastSeenStepSecs = 60;

QString encodeId(const QString &id) {
    return QString::fromLatin1(QUrl::toPercentEncoding(id));
}

QString decodeId(const QString &key) {
    return QUrl::fromPercentEncoding(key.toLatin1());
}

bool validId(const QString &id) {
    return !id.isEmpty() && id.size() <= kMaxIdLength;
}

/// The file holds pairing tokens (Config): keep it owner-only after every write.
void restrictFile(const QString &path) {
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner);
}

void prepareFile(const QString &path) {
    if (QFileInfo::exists(path))
        return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
}

QImage cropSquare(const QImage &source) {
    const int side = qMin(source.width(), source.height());
    return source.copy((source.width() - side) / 2, (source.height() - side) / 2, side, side);
}
} // namespace

DeviceProfiles::DeviceProfiles(QObject *parent, const QString &settingsPath, const QString &dataDir)
    : QObject(parent)
    , _settingsPath(settingsPath.isEmpty() ? defaultSettingsPath() : settingsPath)
    , _dataDir(dataDir)
{
}

QString DeviceProfiles::defaultSettingsPath() {
    // Keep in sync with settingsFilePath() in config.cpp.
    return QDir::homePath() + "/.config/org.santech.FUP";
}

QString DeviceProfiles::dataDir() const {
    if (!_dataDir.isEmpty())
        return _dataDir;
    // QA override (like FUP_CACHE_DIR): QStandardPaths ignores HOME on macOS.
    const QString override = qEnvironmentVariable("FUP_DATA_DIR");
    if (QDir::isAbsolutePath(override) && !override.contains(".."))
        return override;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

QString DeviceProfiles::iconFilePath(const QString &id) const {
    QString name = encodeId(id);
    if (name.size() > 150)
        name = "h_" + QString::fromLatin1(QCryptographicHash::hash(id.toUtf8(), QCryptographicHash::Sha1).toHex());
    return dataDir() + "/device_icons/" + name + ".png";
}

// ---------------------------------------------------------------- reading

namespace {
QVariant readValue(const QString &path, const QString &id, const QString &field) {
    if (!validId(id) || !QFileInfo::exists(path))
        return QVariant();
    QSettings set(path, QSettings::IniFormat);
    set.beginGroup(kGroup);
    return set.value(encodeId(id) + "/" + field);
}
} // namespace

QString DeviceProfiles::customName(const QString &id) const {
    return sanitizeName(readValue(_settingsPath, id, "name").toString());
}

QString DeviceProfiles::phoneName(const QString &id) const {
    return sanitizeName(readValue(_settingsPath, id, "deviceName").toString());
}

void DeviceProfiles::setPhoneName(const QString &id, const QString &name) {
    if (!validId(id))
        return;
    const QString clean = sanitizeName(name);
    if (clean.isEmpty() || clean == phoneName(id))
        return;
    prepareFile(_settingsPath);
    {
        QSettings set(_settingsPath, QSettings::IniFormat);
        set.beginGroup(kGroup);
        set.setValue(encodeId(id) + "/deviceName", clean);
        set.endGroup();
        set.sync();
    }
    restrictFile(_settingsPath);
    emit profileChanged(id);
}

QString DeviceProfiles::displayName(const QString &id, const QString &fallback) const {
    QString name = customName(id);
    if (name.isEmpty())
        name = phoneName(id);
    if (name.isEmpty())
        name = sanitizeName(fallback);
    if (name.isEmpty())
        name = sanitizeName(modelHint(id));
    if (name.isEmpty())
        name = sanitizeName(id);
    if (name.isEmpty())
        name = tr("Unknown device", "cc.device.unknown");
    return name;
}

QString DeviceProfiles::iconPath(const QString &id) const {
    const QString value = readValue(_settingsPath, id, "icon").toString();
    if (value.isEmpty())
        return QString();
    if (!presetOf(value).isEmpty())
        return value;
    // Only the managed copy counts; a custom value that lost its file falls back to the default.
    if (value == iconFilePath(id) && QFileInfo::exists(value))
        return value;
    return QString();
}

QDateTime DeviceProfiles::firstSeen(const QString &id) const {
    const qint64 secs = readValue(_settingsPath, id, "firstSeen").toLongLong();
    return secs > 0 ? QDateTime::fromSecsSinceEpoch(secs) : QDateTime();
}

QDateTime DeviceProfiles::lastSeen(const QString &id) const {
    const qint64 secs = readValue(_settingsPath, id, "lastSeen").toLongLong();
    return secs > 0 ? QDateTime::fromSecsSinceEpoch(secs) : QDateTime();
}

QString DeviceProfiles::modelHint(const QString &id) const {
    return readValue(_settingsPath, id, "modelHint").toString();
}

QString DeviceProfiles::lastConnection(const QString &id) const {
    return readValue(_settingsPath, id, "lastConnection").toString();
}

QString DeviceProfiles::avdName(const QString &id) const {
    return readValue(_settingsPath, id, "avdName").toString();
}

void DeviceProfiles::setAvdName(const QString &id, const QString &avd) {
    if (!validId(id) || avd.isEmpty() || avd == avdName(id))
        return;
    prepareFile(_settingsPath);
    {
        QSettings set(_settingsPath, QSettings::IniFormat);
        set.beginGroup(kGroup);
        set.setValue(encodeId(id) + "/avdName", avd);
        set.endGroup();
        set.sync();
    }
    restrictFile(_settingsPath);
}

QStringList DeviceProfiles::knownDeviceIds() const {
    if (!QFileInfo::exists(_settingsPath))
        return {};
    QSettings set(_settingsPath, QSettings::IniFormat);
    set.beginGroup(kGroup);
    QList<QPair<qint64, QString>> items;
    const QStringList keys = set.childGroups();
    for (const QString &key : keys) {
        const QString id = decodeId(key);
        if (!validId(id))
            continue;
        items.append({set.value(key + "/lastSeen").toLongLong(), id});
    }
    std::sort(items.begin(), items.end(), [](const QPair<qint64, QString> &a, const QPair<qint64, QString> &b) {
        return a.first != b.first ? a.first > b.first : a.second < b.second;
    });
    QStringList ids;
    for (const auto &item : items)
        ids << item.second;
    return ids;
}

// ---------------------------------------------------------------- writing

bool DeviceProfiles::setProfile(const QString &id, const QString &name, const QString &iconValue, QString *error) {
    if (!validId(id)) {
        if (error)
            *error = tr("Invalid device id.", "cc.err.id");
        return false;
    }

    QString storedIcon;
    if (iconValue.isEmpty()) {
        storedIcon.clear();
    } else if (!presetOf(iconValue).isEmpty()) {
        storedIcon = presetValue(presetOf(iconValue));
    } else {
        const QString target = iconFilePath(id);
        if (QFileInfo(iconValue).absoluteFilePath() == QFileInfo(target).absoluteFilePath()
            && QFileInfo::exists(target)) {
            storedIcon = target; // already the managed copy: nothing to do
        } else {
            QImage image;
            if (!loadIconImage(iconValue, &image, error))
                return false;
            QDir().mkpath(QFileInfo(target).absolutePath());
            QSaveFile out(target);
            if (!out.open(QIODevice::WriteOnly) || !image.save(&out, "PNG") || !out.commit()) {
                if (error)
                    *error = tr("Could not save the icon.", "cc.err.save");
                return false;
            }
            out.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
            storedIcon = target;
        }
    }

    const QString previous = readValue(_settingsPath, id, "icon").toString();
    prepareFile(_settingsPath);
    {
        QSettings set(_settingsPath, QSettings::IniFormat);
        set.beginGroup(kGroup);
        const QString base = encodeId(id) + "/";
        const QString clean = sanitizeName(name);
        if (clean.isEmpty())
            set.remove(base + "name");
        else
            set.setValue(base + "name", clean);
        if (storedIcon.isEmpty())
            set.remove(base + "icon");
        else
            set.setValue(base + "icon", storedIcon);
        if (!set.contains(base + "firstSeen")) {
            const qint64 now = QDateTime::currentSecsSinceEpoch();
            set.setValue(base + "firstSeen", now);
            set.setValue(base + "lastSeen", now);
        }
        set.endGroup();
        set.sync();
    }
    restrictFile(_settingsPath);

    // A custom icon replaced by a preset or the default leaves a file nobody references.
    const QString managed = iconFilePath(id);
    if (storedIcon != managed && (previous == managed || QFileInfo::exists(managed)))
        QFile::remove(managed);

    emit profileChanged(id);
    return true;
}

void DeviceProfiles::noteSeen(const QString &id, const QString &modelHintValue, const QString &lastConnectionValue) {
    if (!validId(id))
        return;
    prepareFile(_settingsPath);
    bool isNew = false;
    bool wrote = false;
    {
        QSettings set(_settingsPath, QSettings::IniFormat);
        set.beginGroup(kGroup);
        const QString base = encodeId(id) + "/";
        const qint64 now = QDateTime::currentSecsSinceEpoch();
        isNew = !set.contains(base + "firstSeen");
        if (isNew) {
            set.setValue(base + "firstSeen", now);
            wrote = true;
        }
        if (isNew || now - set.value(base + "lastSeen").toLongLong() >= kLastSeenStepSecs) {
            set.setValue(base + "lastSeen", now);
            wrote = true;
        }
        const QString hint = sanitizeName(modelHintValue);
        if (!hint.isEmpty() && set.value(base + "modelHint").toString() != hint) {
            set.setValue(base + "modelHint", hint);
            wrote = true;
        }
        if ((lastConnectionValue == "usb" || lastConnectionValue == "tcp" || lastConnectionValue == "link")
            && set.value(base + "lastConnection").toString() != lastConnectionValue) {
            set.setValue(base + "lastConnection", lastConnectionValue);
            wrote = true;
        }
        set.endGroup();
        if (wrote)
            set.sync();
    }
    if (wrote)
        restrictFile(_settingsPath);
    if (isNew)
        emit knownDevicesChanged();
}

void DeviceProfiles::forget(const QString &id) {
    if (!validId(id))
        return;
    if (QFileInfo::exists(_settingsPath)) {
        QSettings set(_settingsPath, QSettings::IniFormat);
        set.beginGroup(kGroup);
        set.remove(encodeId(id));
        set.endGroup();
        set.sync();
        restrictFile(_settingsPath);
    }
    QFile::remove(iconFilePath(id));
    emit profileChanged(id);
    emit knownDevicesChanged();
}

// ---------------------------------------------------------------- static helpers

QString DeviceProfiles::sanitizeName(const QString &name) {
    QString out;
    out.reserve(name.size());
    for (const QChar c : name) {
        if (c.category() == QChar::Other_Control || c.category() == QChar::Other_Format
            || c.category() == QChar::Separator_Line || c.category() == QChar::Separator_Paragraph)
            continue;
        out.append(c);
    }
    out = out.trimmed();
    if (out.size() > kMaxNameLength)
        out = out.left(kMaxNameLength).trimmed();
    return out;
}

QStringList DeviceProfiles::presetIds() {
    return {"phone", "tablet", "foldable"};
}

QString DeviceProfiles::presetValue(const QString &preset) {
    return QString::fromLatin1(kPresetPrefix) + preset;
}

QString DeviceProfiles::presetOf(const QString &iconValue) {
    if (!iconValue.startsWith(QLatin1String(kPresetPrefix)))
        return QString();
    const QString name = iconValue.mid(int(sizeof(kPresetPrefix)) - 1);
    return presetIds().contains(name) ? name : QString();
}

bool DeviceProfiles::loadIconImage(const QString &path, QImage *out, QString *error) {
    auto fail = [&](const QString &reason) {
        if (error)
            *error = reason;
        return false;
    };
    const QFileInfo info(path);
    if (!info.isFile() || !info.isReadable())
        return fail(tr("The file cannot be read.", "cc.err.read"));
    if (info.size() > kMaxImageBytes)
        return fail(tr("The image is bigger than 10 MB.", "cc.err.big"));

    QImageReader reader(info.absoluteFilePath());
    reader.setAutoTransform(true);
    if (!reader.canRead())
        return fail(tr("The file is not a supported image.", "cc.err.format"));
    const QSize size = reader.size();
    if (!size.isValid() || size.width() <= 0 || size.height() <= 0)
        return fail(tr("The file is not a supported image.", "cc.err.format"));
    if (qint64(size.width()) * size.height() > kMaxPixels)
        return fail(tr("The image is too large.", "cc.err.pixels"));
    if (size.width() > kMaxIconSize || size.height() > kMaxIconSize) {
        // Decode straight to the target size: vector and big images never get fully expanded.
        QSize scaled = size;
        scaled.scale(kMaxIconSize * 2, kMaxIconSize * 2, Qt::KeepAspectRatio);
        reader.setScaledSize(scaled);
    }
    QImage image = reader.read();
    if (image.isNull())
        return fail(tr("The file is not a supported image.", "cc.err.format"));

    image = cropSquare(image.convertToFormat(QImage::Format_ARGB32));
    if (image.width() > kMaxIconSize)
        image = image.scaled(kMaxIconSize, kMaxIconSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (out)
        *out = image;
    return true;
}

// ---------------------------------------------------------------- drawing

QPixmap DeviceProfiles::presetPixmap(const QString &preset, int size, qreal dpr, const QPalette &palette) {
    QPixmap pixmap(QSize(size, size) * dpr);
    pixmap.setDevicePixelRatio(dpr);
    pixmap.fill(Qt::transparent);

    QPainter p(&pixmap);
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal s = size;
    const QColor back = palette.color(QPalette::Highlight);
    const QColor fore = palette.color(QPalette::HighlightedText);

    QPainterPath tile;
    tile.addRoundedRect(QRectF(0, 0, s, s), s * 0.22, s * 0.22);
    p.fillPath(tile, back);

    p.setPen(QPen(fore, qMax<qreal>(1.2, s * 0.045), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(Qt::NoBrush);
    const qreal r = s * 0.07;
    if (preset == "tablet") {
        const QRectF body(s * 0.16, s * 0.26, s * 0.68, s * 0.48);
        p.drawRoundedRect(body, r, r);
        p.drawPoint(QPointF(body.right() - s * 0.06, body.center().y()));
    } else if (preset == "foldable") {
        const QRectF body(s * 0.22, s * 0.18, s * 0.56, s * 0.64);
        p.drawRoundedRect(body, r, r);
        p.drawLine(QPointF(body.center().x(), body.top() + s * 0.03), QPointF(body.center().x(), body.bottom() - s * 0.03));
        p.drawPoint(QPointF(body.right() - s * 0.05, body.top() + s * 0.08));
    } else {
        const QRectF body(s * 0.31, s * 0.15, s * 0.38, s * 0.70);
        p.drawRoundedRect(body, r, r);
        p.drawLine(QPointF(body.center().x() - s * 0.05, body.bottom() - s * 0.07),
                   QPointF(body.center().x() + s * 0.05, body.bottom() - s * 0.07));
    }
    return pixmap;
}

QPixmap DeviceProfiles::icon(const QString &id, int size, qreal dpr, const QPalette &palette) const {
    const QString value = iconPath(id);
    if (!value.isEmpty() && presetOf(value).isEmpty()) {
        QImage image(value);
        if (!image.isNull()) {
            const QSize target = QSize(size, size) * dpr;
            QPixmap pixmap(target);
            pixmap.setDevicePixelRatio(dpr);
            pixmap.fill(Qt::transparent);
            QPainter p(&pixmap);
            p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
            QPainterPath clip;
            clip.addRoundedRect(QRectF(0, 0, size, size), size * 0.22, size * 0.22);
            p.setClipPath(clip);
            p.drawImage(QRectF(0, 0, size, size), image);
            return pixmap;
        }
    }
    const QString preset = presetOf(value);
    return presetPixmap(preset.isEmpty() ? QStringLiteral("phone") : preset, size, dpr, palette);
}

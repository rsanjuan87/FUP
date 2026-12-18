#include "mac_notifier_apps.h"

#ifdef Q_OS_MAC

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QProcess>
#include <QSaveFile>
#include <QThreadPool>
#include <QUuid>
#include <QXmlStreamWriter>
#include <unistd.h>

#include "Defs.h"
#include "mac_icns.h"

namespace {

constexpr qint64 kMaxFileBytes = 64 * 1024;
constexpr qint64 kMaxResponseAgeSecs = 10 * 60;  // an old click must never open an app later
constexpr int kMaxResponsesPerRead = 100;
constexpr int kMaxTrackedIdentities = 1024;

const char kLsRegister[] =
    "/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister";

QString rootDir() { return Defs::localPath(QStringLiteral("notifier")); }
QString appsDir() { return rootDir() + QStringLiteral("apps"); }
QString inboxDir() { return rootDir() + QStringLiteral("inbox"); }

QString helperBinary()
{
    return QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/fup_notifier"));
}

bool isSafePackage(const QString &pkg)
{
    if (pkg.isEmpty() || pkg.size() > 255)
        return false;
    for (const QChar c : pkg) {
        if (!(c.isLetterOrNumber() && c.unicode() < 128) && c != QLatin1Char('.') && c != QLatin1Char('_'))
            return false;
    }
    return true;
}

QString deviceHash(const QString &deviceId)
{
    return QString::fromLatin1(QCryptographicHash::hash(deviceId.toUtf8(), QCryptographicHash::Sha1)
                                   .toHex().left(10));
}

bool makePrivateDir(const QString &path)
{
    if (!QDir().mkpath(path))
        return false;
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return true;
}

QString plainText(const QString &text, int maxLength)
{
    QString out;
    for (const QChar c : text) {
        if (c.category() == QChar::Other_Control)
            continue;
        out.append(c);
        if (out.size() >= maxLength)
            break;
    }
    return out.trimmed();
}

struct BuildParams {
    QString bundlePath, bundleId, label, iconFile, helper, spoolDir, inboxDir, fupExecutable, fupBundleId;
};

bool writeInfoPlist(const QString &path, const BuildParams &p)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    QXmlStreamWriter w(&f);
    w.setAutoFormatting(true);
    w.writeStartDocument(QStringLiteral("1.0"));
    w.writeDTD(QStringLiteral("<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                              "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">"));
    w.writeStartElement(QStringLiteral("plist"));
    w.writeAttribute(QStringLiteral("version"), QStringLiteral("1.0"));
    w.writeStartElement(QStringLiteral("dict"));
    auto str = [&w](const char *key, const QString &value) {
        w.writeTextElement(QStringLiteral("key"), QLatin1String(key));
        w.writeTextElement(QStringLiteral("string"), value);
    };
    str("CFBundleExecutable", QStringLiteral("notifier"));
    str("CFBundleIdentifier", p.bundleId);
    str("CFBundleName", p.label);
    str("CFBundleDisplayName", p.label);
    str("CFBundlePackageType", QStringLiteral("APPL"));
    str("CFBundleVersion", QStringLiteral("1"));
    str("CFBundleShortVersionString", QStringLiteral("1.0"));
    str("CFBundleIconFile", QStringLiteral("icon"));
    str("LSMinimumSystemVersion", QStringLiteral("11.0"));
    str("FUPSpoolDir", p.spoolDir);
    str("FUPInboxDir", p.inboxDir);
    str("FUPExecutable", p.fupExecutable);
    str("FUPAppBundleId", p.fupBundleId);
    w.writeTextElement(QStringLiteral("key"), QStringLiteral("LSUIElement"));
    w.writeEmptyElement(QStringLiteral("true"));
    w.writeEndElement(); // dict
    w.writeEndElement(); // plist
    w.writeEndDocument();
    return !w.hasError() && f.error() == QFile::NoError;
}

// Creates (or refreshes) one notifier app. Runs on a worker thread; returns an error text, or an
// empty string on success. A bundle whose stamp still matches is reused as it is.
QString buildBundle(const BuildParams &p)
{
    const QFileInfo icon(p.iconFile), helper(p.helper);
    if (!icon.isFile() || !helper.isFile())
        return QStringLiteral("icon or helper missing");
    const QString stamp = QStringList{QStringLiteral("v1"), p.bundleId, p.label,
                                      QString::number(icon.size()),
                                      QString::number(icon.lastModified().toSecsSinceEpoch()),
                                      QString::number(helper.size()),
                                      QString::number(helper.lastModified().toSecsSinceEpoch()),
                                      p.spoolDir, p.inboxDir, p.fupExecutable, p.fupBundleId}
                              .join(QLatin1Char('\n'));
    const QString stampPath = p.bundlePath + QStringLiteral("/Contents/Resources/fup_notifier.stamp");
    {
        QFile existing(stampPath);
        if (existing.open(QIODevice::ReadOnly) && QString::fromUtf8(existing.readAll()) == stamp
            && QFileInfo(p.bundlePath + QStringLiteral("/Contents/MacOS/notifier")).isExecutable())
            return QString();
    }

    if (!p.bundlePath.endsWith(QStringLiteral(".app")))
        return QStringLiteral("unexpected bundle path");
    QDir(p.bundlePath).removeRecursively();
    const QString macos = p.bundlePath + QStringLiteral("/Contents/MacOS");
    const QString resources = p.bundlePath + QStringLiteral("/Contents/Resources");
    if (!QDir().mkpath(macos) || !QDir().mkpath(resources))
        return QStringLiteral("cannot create bundle folders");
    const QString exe = macos + QStringLiteral("/notifier");
    if (!QFile::copy(p.helper, exe)
        || !QFile::setPermissions(exe, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                           | QFile::ReadGroup | QFile::ExeGroup
                                           | QFile::ReadOther | QFile::ExeOther))
        return QStringLiteral("cannot copy the helper");
    QString err;
    if (!MacIcns::build(p.iconFile, resources + QStringLiteral("/icon.icns"), &err))
        return err;
    if (!writeInfoPlist(p.bundlePath + QStringLiteral("/Contents/Info.plist"), p))
        return QStringLiteral("cannot write Info.plist");
    QFile s(stampPath);
    if (!s.open(QIODevice::WriteOnly | QIODevice::Truncate) || s.write(stamp.toUtf8()) < 0)
        return QStringLiteral("cannot write the stamp");
    s.close();
    // Ad hoc signature with a stable identifier: macOS tracks notification settings by it.
    if (!MacIcns::runTool(QStringLiteral("/usr/bin/codesign"),
                          {QStringLiteral("--force"), QStringLiteral("--sign"), QStringLiteral("-"),
                           QStringLiteral("--identifier"), p.bundleId, p.bundlePath}, &err))
        return err;
    // Best effort: lets Notification Center resolve the name and icon right away.
    QString ignored;
    MacIcns::runTool(QString::fromLatin1(kLsRegister), {QStringLiteral("-f"), p.bundlePath}, &ignored);
    return QString();
}

} // namespace

struct MacNotifierApps::Slot {
    struct Queued { Origin origin; Message message; };
    QString bundleId, bundlePath, spoolDir;
    bool ready = false;
    bool building = false;
    bool failed = false;
    QList<Queued> queue;
};

MacNotifierApps::MacNotifierApps(QObject *parent) : QObject(parent) {}

bool MacNotifierApps::available() const
{
    return QFileInfo(helperBinary()).isFile();
}

QString MacNotifierApps::bundleIdFor(const QString &deviceId, const QString &pkgId) const
{
    QString pkg = pkgId;
    pkg.replace(QLatin1Char('_'), QLatin1Char('-'));
    QString id = QStringLiteral("org.santech.fup.notifier.") + deviceHash(deviceId) + QLatin1Char('.') + pkg;
    if (m_generation > 0)
        id += QStringLiteral(".g") + QString::number(m_generation);
    return id;
}

static QByteArray postJson(const MacNotifierApps::Origin &origin, const MacNotifierApps::Message &m)
{
    QJsonArray actions;
    for (const MacNotifications::Action &a : m.actions) {
        QJsonObject o;
        o.insert(QStringLiteral("index"), a.index);
        o.insert(QStringLiteral("title"), a.title);
        o.insert(QStringLiteral("reply"), a.hasReply);
        actions.append(o);
    }
    QJsonObject o;
    o.insert(QStringLiteral("op"), QStringLiteral("post"));
    o.insert(QStringLiteral("id"), m.identity);
    o.insert(QStringLiteral("title"), m.title);
    o.insert(QStringLiteral("subtitle"), m.subtitle);
    o.insert(QStringLiteral("body"), m.body);
    o.insert(QStringLiteral("thread"), m.threadId);
    o.insert(QStringLiteral("silent"), m.silent);
    o.insert(QStringLiteral("sound"), m.sound);
    o.insert(QStringLiteral("deviceId"), origin.deviceId);
    o.insert(QStringLiteral("pkgId"), origin.pkgId);
    o.insert(QStringLiteral("actions"), actions);
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

bool MacNotifierApps::post(const Origin &origin, const Message &message)
{
    if (!available() || origin.deviceId.isEmpty() || !isSafePackage(origin.pkgId)
        || !QFileInfo(origin.iconFile).isFile() || message.identity.isEmpty())
        return false;

    const QString bundleId = bundleIdFor(origin.deviceId, origin.pkgId);
    Slot *slot = m_slots.value(bundleId, nullptr);
    if (slot == nullptr) {
        slot = new Slot;
        slot->bundleId = bundleId;
        slot->bundlePath = appsDir() + QLatin1Char('/') + deviceHash(origin.deviceId) + QLatin1Char('/')
                           + origin.pkgId
                           + (m_generation > 0 ? QStringLiteral(".g") + QString::number(m_generation) : QString())
                           + QStringLiteral(".app");
        slot->spoolDir = rootDir() + QStringLiteral("spool/") + bundleId;
        m_slots.insert(bundleId, slot);
    }
    if (slot->failed)
        return false;

    if (m_identityBundle.size() > kMaxTrackedIdentities)
        m_identityBundle.clear();
    m_identityBundle.insert(message.identity, bundleId);

    if (slot->ready) {
        dispatch(*slot, postJson(origin, message));
        return true;
    }
    slot->queue.append({origin, message});
    if (slot->building)
        return true;
    slot->building = true;

    BuildParams params;
    params.bundlePath = slot->bundlePath;
    params.bundleId = bundleId;
    params.label = plainText(origin.label, 64).isEmpty() ? origin.pkgId : plainText(origin.label, 64);
    params.iconFile = origin.iconFile;
    params.helper = helperBinary();
    params.spoolDir = slot->spoolDir;
    params.inboxDir = inboxDir();
    params.fupExecutable = QCoreApplication::applicationFilePath();
    params.fupBundleId = m_fupBundleId;
    const QPointer<MacNotifierApps> self(this);
    QThreadPool::globalInstance()->start(QRunnable::create([self, params]() {
        const QString error = buildBundle(params);
        if (!error.isEmpty())
            qWarning() << "notifier app not created for" << params.bundleId << error;
        if (self.isNull())
            return;
        QMetaObject::invokeMethod(self.data(), [self, id = params.bundleId, ok = error.isEmpty()]() {
            if (!self.isNull())
                self->bundleReady(id, ok);
        }, Qt::QueuedConnection);
    }));
    return true;
}

void MacNotifierApps::bundleReady(const QString &bundleId, bool ok)
{
    Slot *slot = m_slots.value(bundleId, nullptr);
    if (slot == nullptr)
        return;
    slot->building = false;
    const QList<Slot::Queued> queued = slot->queue;
    slot->queue.clear();
    if (!ok) {
        slot->failed = true;
        for (const Slot::Queued &q : queued) {
            m_identityBundle.remove(q.message.identity);
            emit fallback(q.origin, q.message);
        }
        return;
    }
    slot->ready = true;
    for (const Slot::Queued &q : queued)
        dispatch(*slot, postJson(q.origin, q.message));
}

void MacNotifierApps::dispatch(const Slot &slot, const QByteArray &json)
{
    if (!makePrivateDir(slot.spoolDir))
        return;
    QSaveFile file(slot.spoolDir + QLatin1Char('/') + QString::number(QDateTime::currentMSecsSinceEpoch())
                   + QLatin1Char('-') + QUuid::createUuid().toString(QUuid::WithoutBraces)
                   + QStringLiteral(".json"));
    if (!file.open(QIODevice::WriteOnly)
        || !file.setPermissions(QFile::ReadOwner | QFile::WriteOwner)
        || file.write(json) != json.size() || !file.commit()) {
        qWarning() << "cannot hand work to the notifier app" << slot.bundleId;
        return;
    }
    // Starts the helper, or wakes it when it is still running (it rescans the spool anyway).
    QProcess::startDetached(QStringLiteral("/usr/bin/open"),
                            {QStringLiteral("-g"), QStringLiteral("-a"), slot.bundlePath});
}

bool MacNotifierApps::owns(const QString &identity) const
{
    return m_identityBundle.contains(identity);
}

void MacNotifierApps::remove(const QString &identity)
{
    const QString bundleId = m_identityBundle.take(identity);
    const Slot *slot = m_slots.value(bundleId, nullptr);
    if (slot == nullptr || !slot->ready)
        return;
    QJsonObject o;
    o.insert(QStringLiteral("op"), QStringLiteral("remove"));
    o.insert(QStringLiteral("id"), identity);
    dispatch(*slot, QJsonDocument(o).toJson(QJsonDocument::Compact));
}

void MacNotifierApps::removeAll()
{
    qDeleteAll(m_slots);
    m_slots.clear();
    m_identityBundle.clear();
    // Move the folders away at once (new bundles are written to fresh ones), then forget the old
    // bundles in LaunchServices and delete them off the UI thread.
    const QString stamp = QString::number(QDateTime::currentMSecsSinceEpoch());
    const QString oldApps = rootDir() + QStringLiteral("removed-apps-") + stamp;
    const bool moved = QDir().rename(appsDir(), oldApps);
    QDir(rootDir() + QStringLiteral("spool")).removeRecursively();
    if (!moved)
        return;
    QThreadPool::globalInstance()->start(QRunnable::create([oldApps]() {
        QString ignored;
        const QDir apps(oldApps);
        for (const QString &group : apps.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks)) {
            const QDir inner(apps.filePath(group));
            for (const QString &name : inner.entryList({QStringLiteral("*.app")}, QDir::Dirs | QDir::NoSymLinks))
                MacIcns::runTool(QString::fromLatin1(kLsRegister),
                                 {QStringLiteral("-u"), inner.filePath(name)}, &ignored);
        }
        QDir(oldApps).removeRecursively();
    }));
}

QList<MacNotifierApps::Response> MacNotifierApps::takeResponses()
{
    QList<Response> out;
    const QDir dir(inboxDir());
    const QFileInfoList files = dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files | QDir::NoSymLinks,
                                                  QDir::Time | QDir::Reversed);
    int count = 0;
    for (const QFileInfo &info : files) {
        if (++count > kMaxResponsesPerRead)
            break;
        const QString path = info.absoluteFilePath();
        const bool trusted = info.ownerId() == geteuid() && info.size() > 0 && info.size() <= kMaxFileBytes
                             && info.lastModified().secsTo(QDateTime::currentDateTime()) <= kMaxResponseAgeSecs;
        QByteArray data;
        if (trusted) {
            QFile f(path);
            if (f.open(QIODevice::ReadOnly))
                data = f.readAll();
        }
        QFile::remove(path);
        const QJsonObject o = QJsonDocument::fromJson(data).object();
        Response r;
        r.kind = o.value(QStringLiteral("kind")).toString();
        r.identity = o.value(QStringLiteral("id")).toString();
        r.deviceId = o.value(QStringLiteral("deviceId")).toString();
        r.pkgId = o.value(QStringLiteral("pkgId")).toString();
        r.index = o.value(QStringLiteral("index")).toInt();
        r.reply = o.value(QStringLiteral("reply")).toString();
        r.bundleId = o.value(QStringLiteral("bundleId")).toString();
        r.label = plainText(o.value(QStringLiteral("label")).toString(), 128);
        if (r.kind == QLatin1String("denied")) {
            // Only the bundle id of one of our own notifier apps is accepted.
            if (!r.bundleId.startsWith(QLatin1String("org.santech.fup.notifier.")) || r.bundleId.size() > 300)
                continue;
            out.append(r);
            continue;
        }
        if ((r.kind != QLatin1String("tap") && r.kind != QLatin1String("dismiss")
             && r.kind != QLatin1String("act")) || r.identity.isEmpty() || r.identity.size() > 512
            || r.deviceId.size() > 256 || r.pkgId.size() > 256)
            continue;
        out.append(r);
    }
    return out;
}

#endif // Q_OS_MAC

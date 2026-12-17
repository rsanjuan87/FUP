#include "tools_manager.h"

#include "config.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QUuid>

namespace {

/// Largest download accepted. The biggest real file is the scrcpy client archive.
constexpr qint64 kMaxDownloadBytes = 300LL * 1024 * 1024;
constexpr qint64 kMaxManifestBytes = 256 * 1024;
constexpr int kMaxArchiveEntries = 50000;
constexpr qint64 kCheckIntervalSecs = 24 * 60 * 60;

const char *const kIds[ToolsManager::kToolCount] = {"adb", "scrcpy", "scrcpy-server"};

QString nowIso() {
    return QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
}

bool isLoopbackHost(const QString &host) {
    const QString h = host.toLower();
    return h == QLatin1String("localhost") || h == QLatin1String("127.0.0.1")
           || h == QLatin1String("::1") || h == QLatin1String("[::1]");
}

/// A version string used in a folder name: no separators, no dots-only names.
bool isSafeVersion(const QString &v) {
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._+-]{0,39}$"));
    return re.match(v).hasMatch() && !v.contains(QLatin1String(".."));
}

/// Waits for a short process and returns its stdout+stderr. Empty when it did not start.
QString runQuick(const QString &program, const QStringList &args, int timeoutMs = 2500) {
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForStarted(1500))
        return QString();
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(500);
        return QString();
    }
    return QString::fromUtf8(p.readAll());
}

} // namespace

// ---------------------------------------------------------------------------------------------
// Static helpers
// ---------------------------------------------------------------------------------------------

ToolsManager &ToolsManager::instance()
{
    static ToolsManager *inst = new ToolsManager(QCoreApplication::instance());
    return *inst;
}

QString ToolsManager::toolId(Tool t)
{
    return QString::fromLatin1(kIds[t]);
}

QString ToolsManager::toolLabel(Tool t)
{
    switch (t) {
    case Adb: return tr("Android Debug Bridge (adb)", "tools.name.adb");
    case Scrcpy: return tr("Screen mirroring (scrcpy)", "tools.name.scrcpy");
    case ScrcpyServer: return tr("Mirroring server for the phone", "tools.name.scrcpy_server");
    }
    return QString();
}

QString ToolsManager::platformKey()
{
    const QString arch = QSysInfo::currentCpuArchitecture();
    const bool arm = arch.startsWith(QLatin1String("arm64")) || arch == QLatin1String("aarch64");
    const bool x64 = arch == QLatin1String("x86_64") || arch == QLatin1String("amd64");
#if defined(Q_OS_MACOS)
    if (arm) return QStringLiteral("macos-arm64");
    if (x64) return QStringLiteral("macos-x64");
#elif defined(Q_OS_LINUX)
    if (x64) return QStringLiteral("linux-x64");
#elif defined(Q_OS_WIN)
    if (x64) return QStringLiteral("windows-x64");
#endif
    Q_UNUSED(arm);
    Q_UNUSED(x64);
    return QString();
}

bool ToolsManager::qaEnabled()
{
    return qgetenv("FUP_QA") == "1";
}

QString ToolsManager::dataRoot()
{
    const QString env = QString::fromLocal8Bit(qgetenv("FUP_DATA_DIR"));
    if (!env.isEmpty() && QDir::isAbsolutePath(env)
            && !env.split(QRegularExpression(QStringLiteral("[/\\\\]"))).contains(QStringLiteral("..")))
        return QDir::cleanPath(env);
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

bool ToolsManager::isAcceptableUrl(const QUrl &url)
{
    if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty())
        return false;
    if (url.scheme() == QLatin1String("https"))
        return true;
    return url.scheme() == QLatin1String("http") && qaEnabled()
           && qgetenv("FUP_TOOLS_ALLOW_LOCAL_HTTP") == "1" && isLoopbackHost(url.host());
}

bool ToolsManager::isSafeArchiveEntry(const QString &entry, QString *why)
{
    auto reject = [&](const char *reason) {
        if (why)
            *why = QString::fromLatin1(reason);
        return false;
    };
    if (entry.isEmpty() || entry.size() > 1024)
        return reject("empty or too long");
    for (const QChar c : entry) {
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            return reject("control character");
    }
    if (entry.startsWith(QLatin1Char('/')) || entry.startsWith(QLatin1Char('\\')))
        return reject("absolute path");
    if (entry.size() >= 2 && entry.at(1) == QLatin1Char(':'))
        return reject("drive path");
    QString normalized = entry;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    const QStringList parts = normalized.split(QLatin1Char('/'));
    for (const QString &part : parts) {
        if (part == QLatin1String(".."))
            return reject("parent directory component");
    }
    return true;
}

bool ToolsManager::treeStaysInside(const QString &root, QString *why)
{
    const QString plain = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
    const QString canon = QFileInfo(root).canonicalFilePath();
    auto inside = [&](const QString &p) {
        for (const QString &base : {plain, canon}) {
            if (!base.isEmpty() && (p == base || p.startsWith(base + QLatin1Char('/'))))
                return true;
        }
        return false;
    };
    QDirIterator it(root, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories); // symlinked folders are not followed
    while (it.hasNext()) {
        const QFileInfo fi(it.next());
        if (fi.isSymLink()) {
            const QString target = fi.symLinkTarget();
            QString resolved = QFileInfo(target).canonicalFilePath();
            if (resolved.isEmpty())
                resolved = QDir::cleanPath(target); // dangling link: judge the written target
            if (!inside(resolved)) {
                if (why)
                    *why = QStringLiteral("link outside the folder: ") + fi.fileName();
                return false;
            }
        } else {
            const QString resolved = fi.canonicalFilePath();
            if (!inside(resolved)) {
                if (why)
                    *why = QStringLiteral("entry outside the folder: ") + fi.fileName();
                return false;
            }
        }
    }
    return true;
}

int ToolsManager::compareVersions(const QString &a, const QString &b)
{
    static const QRegularExpression digits(QStringLiteral("\\d+"));
    auto numbers = [](const QString &s) {
        QList<qint64> out;
        QRegularExpressionMatchIterator it = digits.globalMatch(s);
        while (it.hasNext())
            out.append(it.next().captured(0).toLongLong());
        return out;
    };
    const QList<qint64> x = numbers(a);
    const QList<qint64> y = numbers(b);
    const int n = qMax(x.size(), y.size());
    for (int i = 0; i < n; ++i) {
        const qint64 l = i < x.size() ? x.at(i) : 0;
        const qint64 r = i < y.size() ? y.at(i) : 0;
        if (l != r)
            return l < r ? -1 : 1;
    }
    return 0;
}

// ---------------------------------------------------------------------------------------------
// Manifest
// ---------------------------------------------------------------------------------------------

ToolsManager::Manifest ToolsManager::parseManifest(const QByteArray &json, QString *error,
                                                   const QString &platform)
{
    Manifest m;
    auto fail = [&](const QString &why) {
        if (error)
            *error = why;
        return Manifest();
    };
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject())
        return fail(QStringLiteral("not a JSON object"));
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schema")).toInt() != 1)
        return fail(QStringLiteral("unsupported schema"));
    const QString release = root.value(QStringLiteral("release")).toString();
    if (release.isEmpty() || release.size() > 64)
        return fail(QStringLiteral("missing release"));
    const QJsonObject tools = root.value(QStringLiteral("tools")).toObject();
    m.release = release;

    static const QRegularExpression shaRe(QStringLiteral("^[0-9a-fA-F]{64}$"));
    for (int i = 0; i < kToolCount; ++i) {
        const QJsonObject tool = tools.value(toolId(static_cast<Tool>(i))).toObject();
        if (tool.isEmpty())
            continue;
        const QString version = tool.value(QStringLiteral("version")).toString();
        if (!isSafeVersion(version))
            continue;
        QJsonObject spec;
        if (tool.contains(QStringLiteral("platforms")))
            spec = tool.value(QStringLiteral("platforms")).toObject().value(platform).toObject();
        else
            spec = tool; // platform independent file (the scrcpy server)
        Entry e;
        e.version = version;
        e.url = QUrl(spec.value(QStringLiteral("url")).toString(), QUrl::StrictMode);
        e.sha256 = spec.value(QStringLiteral("sha256")).toString().toLower();
        e.archive = spec.value(QStringLiteral("archive")).toString();
        e.binary = spec.value(QStringLiteral("binary")).toString();
        if (!isAcceptableUrl(e.url) || !shaRe.match(e.sha256).hasMatch())
            continue;
        if (e.archive != QLatin1String("zip") && e.archive != QLatin1String("tar.gz")
                && e.archive != QLatin1String("none"))
            continue;
        if (!isSafeArchiveEntry(e.binary) || e.binary.endsWith(QLatin1Char('/')))
            continue;
        e.valid = true;
        m.entries[i] = e;
    }
    m.valid = true;
    return m;
}

QString ToolsManager::acceptedManifestPath() const
{
    return dataRoot() + QStringLiteral("/tools_manifest_accepted.json");
}

void ToolsManager::loadManifest()
{
    const QString platform = platformKey();
    QByteArray embedded;
    if (qaEnabled()) {
        const QString file = QString::fromLocal8Bit(qgetenv("FUP_TOOLS_MANIFEST_FILE"));
        if (!file.isEmpty() && QDir::isAbsolutePath(file)) {
            QFile f(file);
            if (f.open(QIODevice::ReadOnly))
                embedded = f.read(kMaxManifestBytes);
        }
    }
    const bool overridden = !embedded.isEmpty();
    if (!overridden) {
        QFile f(QStringLiteral(":/tools_manifest.json"));
        if (f.open(QIODevice::ReadOnly))
            embedded = f.read(kMaxManifestBytes);
    }
    QString err;
    active_ = parseManifest(embedded, &err, platform);
    if (!active_.valid)
        qWarning() << "tools manifest not usable:" << err;

    // A remote manifest the user accepted earlier wins when it is newer than the embedded one.
    if (!overridden) {
        QFile f(acceptedManifestPath());
        if (f.open(QIODevice::ReadOnly)) {
            const Manifest accepted = parseManifest(f.read(kMaxManifestBytes), &err, platform);
            if (accepted.valid && (!active_.valid
                                   || compareVersions(accepted.release, active_.release) > 0))
                active_ = accepted;
        }
    }
}

bool ToolsManager::acceptUpdate()
{
    if (!pending_.valid)
        return false;
    QDir().mkpath(dataRoot());
    QSaveFile f(acceptedManifestPath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(pendingRaw_);
        f.commit();
    }
    active_ = pending_;
    pending_ = Manifest();
    pendingRaw_.clear();
    emit statusChanged();
    return true;
}

// ---------------------------------------------------------------------------------------------
// Construction and installed state
// ---------------------------------------------------------------------------------------------

ToolsManager::ToolsManager(QObject *parent) : QObject(parent)
{
    nam_ = new QNetworkAccessManager(this);
    for (int i = 0; i < kToolCount; ++i)
        preferSystem_[i] = Config::readSetting(
            QStringLiteral("tools/preferSystem/") + toolId(static_cast<Tool>(i)), false).toBool();
    loadManifest();
}

const QHash<QString, ToolsManager::Installed> &ToolsManager::installed() const
{
    if (installedLoaded_)
        return installed_;
    installedLoaded_ = true;
    installed_.clear();
    QFile f(dataRoot() + QStringLiteral("/installed.json"));
    if (!f.open(QIODevice::ReadOnly))
        return installed_;
    const QJsonObject tools = QJsonDocument::fromJson(f.read(1024 * 1024)).object()
                                  .value(QStringLiteral("tools")).toObject();
    const QString binRoot = QDir::cleanPath(dataRoot() + QStringLiteral("/bin")) + QLatin1Char('/');
    for (int i = 0; i < kToolCount; ++i) {
        const QString id = toolId(static_cast<Tool>(i));
        const QJsonObject o = tools.value(id).toObject();
        Installed in;
        in.version = o.value(QStringLiteral("version")).toString();
        in.sha256 = o.value(QStringLiteral("sha256")).toString();
        in.path = QDir::cleanPath(o.value(QStringLiteral("path")).toString());
        in.installedAt = o.value(QStringLiteral("installedAt")).toString();
        // The file is ours, but never run a path that points outside the managed folder.
        if (!isSafeVersion(in.version) || !in.path.startsWith(binRoot))
            continue;
        installed_.insert(id, in);
    }
    return installed_;
}

bool ToolsManager::writeInstalled(const QHash<QString, Installed> &all)
{
    QJsonObject tools;
    for (auto it = all.constBegin(); it != all.constEnd(); ++it) {
        QJsonObject o;
        o.insert(QStringLiteral("tool"), it.key());
        o.insert(QStringLiteral("version"), it.value().version);
        o.insert(QStringLiteral("sha256"), it.value().sha256);
        o.insert(QStringLiteral("path"), it.value().path);
        o.insert(QStringLiteral("installedAt"), it.value().installedAt);
        tools.insert(it.key(), o);
    }
    QJsonObject root;
    root.insert(QStringLiteral("schema"), 1);
    root.insert(QStringLiteral("tools"), tools);
    QDir().mkpath(dataRoot());
    QSaveFile f(dataRoot() + QStringLiteral("/installed.json"));
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(QJsonDocument(root).toJson());
    if (!f.commit())
        return false;
    installed_ = all;
    installedLoaded_ = true;
    return true;
}

QString ToolsManager::managedPath(Tool tool) const
{
    const auto &all = installed();
    const auto it = all.constFind(toolId(tool));
    if (it == all.constEnd())
        return QString();
    const QFileInfo fi(it.value().path);
    return (fi.exists() && fi.isFile()) ? it.value().path : QString();
}

QString ToolsManager::managedVersion(Tool tool) const
{
    return managedPath(tool).isEmpty() ? QString() : installed().value(toolId(tool)).version;
}

bool ToolsManager::preferSystem(Tool tool) const
{
    return preferSystem_[tool];
}

void ToolsManager::setPreferSystem(Tool tool, bool prefer)
{
    if (preferSystem_[tool] == prefer)
        return;
    preferSystem_[tool] = prefer;
    Config::writeSetting(QStringLiteral("tools/preferSystem/") + toolId(tool), prefer);
    emit statusChanged();
}

void ToolsManager::invalidateCache()
{
    versionCache_.clear();
}

// ---------------------------------------------------------------------------------------------
// Resolution and status
// ---------------------------------------------------------------------------------------------

QString ToolsManager::findSystem(Tool tool)
{
    const QStringList extra = {QStringLiteral("/opt/homebrew/bin"), QStringLiteral("/usr/local/bin"),
                               QStringLiteral("/usr/bin")};
    auto find = [&](const QString &name) {
        QString found = QStandardPaths::findExecutable(name);
        if (found.isEmpty()) // an app opened from Finder or the dock has a minimal PATH
            found = QStandardPaths::findExecutable(name, extra);
        return found;
    };
    if (tool == Adb)
        return find(QStringLiteral("adb"));
    if (tool == Scrcpy)
        return find(QStringLiteral("scrcpy"));

    // The server is a plain file that ships next to the system scrcpy.
    QStringList dirs;
    const QString client = find(QStringLiteral("scrcpy"));
    if (!client.isEmpty()) {
        const QFileInfo real(QFileInfo(client).canonicalFilePath());
        dirs << real.absolutePath() << real.absolutePath() + QStringLiteral("/../share/scrcpy")
             << QFileInfo(client).absolutePath() + QStringLiteral("/../share/scrcpy");
    }
    dirs << QStringLiteral("/opt/homebrew/share/scrcpy") << QStringLiteral("/usr/local/share/scrcpy")
         << QStringLiteral("/usr/share/scrcpy");
    for (const QString &dir : dirs) {
        const QFileInfo fi(dir + QStringLiteral("/scrcpy-server"));
        if (fi.exists() && fi.isFile())
            return QDir::cleanPath(fi.absoluteFilePath());
    }
    return QString();
}

QString ToolsManager::customPath(Tool, const QString &stored) const
{
    const QString v = stored.trimmed();
    return (v.isEmpty() || v.startsWith(QLatin1Char('!'))) ? QString() : v;
}

QString ToolsManager::storedFromSettings(Tool tool) const
{
    switch (tool) {
    case Adb: return Config::readSetting(QStringLiteral("main/adbPath"), QStringLiteral("!adb")).toString();
    case Scrcpy: return Config::readSetting(QStringLiteral("main/scrcpyPath"), QStringLiteral("!scrcpy")).toString();
    case ScrcpyServer: return Config::readSetting(QStringLiteral("main/scrpcyServerPath"), QStringLiteral("!")).toString();
    }
    return QString();
}

QString ToolsManager::binaryVersion(Tool tool, const QString &path)
{
    if (path.isEmpty() || tool == ScrcpyServer)
        return QString();
    const QFileInfo fi(path);
    if (!fi.exists())
        return QString();
    const QString key = path + QLatin1Char('|') + QString::number(fi.lastModified().toSecsSinceEpoch());
    const auto cached = versionCache_.constFind(key);
    if (cached != versionCache_.constEnd())
        return cached.value();

    QString version;
    if (tool == Adb) {
        const QString out = runQuick(path, {QStringLiteral("version")});
        static const QRegularExpression full(QStringLiteral("^Version\\s+(\\S+)"),
                                             QRegularExpression::MultilineOption);
        static const QRegularExpression head(QStringLiteral("version\\s+(\\S+)"));
        const QRegularExpressionMatch m = full.match(out);
        version = m.hasMatch() ? m.captured(1) : head.match(out).captured(1);
    } else {
        const QString out = runQuick(path, {QStringLiteral("--version")});
        static const QRegularExpression re(QStringLiteral("^scrcpy\\s+(\\S+)"));
        version = re.match(out.section(QLatin1Char('\n'), 0, 0).trimmed()).captured(1);
    }
    versionCache_.insert(key, version);
    return version;
}

QString ToolsManager::clientVersion(Tool, const QString &stored)
{
    // `scrcpy --version` is only run for a client that FUP did not install itself.
    const QString managed = (preferSystem_[Scrcpy] ? QString() : managedPath(Scrcpy));
    if (!managed.isEmpty())
        return installed().value(toolId(Scrcpy)).version;
    const QString path = resolve(Scrcpy, stored);
    return QFileInfo(path).isAbsolute() ? binaryVersion(Scrcpy, path) : QString();
}

bool ToolsManager::managedServerUsable(const QString &storedClient)
{
    if (managedPath(ScrcpyServer).isEmpty())
        return false;
    const QString serverVersion = installed().value(toolId(ScrcpyServer)).version;
    const QString client = clientVersion(Scrcpy, storedClient);
    // scrcpy needs an exact match between client and server.
    return !client.isEmpty() && client == serverVersion;
}

QString ToolsManager::resolve(Tool tool, const QString &storedCustom)
{
    if (!preferSystem_[tool]) {
        if (tool == ScrcpyServer) {
            if (managedServerUsable(storedFromSettings(Scrcpy)))
                return managedPath(ScrcpyServer);
        } else {
            const QString managed = managedPath(tool);
            if (!managed.isEmpty())
                return managed;
        }
    }
    const QString custom = customPath(tool, storedCustom);
    if (!custom.isEmpty())
        return custom;
    const QString system = findSystem(tool);
    if (!system.isEmpty())
        return system;
    switch (tool) {
    case Adb: return QStringLiteral("adb");
    case Scrcpy: return QStringLiteral("scrcpy");
    case ScrcpyServer: return QString(); // scrcpy uses its own copy
    }
    return QString();
}

ToolsManager::ToolStatus ToolsManager::status(Tool tool)
{
    ToolStatus st;
    st.tool = tool;
    const Entry &e = active_.entries[tool];
    st.downloadable = active_.valid && e.valid;
    st.availableVersion = e.valid ? e.version : QString();
    st.managedVersion = managedVersion(tool);
    st.managedInstalled = !st.managedVersion.isEmpty();
    st.updateAvailable = st.managedInstalled && st.downloadable
                         && compareVersions(st.availableVersion, st.managedVersion) > 0;
    st.preferSystem = preferSystem_[tool];
    st.systemPath = findSystem(tool);
    st.systemFound = !st.systemPath.isEmpty();

    const QString stored = storedFromSettings(tool);
    const QString custom = customPath(tool, stored);
    const QString path = resolve(tool, stored);

    if (tool == ScrcpyServer) {
        const QString clientStored = storedFromSettings(Scrcpy);
        const QString clientPath = resolve(Scrcpy, clientStored);
        const bool clientManaged = !managedPath(Scrcpy).isEmpty() && !preferSystem_[Scrcpy];
        const QString clientVer = clientVersion(Scrcpy, clientStored);
        const bool clientFound = QFileInfo(clientPath).isAbsolute() && QFileInfo::exists(clientPath);
        if (!path.isEmpty() && path == managedPath(ScrcpyServer)) {
            st.found = true; st.source = Managed; st.path = path; st.version = st.managedVersion;
        } else if (!path.isEmpty() && !custom.isEmpty() && path == custom) {
            st.found = QFileInfo::exists(path); st.source = Custom; st.path = path;
        } else if (!path.isEmpty()) {
            st.found = true; st.source = System; st.path = path; st.version = clientVer;
        } else if (clientFound && !clientManaged) {
            // No server file located: the scrcpy install carries its own.
            st.found = true; st.source = System; st.version = clientVer;
        }
        if (clientManaged && st.source != Managed && custom.isEmpty()) {
            // The managed client has no built-in server: it needs the matching managed one.
            st.found = false;
            st.source = None;
            st.path.clear();
            st.versionMismatch = st.managedInstalled && st.managedVersion != clientVer;
        }
        return st;
    }

    if (!path.isEmpty() && path == managedPath(tool) && !preferSystem_[tool]) {
        st.found = true; st.source = Managed;
        st.version = st.managedVersion;
    } else if (!custom.isEmpty() && path == custom) {
        st.found = QFileInfo::exists(path); st.source = Custom;
        st.version = st.found ? binaryVersion(tool, path) : QString();
    } else if (st.systemFound && path == st.systemPath) {
        st.found = true; st.source = System;
        st.version = binaryVersion(tool, path);
    }
    st.path = st.found ? path : QString();
    if (tool == Scrcpy && st.found) {
        const ToolStatus server = status(ScrcpyServer);
        st.versionMismatch = server.versionMismatch
                             || (!server.version.isEmpty() && !st.version.isEmpty()
                                 && server.version != st.version && server.source == Managed);
    }
    return st;
}

QList<ToolsManager::ToolStatus> ToolsManager::statuses()
{
    QList<ToolStatus> out;
    for (int i = 0; i < kToolCount; ++i)
        out.append(status(static_cast<Tool>(i)));
    return out;
}

bool ToolsManager::requiredToolsReady()
{
    for (const ToolStatus &st : statuses()) {
        if (st.problem())
            return false;
    }
    return true;
}

QList<ToolsManager::Tool> ToolsManager::missingTools()
{
    QList<Tool> out;
    for (const ToolStatus &st : statuses()) {
        if (!st.downloadable)
            continue;
        if (!st.found || st.versionMismatch || (st.updateAvailable && st.source == Managed))
            out.append(st.tool);
    }
    // The client and the server always travel together.
    if (out.contains(Scrcpy) && !out.contains(ScrcpyServer) && active_.supports(ScrcpyServer))
        out.append(ScrcpyServer);
    if (out.contains(ScrcpyServer) && !out.contains(Scrcpy) && active_.supports(Scrcpy)
            && status(Scrcpy).source == Managed)
        out.append(Scrcpy);
    return out;
}

// ---------------------------------------------------------------------------------------------
// Remote manifest check
// ---------------------------------------------------------------------------------------------

void ToolsManager::startupCheck()
{
    if (!Config::readSetting(QStringLiteral("tools/checkUpdates"), true).toBool())
        return;
    const qint64 last = Config::readSetting(QStringLiteral("tools/lastCheck"), 0).toLongLong();
    if (QDateTime::currentSecsSinceEpoch() - last < kCheckIntervalSecs)
        return;
    QTimer::singleShot(4000, this, [this]() { checkForUpdates(); });
}

void ToolsManager::checkForUpdates()
{
    if (checkReply_)
        return;
    QString urlText = Config::readSetting(QStringLiteral("tools/manifestUrl")).toString().trimmed();
    if (urlText.isEmpty())
        urlText = Config::defaultToolsManifestUrl;
    if (qaEnabled() && !qgetenv("FUP_TOOLS_REMOTE_MANIFEST_URL").isEmpty())
        urlText = QString::fromLocal8Bit(qgetenv("FUP_TOOLS_REMOTE_MANIFEST_URL"));
    const QUrl url(urlText, QUrl::StrictMode);
    if (!isAcceptableUrl(url)) {
        emit updateCheckFinished(false, tr("The update address is not a secure (HTTPS) address.",
                                           "tools.err.insecure_manifest"));
        return;
    }
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(6);
    req.setTransferTimeout(20000);
    req.setRawHeader("User-Agent", "FUP-tools");
    checkBuffer_.clear();
    checkReply_ = nam_->get(req);
    QNetworkReply *reply = checkReply_;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
        checkBuffer_.append(reply->readAll());
        if (checkBuffer_.size() > kMaxManifestBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::redirected, this, [reply](const QUrl &to) {
        if (!isAcceptableUrl(to))
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        checkReply_ = nullptr;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || checkBuffer_.size() > kMaxManifestBytes
                || status != 200 || !isAcceptableUrl(reply->url())) {
            emit updateCheckFinished(false, tr("Could not check for tool updates.", "tools.err.check"));
            return;
        }
        Config::writeSetting(QStringLiteral("tools/lastCheck"), QDateTime::currentSecsSinceEpoch());
        QString err;
        const Manifest remote = parseManifest(checkBuffer_, &err, platformKey());
        if (!remote.valid) {
            emit updateCheckFinished(false, tr("The tools list from the server is not valid.",
                                               "tools.err.manifest_invalid"));
            return;
        }
        QStringList changed;
        for (int i = 0; i < kToolCount; ++i) {
            if (!remote.entries[i].valid)
                continue;
            if (!active_.entries[i].valid
                    || compareVersions(remote.entries[i].version, active_.entries[i].version) > 0)
                changed << toolId(static_cast<Tool>(i));
        }
        if (changed.isEmpty()) {
            pending_ = Manifest();
            pendingRaw_.clear();
        } else {
            pending_ = remote;
            pendingRaw_ = checkBuffer_;
        }
        emit updateCheckFinished(true, QString());
        if (!changed.isEmpty())
            emit updateAvailable(remote.release, changed);
    });
}

// ---------------------------------------------------------------------------------------------
// Install queue
// ---------------------------------------------------------------------------------------------

void ToolsManager::install(Tool tool)
{
    QList<Tool> wanted{tool};
    if (tool == Scrcpy && active_.supports(ScrcpyServer))
        wanted << ScrcpyServer;
    else if (tool == ScrcpyServer && active_.supports(Scrcpy) && status(Scrcpy).source == Managed)
        wanted << Scrcpy;
    for (const Tool t : wanted) {
        if (!isInstalling(t))
            queue_.append(t);
    }
    if (current_ < 0)
        QTimer::singleShot(0, this, &ToolsManager::startNext);
}

void ToolsManager::installAll()
{
    const QList<Tool> todo = missingTools();
    for (const Tool t : todo) {
        if (!isInstalling(t))
            queue_.append(t);
    }
    if (current_ < 0 && !queue_.isEmpty())
        QTimer::singleShot(0, this, &ToolsManager::startNext);
    else if (current_ < 0)
        QTimer::singleShot(0, this, [this]() { emit queueFinished(); }); // nothing to do
}

void ToolsManager::cancel(Tool tool)
{
    queue_.removeAll(tool);
    if (current_ == tool) {
        cancelled_ = true;
        if (reply_)
            reply_->abort();
        if (proc_)
            proc_->kill();
        if (!reply_ && !proc_)
            finishCurrent(false, tr("Cancelled.", "tools.err.cancelled"));
    }
}

void ToolsManager::cancelAll()
{
    queue_.clear();
    if (current_ >= 0)
        cancel(static_cast<Tool>(current_));
}

void ToolsManager::uninstall(Tool tool)
{
    if (current_ == tool)
        return;
    QHash<QString, Installed> all = installed();
    all.remove(toolId(tool));
    QDir(dataRoot() + QStringLiteral("/bin/") + toolId(tool)).removeRecursively();
    writeInstalled(all);
    invalidateCache();
    emit statusChanged();
}

void ToolsManager::cleanupTemp()
{
    if (!tempDir_.isEmpty())
        QDir(tempDir_).removeRecursively();
    tempDir_.clear();
    archivePath_.clear();
    stagingDir_.clear();
    delete hasher_;
    hasher_ = nullptr;
    if (outFile_) {
        outFile_->close();
        delete outFile_;
        outFile_ = nullptr;
    }
}

void ToolsManager::finishCurrent(bool ok, const QString &error)
{
    if (current_ < 0)
        return;
    const Tool tool = static_cast<Tool>(current_);
    ++gen_;
    cleanupTemp();
    if (reply_) {
        reply_->disconnect(this);
        reply_->deleteLater();
        reply_ = nullptr;
    }
    if (proc_) {
        proc_->disconnect(this);
        proc_->kill();
        proc_->deleteLater();
        proc_ = nullptr;
    }
    current_ = -1;
    cancelled_ = false;
    failure_.clear();
    invalidateCache();
    emit installFinished(tool, ok, error);
    emit statusChanged();
    if (queue_.isEmpty())
        emit queueFinished();
    else
        QTimer::singleShot(0, this, &ToolsManager::startNext);
}

void ToolsManager::startNext()
{
    if (current_ >= 0 || queue_.isEmpty())
        return;
    current_ = queue_.takeFirst();
    const Tool tool = static_cast<Tool>(current_);
    cancelled_ = false;
    failure_.clear();
    received_ = 0;
    entry_ = active_.entries[tool];
    ++gen_;
    emit installStarted(tool);
    if (!active_.valid || !entry_.valid) {
        finishCurrent(false, tr("No download is available for this computer.", "tools.err.unsupported"));
        return;
    }
    if (!isAcceptableUrl(entry_.url)) {
        finishCurrent(false, tr("The download address is not secure (HTTPS is required).", "tools.err.insecure_url"));
        return;
    }
    const QString tmpRoot = dataRoot() + QStringLiteral("/tmp");
    QDir().mkpath(tmpRoot);
    tempDir_ = tmpRoot + QLatin1Char('/') + toolId(tool) + QLatin1Char('-')
               + QUuid::createUuid().toString(QUuid::Id128);
    if (!QDir().mkpath(tempDir_)) {
        tempDir_.clear();
        finishCurrent(false, tr("Could not create a temporary folder.", "tools.err.tmp"));
        return;
    }
    QFile::setPermissions(tempDir_, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    archivePath_ = tempDir_ + QStringLiteral("/download.part");
    stagingDir_ = tempDir_ + QStringLiteral("/staging");
    outFile_ = new QFile(archivePath_);
    if (!outFile_->open(QIODevice::WriteOnly)) {
        finishCurrent(false, tr("Could not create a temporary folder.", "tools.err.tmp"));
        return;
    }
    hasher_ = new QCryptographicHash(QCryptographicHash::Sha256);
    startDownload();
}

void ToolsManager::startDownload()
{
    const Tool tool = static_cast<Tool>(current_);
    emit installStage(tool, tr("Downloading...", "tools.stage.download"));
    QNetworkRequest req(entry_.url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    req.setMaximumRedirectsAllowed(8);
    req.setTransferTimeout(30000);
    req.setRawHeader("User-Agent", "FUP-tools");
    reply_ = nam_->get(req);
    QNetworkReply *reply = reply_;
    const int gen = gen_;
    connect(reply, &QNetworkReply::readyRead, this, [this, reply, gen]() {
        if (gen != gen_ || !outFile_)
            return;
        const QByteArray chunk = reply->readAll();
        received_ += chunk.size();
        if (received_ > kMaxDownloadBytes) {
            failure_ = tr("The download is larger than expected and was stopped.", "tools.err.too_big");
            reply->abort();
            return;
        }
        hasher_->addData(chunk);
        if (outFile_->write(chunk) != chunk.size()) {
            failure_ = tr("The tool could not be saved on this computer.", "tools.err.write");
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, tool, gen](qint64 got, qint64 total) {
        if (gen != gen_)
            return;
        if (total > kMaxDownloadBytes) {
            failure_ = tr("The download is larger than expected and was stopped.", "tools.err.too_big");
            if (reply_)
                reply_->abort();
            return;
        }
        emit installProgress(tool, got, total);
    });
    connect(reply, &QNetworkReply::redirected, this, [this, reply, gen](const QUrl &to) {
        if (gen != gen_)
            return;
        if (!isAcceptableUrl(to)) {
            failure_ = tr("The download address is not secure (HTTPS is required).", "tools.err.insecure_url");
            reply->abort();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, gen]() {
        if (gen == gen_)
            onDownloadFinished();
    });
}

void ToolsManager::onDownloadFinished()
{
    QNetworkReply *reply = reply_;
    if (!reply)
        return;
    reply_ = nullptr;
    reply->deleteLater();
    const Tool tool = static_cast<Tool>(current_);

    const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QNetworkReply::NetworkError netError = reply->error();
    const QString netText = reply->errorString();
    const bool finalUrlOk = isAcceptableUrl(reply->url());
    if (outFile_) {
        outFile_->flush();
        outFile_->close();
    }

    if (cancelled_) {
        finishCurrent(false, tr("Cancelled.", "tools.err.cancelled"));
        return;
    }
    if (!failure_.isEmpty()) {
        finishCurrent(false, failure_);
        return;
    }
    if (netError != QNetworkReply::NoError) {
        finishCurrent(false, tr("Download failed: %1", "tools.err.download").arg(netText));
        return;
    }
    if (httpStatus != 200 || !finalUrlOk) {
        finishCurrent(false, tr("The server answered with error %1.", "tools.err.http")
                                 .arg(QString::number(httpStatus)));
        return;
    }
    if (received_ <= 0) {
        finishCurrent(false, tr("The download is empty.", "tools.err.empty"));
        return;
    }

    emit installStage(tool, tr("Verifying...", "tools.stage.verify"));
    const QString digest = QString::fromLatin1(hasher_->result().toHex());
    if (digest.compare(entry_.sha256, Qt::CaseInsensitive) != 0) {
        finishCurrent(false, tr("The downloaded file does not match its checksum and was discarded.",
                                "tools.err.checksum"));
        return;
    }
    startUnpack();
}

void ToolsManager::runProcess(const QString &program, const QStringList &args, int timeoutMs,
                              const std::function<void(bool, int, const QByteArray &,
                                                       const QByteArray &)> &done)
{
    const int gen = gen_;
    QProcess *p = new QProcess(this);
    proc_ = p;
    auto fired = std::make_shared<bool>(false);
    auto finish = [this, p, gen, fired, done](bool started, int code) {
        if (*fired)
            return;
        *fired = true;
        const QByteArray out = started ? p->readAllStandardOutput() : QByteArray();
        const QByteArray err = started ? p->readAllStandardError() : QByteArray();
        if (proc_ == p)
            proc_ = nullptr;
        p->deleteLater();
        if (gen != gen_)
            return;
        done(started, code, out, err);
    };
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [finish](int code, QProcess::ExitStatus st) {
                finish(true, st == QProcess::NormalExit ? code : -1);
            });
    connect(p, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            finish(false, -1);
    });
    QTimer::singleShot(timeoutMs, p, [p]() {
        if (p->state() != QProcess::NotRunning)
            p->kill();
    });
    p->start(program, args);
}

void ToolsManager::startUnpack()
{
    const Tool tool = static_cast<Tool>(current_);
    emit installStage(tool, tr("Unpacking...", "tools.stage.unpack"));
    if (!QDir().mkpath(stagingDir_)) {
        finishCurrent(false, tr("Could not create a temporary folder.", "tools.err.tmp"));
        return;
    }
    if (entry_.archive == QLatin1String("none")) {
        const QString target = stagingDir_ + QLatin1Char('/') + entry_.binary;
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (!QFile::copy(archivePath_, target)) {
            finishCurrent(false, tr("The tool could not be saved on this computer.", "tools.err.write"));
            return;
        }
        finalizeInstall();
        return;
    }
    runListing();
}

namespace {
/// Program and arguments to list or extract an archive with the system tools (never a shell).
bool archiveCommand(const QString &archive, const QString &path, bool list, const QString &dest,
                    QString *program, QStringList *args, QString *missing)
{
#ifdef Q_OS_WIN
    const QString root = QString::fromLocal8Bit(qgetenv("SystemRoot"));
    const QString tar = root.isEmpty() ? QStringLiteral("tar.exe")
                                       : root + QStringLiteral("\\System32\\tar.exe");
    *program = tar;
    if (list)
        *args = QStringList{QStringLiteral("-tf"), path};
    else
        *args = QStringList{QStringLiteral("-xf"), path, QStringLiteral("-C"), dest};
    Q_UNUSED(archive);
    Q_UNUSED(missing);
    return true;
#else
    if (archive == QLatin1String("zip")) {
        *program = QStandardPaths::findExecutable(QStringLiteral("unzip"),
                                                  {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
        if (program->isEmpty()) {
            *missing = QStringLiteral("unzip");
            return false;
        }
        if (list)
            *args = QStringList{QStringLiteral("-Z1"), path};
        else
            *args = QStringList{QStringLiteral("-q"), QStringLiteral("-o"), path, QStringLiteral("-d"), dest};
        return true;
    }
    *program = QStandardPaths::findExecutable(QStringLiteral("tar"),
                                              {QStringLiteral("/usr/bin"), QStringLiteral("/bin")});
    if (program->isEmpty()) {
        *missing = QStringLiteral("tar");
        return false;
    }
    if (list)
        *args = QStringList{QStringLiteral("-tzf"), path};
    else
        *args = QStringList{QStringLiteral("-xzf"), path, QStringLiteral("--no-same-owner"), QStringLiteral("-C"), dest};
    return true;
#endif
}
} // namespace

void ToolsManager::runListing()
{
    QString program, missing;
    QStringList args;
    if (!archiveCommand(entry_.archive, archivePath_, true, stagingDir_, &program, &args, &missing)) {
        finishCurrent(false, tr("%1 is not available on this computer, so the download cannot be unpacked.",
                                "tools.err.unpack_tool_missing").arg(missing));
        return;
    }
    runProcess(program, args, 60000, [this](bool started, int code, const QByteArray &out, const QByteArray &) {
        if (cancelled_) {
            finishCurrent(false, tr("Cancelled.", "tools.err.cancelled"));
            return;
        }
        if (!started || code != 0 || out.size() > 8 * 1024 * 1024) {
            finishCurrent(false, tr("The download could not be unpacked.", "tools.err.unpack"));
            return;
        }
        // Reject the whole archive when any entry could escape the folder (zip-slip).
        const QStringList entries = QString::fromUtf8(out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        bool hasBinary = false;
        QString binaryNorm = entry_.binary;
        binaryNorm.replace(QLatin1Char('\\'), QLatin1Char('/'));
        if (entries.isEmpty() || entries.size() > kMaxArchiveEntries) {
            finishCurrent(false, tr("The download could not be unpacked.", "tools.err.unpack"));
            return;
        }
        for (QString line : entries) {
            line.remove(QLatin1Char('\r'));
            if (!isSafeArchiveEntry(line)) {
                finishCurrent(false, tr("The download contains unsafe file paths and was discarded.",
                                        "tools.err.unsafe_archive"));
                return;
            }
            QString norm = line;
            norm.replace(QLatin1Char('\\'), QLatin1Char('/'));
            if (norm.startsWith(QLatin1String("./")))
                norm = norm.mid(2);
            if (norm == binaryNorm)
                hasBinary = true;
        }
        if (!hasBinary) {
            finishCurrent(false, tr("The download does not contain the expected file.", "tools.err.missing_binary"));
            return;
        }
        runExtraction();
    });
}

void ToolsManager::runExtraction()
{
    QString program, missing;
    QStringList args;
    archiveCommand(entry_.archive, archivePath_, false, stagingDir_, &program, &args, &missing);
    runProcess(program, args, 180000, [this](bool started, int code, const QByteArray &, const QByteArray &) {
        if (cancelled_) {
            finishCurrent(false, tr("Cancelled.", "tools.err.cancelled"));
            return;
        }
        if (!started || code != 0) {
            finishCurrent(false, tr("The download could not be unpacked.", "tools.err.unpack"));
            return;
        }
        // Second guard: a link inside the archive must not point outside the staging folder.
        QString why;
        if (!treeStaysInside(stagingDir_, &why)) {
            qWarning() << "archive rejected:" << why;
            finishCurrent(false, tr("The download contains unsafe file paths and was discarded.",
                                    "tools.err.unsafe_archive"));
            return;
        }
        finalizeInstall();
    });
}

void ToolsManager::finalizeInstall()
{
    const Tool tool = static_cast<Tool>(current_);
    emit installStage(tool, tr("Finishing...", "tools.stage.finish"));
    const QString binaryInStaging = QDir::cleanPath(stagingDir_ + QLatin1Char('/') + entry_.binary);
    QFileInfo bin(binaryInStaging);
    if (!bin.exists() || !bin.isFile() || bin.isSymLink()
            || !bin.canonicalFilePath().startsWith(QFileInfo(stagingDir_).canonicalFilePath() + QLatin1Char('/'))) {
        finishCurrent(false, tr("The download does not contain the expected file.", "tools.err.missing_binary"));
        return;
    }
    if (tool != ScrcpyServer) {
        QFile::setPermissions(binaryInStaging,
                              QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup
                                  | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
    }

    // After the optional quarantine cleanup (macOS) and the run check, move into place.
    auto afterPrepare = [this, tool, binaryInStaging]() {
        auto moveIntoPlace = [this, tool]() {
            const QString id = toolId(tool);
            const QString toolDir = dataRoot() + QStringLiteral("/bin/") + id;
            const QString finalDir = toolDir + QLatin1Char('/') + entry_.version;
            QDir().mkpath(toolDir);
            const QString old = finalDir + QStringLiteral(".old");
            QDir(old).removeRecursively();
            if (QFileInfo::exists(finalDir) && !QDir().rename(finalDir, old)) {
                finishCurrent(false, tr("The tool could not be installed: %1", "tools.err.install")
                                         .arg(tr("the previous copy is in use", "tools.err.in_use")));
                return;
            }
            if (!QDir().rename(stagingDir_, finalDir)) {
                if (QFileInfo::exists(old))
                    QDir().rename(old, finalDir);
                finishCurrent(false, tr("The tool could not be installed: %1", "tools.err.install")
                                         .arg(tr("the folder could not be moved", "tools.err.move")));
                return;
            }
            QDir(old).removeRecursively();

            QHash<QString, Installed> all = installed();
            Installed rec;
            rec.version = entry_.version;
            rec.sha256 = entry_.sha256;
            rec.path = QDir::cleanPath(finalDir + QLatin1Char('/') + entry_.binary);
            rec.installedAt = nowIso();
            all.insert(id, rec);
            if (!writeInstalled(all)) {
                finishCurrent(false, tr("The tool could not be installed: %1", "tools.err.install")
                                         .arg(tr("the state file could not be written", "tools.err.state")));
                return;
            }
            // Older versions of this tool are no longer needed.
            const QStringList versions = QDir(toolDir).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString &v : versions) {
                if (v != entry_.version)
                    QDir(toolDir + QLatin1Char('/') + v).removeRecursively();
            }
            finishCurrent(true, QString());
        };

        if (tool == ScrcpyServer) {
            moveIntoPlace();
            return;
        }
        // The binary must run here (right architecture, libraries present).
        const QStringList args = tool == Adb ? QStringList{QStringLiteral("version")}
                                             : QStringList{QStringLiteral("--version")};
        runProcess(binaryInStaging, args, 8000,
                   [this, moveIntoPlace](bool started, int code, const QByteArray &, const QByteArray &) {
                       if (cancelled_) {
                           finishCurrent(false, tr("Cancelled.", "tools.err.cancelled"));
                           return;
                       }
                       if (!started || code != 0) {
                           finishCurrent(false, tr("The downloaded tool does not run on this computer.",
                                                   "tools.err.not_runnable"));
                           return;
                       }
                       moveIntoPlace();
                   });
    };

#ifdef Q_OS_MACOS
    // Files written by this app carry no quarantine flag, but clear it anyway (a custom
    // download path or a proxy could add it) and let a strict Gatekeeper run the binary.
    runProcess(QStringLiteral("/usr/bin/xattr"),
               {QStringLiteral("-dr"), QStringLiteral("com.apple.quarantine"), stagingDir_}, 30000,
               [this, afterPrepare](bool, int, const QByteArray &, const QByteArray &) {
                   if (cancelled_) {
                       finishCurrent(false, tr("Cancelled.", "tools.err.cancelled"));
                       return;
                   }
                   afterPrepare();
               });
#else
    afterPrepare();
#endif
}

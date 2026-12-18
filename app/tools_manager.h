#ifndef TOOLS_MANAGER_H
#define TOOLS_MANAGER_H

#include <functional>
#include <memory>

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>

class QCryptographicHash;
class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTimer;

/// Finds, downloads, verifies and installs the three binaries FUP needs: adb, the scrcpy client
/// and the scrcpy server.
///
/// Resolution order for each tool: managed install (made by this class) -> custom path stored in
/// the settings (a value without the "!" prefix) -> system install (PATH plus /opt/homebrew/bin
/// and /usr/local/bin). A tool can be set to "prefer system", which skips the managed install.
///
/// Everything that comes from the network or from an archive is untrusted: downloads are HTTPS
/// only, verified against the SHA-256 of the manifest before anything is unpacked, and archive
/// entries that escape the target folder are rejected.
///
/// QA overrides (only honored when the environment variable FUP_QA is set to 1, see
/// docs in the project notes): FUP_TOOLS_MANIFEST_FILE (absolute path of a manifest that
/// replaces the embedded one) and FUP_TOOLS_ALLOW_LOCAL_HTTP=1 (plain http is accepted for
/// loopback hosts only). FUP_DATA_DIR (absolute path) moves the data folder and is always honored.
class ToolsManager : public QObject
{
    Q_OBJECT
public:
    enum Tool { Adb = 0, Scrcpy = 1, ScrcpyServer = 2 };
    Q_ENUM(Tool)
    enum Source { None, Managed, Custom, System };
    Q_ENUM(Source)

    static constexpr int kToolCount = 3;

    /// What a manifest says about one tool on the current platform.
    struct Entry {
        bool valid = false;
        QString version;
        QUrl url;
        QString sha256;   ///< lower case hex
        QString archive;  ///< "zip", "tar.gz" or "none"
        QString binary;   ///< relative path of the binary inside the archive (or file name)
    };

    struct Manifest {
        bool valid = false;
        QString release;
        Entry entries[kToolCount];
        /// Tools without an entry for this platform.
        bool supports(Tool t) const { return entries[t].valid; }
    };

    struct ToolStatus {
        Tool tool = Adb;
        bool found = false;
        QString path;              ///< what FUP will run ("" when not found)
        QString version;           ///< version string reported by the binary or recorded at install
        Source source = None;
        bool downloadable = false; ///< the manifest has a build for this platform
        QString availableVersion;  ///< version the manifest would install
        bool managedInstalled = false;
        QString managedVersion;
        bool updateAvailable = false; ///< managed install older than the manifest
        bool systemFound = false;
        QString systemPath;
        bool preferSystem = false;
        /// scrcpy client and server versions differ (scrcpy needs an exact match). Only set on the
        /// client and the server rows.
        bool versionMismatch = false;
        /// The tool cannot be run: not found, or a mismatch.
        bool problem() const { return !found || versionMismatch; }
    };

    static ToolsManager &instance();

    // --- Names and platform ---
    static QString toolId(Tool t);          ///< "adb", "scrcpy", "scrcpy-server" (manifest key, folder)
    static QString toolLabel(Tool t);       ///< Untranslated display name
    /// "macos-arm64", "macos-x64", "linux-x64", "windows-x64" or "" when unsupported.
    static QString platformKey();
    /// Folder that holds bin/, installed.json and tmp/. FUP_DATA_DIR when set (absolute), else
    /// QStandardPaths::AppDataLocation.
    static QString dataRoot();

    // --- Resolution (cheap: no process is started, except a cached `scrcpy --version` for a
    //     non-managed client when the server path is asked) ---
    /// Path to run for a tool. `storedCustom` is the raw value kept in the settings ("!adb" means
    /// automatic, anything else is a custom path). Returns the bare tool name when nothing was
    /// found (so a start failure names the program), and "" for the scrcpy server when scrcpy
    /// must use its own built-in copy.
    QString resolve(Tool tool, const QString &storedCustom);
    /// Path of the managed binary, "" when none is installed (or it vanished).
    QString managedPath(Tool tool) const;
    /// Version recorded for the managed install, "".
    QString managedVersion(Tool tool) const;
    /// System lookup only (PATH and usual folders). "" when not found.
    static QString findSystem(Tool tool);

    // --- Status (starts `adb version` / `scrcpy --version` once per file; cached by mtime) ---
    ToolStatus status(Tool tool);
    QList<ToolStatus> statuses();
    /// adb and scrcpy are usable and the scrcpy versions match.
    bool requiredToolsReady();
    void setPreferSystem(Tool tool, bool prefer);
    bool preferSystem(Tool tool) const;
    /// Drops cached version strings (after the user changed a path).
    void invalidateCache();

    // --- Manifest ---
    const Manifest &manifest() const { return active_; }
    /// Parses a manifest document. Pure; `error` gets the reason when it returns an invalid one.
    static Manifest parseManifest(const QByteArray &json, QString *error, const QString &platform);
    /// Release string of the manifest in use.
    QString activeRelease() const { return active_.release; }
    /// Release of a remote manifest found by checkForUpdates() and not accepted yet ("" if none).
    QString pendingRelease() const { return pending_.valid ? pending_.release : QString(); }
    /// Uses the pending remote manifest from now on (and keeps it for the next runs).
    bool acceptUpdate();
    /// Dotted-number comparison: <0, 0, >0. Non digit runs are separators ("fup-tools-5.1.1").
    static int compareVersions(const QString &a, const QString &b);

    // --- Remote check ---
    /// Starts the startup check when it is enabled and the last one is older than 24 h. Never blocks.
    void startupCheck();
    /// Downloads the remote manifest (config URL). Emits updateCheckFinished and, when a tool
    /// would be updated, updateAvailable.
    void checkForUpdates();

    // --- Install ---
    bool isBusy() const { return current_ >= 0 || !queue_.isEmpty(); }
    bool isInstalling(Tool tool) const { return current_ == tool || queue_.contains(tool); }
    /// Queues the download and install of one tool. Installing the scrcpy client also installs
    /// the matching server (and vice versa) so the pair always has the same version.
    void install(Tool tool);
    void installAll();
    /// Tools that are missing, or have a managed copy older than the manifest, and that the
    /// manifest can provide.
    QList<Tool> missingTools();
    void cancel(Tool tool);
    void cancelAll();
    /// Removes the managed copy of a tool.
    void uninstall(Tool tool);

    // --- Helpers exposed for the wizard and for verification ---
    /// True when an archive entry name cannot leave the extraction folder.
    static bool isSafeArchiveEntry(const QString &entry, QString *why = nullptr);
    /// True when the URL is acceptable for a download (https, or loopback http under FUP_QA).
    static bool isAcceptableUrl(const QUrl &url);
    /// Validates a tree after extraction: no symlink (or file) resolves outside `root`.
    static bool treeStaysInside(const QString &root, QString *why);
    static bool qaEnabled();

signals:
    void installStarted(ToolsManager::Tool tool);
    void installStage(ToolsManager::Tool tool, const QString &stage); ///< "download", "verify", "unpack", "finish"
    void installProgress(ToolsManager::Tool tool, qint64 received, qint64 total);
    void installFinished(ToolsManager::Tool tool, bool ok, const QString &error);
    void queueFinished();
    /// Installed state or status changed; refresh the UI.
    void statusChanged();
    /// A remote manifest brings newer tools. `tools` are the manifest ids that would change.
    void updateAvailable(const QString &release, const QStringList &tools);
    void updateCheckFinished(bool ok, const QString &error);

private:
    explicit ToolsManager(QObject *parent = nullptr);

    struct Installed {
        QString version;
        QString sha256;
        QString path;
        QString installedAt;
    };

    void loadManifest();
    QString acceptedManifestPath() const;
    /// installed.json, cached in memory (resolve() runs on every adb start).
    const QHash<QString, Installed> &installed() const;
    bool writeInstalled(const QHash<QString, Installed> &all);
    QString customPath(Tool tool, const QString &stored) const;
    QString storedFromSettings(Tool tool) const;
    QString clientVersion(Tool tool, const QString &stored);
    QString binaryVersion(Tool tool, const QString &path);
    bool managedServerUsable(const QString &storedClient);

    void startNext();
    void finishCurrent(bool ok, const QString &error);
    void startDownload();
    void onDownloadFinished();
    void startUnpack();
    void runListing();
    void runExtraction();
    void finalizeInstall();
    void cleanupTemp();
    void runProcess(const QString &program, const QStringList &args, int timeoutMs,
                    const std::function<void(bool started, int exitCode, const QByteArray &out,
                                              const QByteArray &err)> &done);

    Manifest active_;
    Manifest pending_;
    QByteArray pendingRaw_;
    mutable QHash<QString, Installed> installed_;
    mutable bool installedLoaded_ = false;
    bool preferSystem_[kToolCount] = {false, false, false};
    int gen_ = 0;  ///< bumped per install; stale async callbacks compare against it
    QNetworkAccessManager *nam_ = nullptr;

    // Install state machine (one install at a time)
    QList<Tool> queue_;
    int current_ = -1;
    bool cancelled_ = false;
    QNetworkReply *reply_ = nullptr;
    QProcess *proc_ = nullptr;
    QString tempDir_;          ///< per-install folder inside <root>/tmp
    QString archivePath_;
    QString stagingDir_;
    QFile *outFile_ = nullptr;
    QCryptographicHash *hasher_ = nullptr;
    qint64 received_ = 0;
    QString failure_;          ///< set by the download slots before the abort
    Entry entry_;

    QNetworkReply *checkReply_ = nullptr;
    QByteArray checkBuffer_;

    // Version cache: key = path + mtime
    QHash<QString, QString> versionCache_;
};

#endif // TOOLS_MANAGER_H

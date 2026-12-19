#include "file_integration.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryFile>
#include <QTextStream>
#include <QUuid>

QString FileIntegration::menuTitle()
{
    return QStringLiteral("Install on Android with FUP");
}

QString FileIntegration::appPath() const
{
#ifdef Q_OS_LINUX
    // Inside an AppImage the executable lives in a mount that changes on every run.
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    if (!appImage.isEmpty() && QFileInfo(appImage).isFile())
        return appImage;
#endif
    return QCoreApplication::applicationFilePath();
}

namespace {

bool writeText(const QString &path, const QString &text, bool executable = false)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(text.toUtf8());
    if (!file.commit())
        return false;
    if (executable) {
        QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                        | QFile::ReadGroup | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther);
    }
    return true;
}

/// Single-quoted for a POSIX shell: ' becomes '\''.
QString shellQuote(const QString &value)
{
    QString out = value;
    out.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QStringLiteral("'") + out + QStringLiteral("'");
}

bool removeFile(const QString &path)
{
    return !QFileInfo::exists(path) || QFile::remove(path);
}

} // namespace

// ================================================================================== macOS

#if defined(Q_OS_MAC)

#include <CoreServices/CoreServices.h>

namespace {

QString workflowDir()
{
    return QDir::homePath() + QStringLiteral("/Library/Services/") + FileIntegration::menuTitle()
           + QStringLiteral(".workflow");
}

QString xmlEscaped(const QString &text)
{
    return text.toHtmlEscaped();
}

// UTIs exported by FUP's Info.plist for the two file types (see app/info_mac.plist).
const char kUtiApk[] = "org.santech.fup.apk";
const char kUtiAab[] = "org.santech.fup.aab";

/// The type identifier the system gives to files with this extension right now: ours when FUP is
/// registered as its owner, otherwise the dynamic identifier derived from the extension. A Quick
/// Action only shows for the identifiers listed in it, so it asks the system instead of guessing.
QString utiForExtension(const char *extension)
{
    const CFStringRef ext = CFStringCreateWithCString(kCFAllocatorDefault, extension, kCFStringEncodingUTF8);
    const CFStringRef uti = UTTypeCreatePreferredIdentifierForTag(kUTTagClassFilenameExtension, ext, nullptr);
    QString out;
    if (uti != nullptr) {
        const CFIndex length = CFStringGetMaximumSizeForEncoding(CFStringGetLength(uti), kCFStringEncodingUTF8) + 1;
        QByteArray buffer(int(length), '\0');
        if (CFStringGetCString(uti, buffer.data(), length, kCFStringEncodingUTF8))
            out = QString::fromUtf8(buffer.constData());
        CFRelease(uti);
    }
    CFRelease(ext);
    return out;
}

} // namespace

bool FileIntegration::isSupported() { return true; }

bool FileIntegration::isInstalled() const
{
    return QFileInfo::exists(workflowDir() + QStringLiteral("/Contents/document.wflow"));
}

namespace {

// pbs keeps the on/off switch of every service: "(null) - <menu title> - runWorkflowAsService".
QString serviceStatusKey()
{
    return QStringLiteral("(null) - ") + FileIntegration::menuTitle() + QStringLiteral(" - runWorkflowAsService");
}

bool runTool(const QString &program, const QStringList &args, QByteArray *out = nullptr)
{
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(8000) || p.exitCode() != 0) {
        if (p.state() != QProcess::NotRunning)
            p.kill();
        return false;
    }
    if (out != nullptr)
        *out = p.readAllStandardOutput();
    return true;
}

/// 1 on, 0 off, -1 no entry (a service the system never touched is on).
int contextMenuSwitch()
{
    QTemporaryFile exported;
    if (!exported.open())
        return -1;
    QByteArray xml;
    if (!runTool(QStringLiteral("/usr/bin/defaults"), {QStringLiteral("export"), QStringLiteral("pbs"), QStringLiteral("-")}, &xml))
        return -1;
    exported.write(xml);
    exported.flush();
    QByteArray value;
    const QString base = QStringLiteral("NSServicesStatus.") + serviceStatusKey();
    if (runTool(QStringLiteral("/usr/bin/plutil"), {QStringLiteral("-extract"), base + QStringLiteral(".presentation_modes.ContextMenu"),
                                                   QStringLiteral("raw"), exported.fileName()}, &value))
        return (value.trimmed() == "0" || value.trimmed() == "false") ? 0 : 1;
    if (runTool(QStringLiteral("/usr/bin/plutil"), {QStringLiteral("-extract"), base + QStringLiteral(".enabled_context_menu"),
                                                   QStringLiteral("raw"), exported.fileName()}, &value))
        return (value.trimmed() == "0" || value.trimmed() == "false") ? 0 : 1;
    return -1;
}

} // namespace

FileIntegration::MenuState FileIntegration::menuState() const
{
    if (!isInstalled())
        return MenuState::NotInstalled;
    return contextMenuSwitch() == 0 ? MenuState::Disabled : MenuState::Enabled;
}

bool FileIntegration::requestMenu()
{
    if (!setInstalled(true))
        return false;
    // Switch the context-menu entry on explicitly (a user may have turned it off before).
    const QString value = QStringLiteral("{ \"enabled_context_menu\" = 1; \"enabled_services_menu\" = 1; "
                                         "\"presentation_modes\" = { ContextMenu = 1; ServicesMenu = 1; }; }");
    runTool(QStringLiteral("/usr/bin/defaults"), {QStringLiteral("write"), QStringLiteral("pbs"), QStringLiteral("NSServicesStatus"),
                                                  QStringLiteral("-dict-add"), serviceStatusKey(), value});
    runTool(QStringLiteral("/System/Library/CoreServices/pbs"), {QStringLiteral("-flush")});
    runTool(QStringLiteral("/System/Library/CoreServices/pbs"), {QStringLiteral("-update")});
    return menuState() == MenuState::Enabled;
}

bool FileIntegration::openMenuSettings()
{
    // macOS 13 and newer have an Extensions pane; before, Keyboard > Shortcuts > Services held the switch.
    const QStringList urls = {QStringLiteral("x-apple.systempreferences:com.apple.ExtensionsPreferences"),
                              QStringLiteral("x-apple.systempreferences:com.apple.preference.keyboard?Shortcuts")};
    for (const QString &url : urls) {
        if (QProcess::startDetached(QStringLiteral("/usr/bin/open"), {url}))
            return true;
    }
    return false;
}

bool FileIntegration::setInstalled(bool installed)
{
    const QString dir = workflowDir();
    if (!installed)
        return !QFileInfo::exists(dir) || QDir(dir).removeRecursively();

    // The command goes through the background shell so the action ends at once, even when FUP is
    // not running yet and this launch becomes the application itself.
    const QString command = QStringLiteral("nohup %1 \"$@\" >/dev/null 2>&1 &").arg(shellQuote(appPath()));
    const QString uuid1 = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();
    const QString uuid2 = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();
    const QString uuid3 = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();

    // Our own identifiers plus whatever the system uses for the extensions on this Mac.
    QStringList types = {QLatin1String(kUtiApk), QLatin1String(kUtiAab), utiForExtension("apk"), utiForExtension("aab")};
    types.removeAll(QString());
    types.removeDuplicates();
    QString typeItems;
    for (const QString &type : std::as_const(types))
        typeItems += QStringLiteral("\t\t\t\t<string>") + xmlEscaped(type) + QStringLiteral("</string>\n");

    const QString infoPlist = QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>NSServices</key>
	<array>
		<dict>
			<key>NSBackgroundColorName</key>
			<string>background</string>
			<key>NSIconName</key>
			<string>NSActionTemplate</string>
			<key>NSMenuItem</key>
			<dict>
				<key>default</key>
				<string>%1</string>
			</dict>
			<key>NSMessage</key>
			<string>runWorkflowAsService</string>
			<key>NSRequiredContext</key>
			<dict>
				<key>NSApplicationIdentifier</key>
				<string>com.apple.finder</string>
			</dict>
			<key>NSSendFileTypes</key>
			<array>
%2			</array>
		</dict>
	</array>
</dict>
</plist>
)").arg(xmlEscaped(menuTitle()), typeItems);

    const QString workflow = QStringLiteral(R"(<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>AMApplicationBuild</key>
	<string>523</string>
	<key>AMApplicationVersion</key>
	<string>2.10</string>
	<key>AMDocumentVersion</key>
	<string>2</string>
	<key>actions</key>
	<array>
		<dict>
			<key>action</key>
			<dict>
				<key>AMAccepts</key>
				<dict>
					<key>Container</key>
					<string>List</string>
					<key>Optional</key>
					<true/>
					<key>Types</key>
					<array>
						<string>com.apple.cocoa.string</string>
					</array>
				</dict>
				<key>AMActionVersion</key>
				<string>2.0.3</string>
				<key>AMApplication</key>
				<array>
					<string>Automator</string>
				</array>
				<key>AMParameterProperties</key>
				<dict>
					<key>COMMAND_STRING</key>
					<dict/>
					<key>CheckedForUserDefaultShell</key>
					<dict/>
					<key>inputMethod</key>
					<dict/>
					<key>shell</key>
					<dict/>
					<key>source</key>
					<dict/>
				</dict>
				<key>AMProvides</key>
				<dict>
					<key>Container</key>
					<string>List</string>
					<key>Types</key>
					<array>
						<string>com.apple.cocoa.string</string>
					</array>
				</dict>
				<key>ActionBundlePath</key>
				<string>/System/Library/Automator/Run Shell Script.action</string>
				<key>ActionName</key>
				<string>Run Shell Script</string>
				<key>ActionParameters</key>
				<dict>
					<key>COMMAND_STRING</key>
					<string>%1</string>
					<key>CheckedForUserDefaultShell</key>
					<true/>
					<key>inputMethod</key>
					<integer>1</integer>
					<key>shell</key>
					<string>/bin/zsh</string>
					<key>source</key>
					<string></string>
				</dict>
				<key>BundleIdentifier</key>
				<string>com.apple.RunShellScript</string>
				<key>CFBundleVersion</key>
				<string>2.0.3</string>
				<key>CanShowSelectedItemsWhenRun</key>
				<false/>
				<key>CanShowWhenRun</key>
				<true/>
				<key>Category</key>
				<array>
					<string>AMCategoryUtilities</string>
				</array>
				<key>Class Name</key>
				<string>RunShellScriptAction</string>
				<key>InputUUID</key>
				<string>%2</string>
				<key>Keywords</key>
				<array>
					<string>Shell</string>
					<string>Script</string>
					<string>Command</string>
					<string>Run</string>
					<string>Unix</string>
				</array>
				<key>OutputUUID</key>
				<string>%3</string>
				<key>UUID</key>
				<string>%4</string>
				<key>UnlocalizedApplications</key>
				<array>
					<string>Automator</string>
				</array>
				<key>arguments</key>
				<dict/>
				<key>isViewVisible</key>
				<integer>1</integer>
				<key>location</key>
				<string>309.000000:253.000000</string>
				<key>nibPath</key>
				<string>/System/Library/Automator/Run Shell Script.action/Contents/Resources/Base.lproj/main.nib</string>
			</dict>
			<key>isViewVisible</key>
			<integer>1</integer>
		</dict>
	</array>
	<key>connectors</key>
	<dict/>
	<key>workflowMetaData</key>
	<dict>
		<key>applicationBundleID</key>
		<string>com.apple.finder</string>
		<key>applicationBundleIDsByPath</key>
		<dict>
			<key>/System/Library/CoreServices/Finder.app</key>
			<string>com.apple.finder</string>
		</dict>
		<key>applicationPath</key>
		<string>/System/Library/CoreServices/Finder.app</string>
		<key>applicationPaths</key>
		<array>
			<string>/System/Library/CoreServices/Finder.app</string>
		</array>
		<key>inputTypeIdentifier</key>
		<string>com.apple.Automator.fileSystemObject</string>
		<key>outputTypeIdentifier</key>
		<string>com.apple.Automator.nothing</string>
		<key>presentationMode</key>
		<integer>15</integer>
		<key>processesInput</key>
		<integer>0</integer>
		<key>serviceInputTypeIdentifier</key>
		<string>com.apple.Automator.fileSystemObject</string>
		<key>serviceOutputTypeIdentifier</key>
		<string>com.apple.Automator.nothing</string>
		<key>serviceProcessesInput</key>
		<integer>0</integer>
		<key>systemImageName</key>
		<string>NSActionTemplate</string>
		<key>useAutomaticInputType</key>
		<integer>0</integer>
		<key>workflowTypeIdentifier</key>
		<string>com.apple.Automator.servicesMenu</string>
	</dict>
</dict>
</plist>
)").arg(xmlEscaped(command), uuid1, uuid2, uuid3);

    QDir(dir).removeRecursively();
    const bool ok = writeText(dir + QStringLiteral("/Contents/Info.plist"), infoPlist)
                    && writeText(dir + QStringLiteral("/Contents/document.wflow"), workflow);
    if (ok) {
        // Ask the system to re-read the Services (best effort: it also does it on its own).
        QProcess::startDetached(QStringLiteral("/System/Library/CoreServices/pbs"), {QStringLiteral("-update")});
    }
    return ok;
}

// ================================================================================ Windows

#elif defined(Q_OS_WIN)

namespace {

const char *const kExtensions[] = {".apk", ".aab"};

QString verbKey(const char *extension)
{
    return QStringLiteral("HKCU\\Software\\Classes\\SystemFileAssociations\\") + QLatin1String(extension)
           + QStringLiteral("\\shell\\FUPInstall");
}

bool regRun(const QStringList &args)
{
    QProcess reg;
    reg.start(QStringLiteral("reg.exe"), args);
    return reg.waitForFinished(8000) && reg.exitCode() == 0;
}

} // namespace

bool FileIntegration::isSupported() { return true; }

bool FileIntegration::isInstalled() const
{
    return regRun({QStringLiteral("query"), verbKey(kExtensions[0])});
}

FileIntegration::MenuState FileIntegration::menuState() const
{
    return isInstalled() ? MenuState::Enabled : MenuState::NotInstalled;
}
bool FileIntegration::requestMenu() { return setInstalled(true); }
bool FileIntegration::openMenuSettings() { return false; }

bool FileIntegration::setInstalled(bool installed)
{
    bool ok = true;
    for (const char *extension : kExtensions) {
        const QString key = verbKey(extension);
        if (!installed) {
            // Missing keys are fine: the goal is that they are gone.
            regRun({QStringLiteral("delete"), key, QStringLiteral("/f")});
            continue;
        }
        const QString exe = QDir::toNativeSeparators(appPath());
        const QString quoted = QStringLiteral("\"") + exe + QStringLiteral("\"");
        ok = regRun({QStringLiteral("add"), key, QStringLiteral("/v"), QStringLiteral("MUIVerb"), QStringLiteral("/d"),
                     menuTitle(), QStringLiteral("/f")}) && ok;
        ok = regRun({QStringLiteral("add"), key, QStringLiteral("/v"), QStringLiteral("Icon"), QStringLiteral("/d"),
                     quoted + QStringLiteral(",0"), QStringLiteral("/f")}) && ok;
        // One FUP launch for every selected file.
        ok = regRun({QStringLiteral("add"), key, QStringLiteral("/v"), QStringLiteral("MultiSelectModel"),
                     QStringLiteral("/d"), QStringLiteral("Player"), QStringLiteral("/f")}) && ok;
        ok = regRun({QStringLiteral("add"), key + QStringLiteral("\\command"), QStringLiteral("/ve"),
                     QStringLiteral("/d"), quoted + QStringLiteral(" \"%1\""), QStringLiteral("/f")}) && ok;
    }
    return ok;
}

// ================================================================================== Linux

#elif defined(Q_OS_LINUX)

namespace {

QString dataHome()
{
    const QString xdg = qEnvironmentVariable("XDG_DATA_HOME");
    return xdg.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/share") : xdg;
}

QString openWithPath() { return dataHome() + QStringLiteral("/applications/org.santech.FUP.install.desktop"); }
QString mimePath() { return dataHome() + QStringLiteral("/mime/packages/org.santech.fup.xml"); }
QString kdePath() { return dataHome() + QStringLiteral("/kio/servicemenus/org.santech.fup.install.desktop"); }
QString kdeLegacyPath() { return dataHome() + QStringLiteral("/kservices5/ServiceMenus/org.santech.fup.install.desktop"); }
QString nemoPath() { return dataHome() + QStringLiteral("/nemo/actions/org.santech.fup.install.nemo_action"); }
QString nautilusPath() { return dataHome() + QStringLiteral("/nautilus/scripts/") + FileIntegration::menuTitle(); }

// Desktop Entry spec: an Exec argument is double quoted, with ", `, $ and \ escaped inside.
QString execQuoted(const QString &arg)
{
    QString out;
    for (const QChar c : arg) {
        if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$') || c == QLatin1Char('\\'))
            out += QLatin1Char('\\');
        out += c;
    }
    return QStringLiteral("\"") + out + QStringLiteral("\"");
}

const char kMimeTypes[] = "application/vnd.android.package-archive;application/x-android-app-bundle;";

void runQuiet(const QString &program, const QStringList &args)
{
    const QString exe = QStandardPaths::findExecutable(program);
    if (!exe.isEmpty())
        QProcess::execute(exe, args);
}

} // namespace

bool FileIntegration::isSupported() { return true; }

bool FileIntegration::isInstalled() const
{
    return QFileInfo::exists(openWithPath());
}

FileIntegration::MenuState FileIntegration::menuState() const
{
    return isInstalled() ? MenuState::Enabled : MenuState::NotInstalled;
}
bool FileIntegration::requestMenu() { return setInstalled(true); }
bool FileIntegration::openMenuSettings() { return false; }

bool FileIntegration::setInstalled(bool installed)
{
    const QStringList files = {openWithPath(), mimePath(), kdePath(), kdeLegacyPath(), nemoPath(), nautilusPath()};
    if (!installed) {
        bool ok = true;
        for (const QString &path : files)
            ok = removeFile(path) && ok;
        ok = removeFile(dataHome() + QStringLiteral("/icons/hicolor/256x256/mimetypes/application-vnd.android.package-archive.png")) && ok;
        ok = removeFile(dataHome() + QStringLiteral("/icons/hicolor/256x256/mimetypes/application-x-android-app-bundle.png")) && ok;
        runQuiet(QStringLiteral("gtk-update-icon-cache"), {QStringLiteral("-q"), QStringLiteral("-t"), dataHome() + QStringLiteral("/icons/hicolor")});
        runQuiet(QStringLiteral("update-mime-database"), {dataHome() + QStringLiteral("/mime")});
        runQuiet(QStringLiteral("update-desktop-database"), {dataHome() + QStringLiteral("/applications")});
        return ok;
    }

    const QString exe = appPath();
    const QString title = menuTitle();
    bool ok = true;

    // "Open With": a hidden application entry for both MIME types.
    ok = writeText(openWithPath(), QStringLiteral(
        "[Desktop Entry]\nType=Application\nName=%1\nComment=Install .apk and .aab files on a connected phone\n"
        "Exec=%2 %F\nIcon=fup\nTerminal=false\nNoDisplay=true\nMimeType=%3\n")
        .arg(title, execQuoted(exe), QLatin1String(kMimeTypes))) && ok;

    // .aab has no MIME type in the shared database: define one (.apk already has its own).
    ok = writeText(mimePath(), QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<mime-info xmlns=\"http://www.freedesktop.org/standards/shared-mime-info\">\n"
        "  <mime-type type=\"application/x-android-app-bundle\">\n"
        "    <comment>Android App Bundle</comment>\n"
        "    <sub-class-of type=\"application/zip\"/>\n"
        "    <glob pattern=\"*.aab\"/>\n"
        "  </mime-type>\n"
        "</mime-info>\n")) && ok;

    // Icons of the two file types in the user's icon theme (the MIME name with '/' as '-').
    const QString icons = dataHome() + QStringLiteral("/icons/hicolor/256x256/mimetypes/");
    QDir().mkpath(icons);
    ok = QFile::exists(icons + QStringLiteral("application-vnd.android.package-archive.png"))
         || QFile::copy(QStringLiteral(":/file_icon_apk"), icons + QStringLiteral("application-vnd.android.package-archive.png")) ? ok : false;
    ok = QFile::exists(icons + QStringLiteral("application-x-android-app-bundle.png"))
         || QFile::copy(QStringLiteral(":/file_icon_aab"), icons + QStringLiteral("application-x-android-app-bundle.png")) ? ok : false;

    // KDE Plasma (Dolphin): a service menu entry. Plasma 5 reads kservices5, Plasma 6 reads kio.
    const QString kde = QStringLiteral(
        "[Desktop Entry]\nType=Service\nMimeType=%1\nActions=fupInstall\nX-KDE-Priority=TopLevel\n\n"
        "[Desktop Action fupInstall]\nName=%2\nIcon=fup\nExec=%3 %F\n")
        .arg(QLatin1String(kMimeTypes), title, execQuoted(exe));
    ok = writeText(kdePath(), kde, true) && ok;
    ok = writeText(kdeLegacyPath(), kde, true) && ok;

    // Nemo (Cinnamon, MATE): an action limited to the two extensions.
    ok = writeText(nemoPath(), QStringLiteral(
        "[Nemo Action]\nName=%1\nComment=Install on a connected phone\nExec=%2 %F\nIcon-Name=phone\n"
        "Selection=notnone\nExtensions=apk;aab;\nQuote=double\n").arg(title, execQuoted(exe))) && ok;

    // GNOME Files (Nautilus) has no per-type menu entries: a script under Scripts.
    ok = writeText(nautilusPath(), QStringLiteral("#!/bin/sh\nexec %1 \"$@\"\n").arg(shellQuote(exe)), true) && ok;

    runQuiet(QStringLiteral("gtk-update-icon-cache"), {QStringLiteral("-q"), QStringLiteral("-t"), dataHome() + QStringLiteral("/icons/hicolor")});
    runQuiet(QStringLiteral("update-mime-database"), {dataHome() + QStringLiteral("/mime")});
    runQuiet(QStringLiteral("update-desktop-database"), {dataHome() + QStringLiteral("/applications")});
    return ok;
}

#else

bool FileIntegration::isSupported() { return false; }
bool FileIntegration::isInstalled() const { return false; }
bool FileIntegration::setInstalled(bool) { return false; }
FileIntegration::MenuState FileIntegration::menuState() const { return MenuState::Unsupported; }
bool FileIntegration::requestMenu() { return false; }
bool FileIntegration::openMenuSettings() { return false; }

#endif

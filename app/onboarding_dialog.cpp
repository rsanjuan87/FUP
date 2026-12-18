#include "onboarding_dialog.h"

#include "config.h"

#include <QCheckBox>
#include <QFileInfo>
#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>

// ---------------------------------------------------------------------------------------------
// Wizard
// ---------------------------------------------------------------------------------------------

OnboardingDialog::OnboardingDialog(QWidget *parent, PageId start) : QWizard(parent)
{
    setWindowTitle(tr("Set up FUP", "onboarding.title"));
    setOption(QWizard::NoBackButtonOnStartPage, true);
    setOption(QWizard::NoCancelButtonOnLastPage, true);
    setOption(QWizard::HaveHelpButton, false);
    setMinimumSize(640, 580);
    setPage(WelcomePageId, new WelcomePage);
    setPage(ToolsPageId, new ToolsPage);
    setPage(PhonePageId, new PhonePage);
    setPage(DonePageId, new DonePage);
    setStartId(start);
    setButtonText(QWizard::FinishButton, tr("Done", "onboarding.done_button"));
    // Explicit texts so the wizard never shows Qt's English defaults when qtbase_<lang>.qm is missing.
    setButtonText(QWizard::NextButton, tr("Next", "onboarding.next_button"));
    setButtonText(QWizard::BackButton, tr("Back", "onboarding.back_button"));
    setButtonText(QWizard::CancelButton, tr("Cancel", "onboarding.cancel_button"));
}

bool OnboardingDialog::shouldShow()
{
    if (!Config::readSetting(QStringLiteral("tools/onboardingDone"), false).toBool())
        return true;
    // Later runs: only when something FUP can download is missing.
    ToolsManager &tm = ToolsManager::instance();
    for (const ToolsManager::ToolStatus &st : tm.statuses()) {
        if (st.problem() && st.downloadable)
            return true;
    }
    return false;
}

int OnboardingDialog::runToolsCheck(QWidget *parent)
{
    OnboardingDialog dialog(parent, ToolsPageId);
    return dialog.exec();
}

void OnboardingDialog::done(int result)
{
    // Leaving the wizard stops a download in progress; finishing or skipping ends the first run.
    ToolsManager::instance().cancelAll();
    Config::writeSetting(QStringLiteral("tools/onboardingDone"), true);
    QWizard::done(result);
}

// ---------------------------------------------------------------------------------------------
// Welcome
// ---------------------------------------------------------------------------------------------

WelcomePage::WelcomePage(QWidget *parent) : QWizardPage(parent)
{
    setTitle(tr("Welcome to FUP", "onboarding.welcome.title"));
    auto *layout = new QVBoxLayout(this);
    auto *text = new QLabel(
        tr("FUP shows your phone's notifications and calls on this computer and lets you open "
           "phone apps in their own windows.\n\n"
           "To do that it needs two small tools: adb, to talk to the phone over USB, and scrcpy, "
           "to show the phone's apps. FUP can download them for you, or use the ones already "
           "installed on this computer.\n\n"
           "This takes about a minute.", "onboarding.welcome.text"),
        this);
    text->setWordWrap(true);
    text->setTextFormat(Qt::PlainText);
    layout->addWidget(text);
    layout->addStretch();
}

// ---------------------------------------------------------------------------------------------
// Tools
// ---------------------------------------------------------------------------------------------

namespace {
QString sourceText(ToolsManager::Source s)
{
    switch (s) {
    case ToolsManager::Managed: return QObject::tr("Installed by FUP", "tools.source.managed");
    case ToolsManager::Custom: return QObject::tr("Custom path", "tools.source.custom");
    case ToolsManager::System: return QObject::tr("Found on this computer", "tools.source.system");
    case ToolsManager::None: break;
    }
    return QString();
}
} // namespace

ToolsPage::ToolsPage(QWidget *parent) : QWizardPage(parent)
{
    setTitle(tr("Tools", "onboarding.tools.title"));
    setSubTitle(tr("FUP needs these tools. Download them here, or use the ones already on this computer.",
                   "onboarding.tools.subtitle"));
    auto *layout = new QVBoxLayout(this);

    auto *grid = new QGridLayout;
    grid->setColumnStretch(1, 1);
    for (int i = 0; i < ToolsManager::kToolCount; ++i) {
        const auto tool = static_cast<ToolsManager::Tool>(i);
        Row &r = rows_[i];
        r.name = new QLabel(ToolsManager::toolLabel(tool), this);
        QFont bold = r.name->font();
        bold.setBold(true);
        r.name->setFont(bold);
        r.state = new QLabel(this);
        r.state->setTextFormat(Qt::PlainText);
        r.detail = new QLabel(this);
        r.detail->setTextFormat(Qt::PlainText);
        r.detail->setWordWrap(true);
        r.detail->setForegroundRole(QPalette::PlaceholderText);
        r.bar = new QProgressBar(this);
        r.bar->setTextVisible(false);
        r.bar->setMaximumHeight(8);
        r.bar->hide();
        r.primary = new QPushButton(this);
        r.secondary = new QPushButton(this);
        connect(r.primary, &QPushButton::clicked, this, [this, i]() { primaryClicked(i); });
        connect(r.secondary, &QPushButton::clicked, this, [this, i]() { secondaryClicked(i); });

        const int row = i * 3;
        grid->addWidget(r.name, row, 0);
        grid->addWidget(r.state, row, 1);
        grid->addWidget(r.primary, row, 2);
        grid->addWidget(r.secondary, row, 3);
        grid->addWidget(r.detail, row + 1, 0, 1, 4);
        grid->addWidget(r.bar, row + 2, 0, 1, 4);
    }
    layout->addLayout(grid);

    summary_ = new QLabel(this);
    summary_->setWordWrap(true);
    summary_->setTextFormat(Qt::PlainText);
    layout->addWidget(summary_);

    banner_ = new QLabel(this);
    banner_->setWordWrap(true);
    banner_->setTextFormat(Qt::PlainText);
    banner_->hide();
    applyUpdate_ = new QPushButton(tr("Update tools", "tools.update_button"), this);
    applyUpdate_->hide();
    auto *bannerRow = new QHBoxLayout;
    bannerRow->addWidget(banner_, 1);
    bannerRow->addWidget(applyUpdate_);
    layout->addLayout(bannerRow);

    auto *bottom = new QHBoxLayout;
    downloadAll_ = new QPushButton(tr("Download all", "tools.download_all"), this);
    checkNow_ = new QPushButton(tr("Check for updates", "tools.check_now"), this);
    autoCheck_ = new QCheckBox(tr("Check for updates automatically", "tools.auto_check"), this);
    autoCheck_->setChecked(Config::readSetting(QStringLiteral("tools/checkUpdates"), true).toBool());
    bottom->addWidget(downloadAll_);
    bottom->addWidget(checkNow_);
    bottom->addStretch();
    bottom->addWidget(autoCheck_);
    layout->addLayout(bottom);

    ToolsManager &tm = ToolsManager::instance();
    connect(downloadAll_, &QPushButton::clicked, this, [this]() {
        for (Row &r : rows_)
            r.error.clear();
        ToolsManager::instance().installAll();
    });
    connect(checkNow_, &QPushButton::clicked, this, [this]() {
        checkNow_->setEnabled(false);
        summary_->setText(tr("Checking for updates...", "tools.checking"));
        ToolsManager::instance().checkForUpdates();
    });
    connect(applyUpdate_, &QPushButton::clicked, this, [this]() {
        ToolsManager &t = ToolsManager::instance();
        if (t.acceptUpdate()) {
            banner_->hide();
            applyUpdate_->hide();
            t.installAll();
        }
        refresh();
    });
    connect(autoCheck_, &QCheckBox::toggled, this, [](bool on) {
        Config::writeSetting(QStringLiteral("tools/checkUpdates"), on);
    });
    connect(&tm, &ToolsManager::installStarted, this, &ToolsPage::onInstallStarted);
    connect(&tm, &ToolsManager::installStage, this, &ToolsPage::onInstallStage);
    connect(&tm, &ToolsManager::installProgress, this, &ToolsPage::onInstallProgress);
    connect(&tm, &ToolsManager::installFinished, this, &ToolsPage::onInstallFinished);
    connect(&tm, &ToolsManager::statusChanged, this, &ToolsPage::refresh);
    connect(&tm, &ToolsManager::updateAvailable, this, &ToolsPage::onUpdateAvailable);
    connect(&tm, &ToolsManager::updateCheckFinished, this, &ToolsPage::onUpdateCheckFinished);
}

void ToolsPage::initializePage()
{
    if (!ToolsManager::instance().pendingRelease().isEmpty())
        onUpdateAvailable(ToolsManager::instance().pendingRelease(), QStringList());
    refresh();
}

void ToolsPage::refresh()
{
    ToolsManager &tm = ToolsManager::instance();
    const QList<ToolsManager::ToolStatus> all = tm.statuses();
    bool anyProblem = false;
    bool anyWork = false;
    for (const ToolsManager::ToolStatus &st : all) {
        Row &r = rows_[st.tool];
        const bool busy = tm.isInstalling(st.tool);
        r.installing = busy;
        r.bar->setVisible(busy);

        QString stateText;
        QString detailText;
        if (busy) {
            stateText = r.stage.isEmpty() ? tr("Waiting...", "tools.state.waiting") : r.stage;
        } else if (!r.error.isEmpty()) {
            stateText = tr("Failed", "tools.state.failed");
            detailText = r.error;
        } else if (st.versionMismatch) {
            stateText = tr("Version mismatch", "tools.state.mismatch");
            detailText = tr("scrcpy and its server must have the same version. Download them again.",
                            "tools.state.mismatch_detail");
        } else if (st.found) {
            stateText = tr("Ready", "tools.state.ready");
            QStringList parts;
            parts << sourceText(st.source);
            if (!st.version.isEmpty())
                parts << tr("version %1", "tools.version").arg(st.version);
            if (st.updateAvailable)
                parts << tr("update available: %1", "tools.update_available").arg(st.availableVersion);
            if (!st.path.isEmpty())
                parts << st.path;
            else if (st.tool == ToolsManager::ScrcpyServer)
                parts << tr("built into scrcpy", "tools.builtin_server");
            detailText = parts.join(QStringLiteral("  -  "));
        } else {
            stateText = tr("Not found", "tools.state.missing");
            if (!st.downloadable)
                detailText = tr("There is no download for this computer. Install it yourself and set its path in Settings.",
                                "tools.state.no_download");
        }
        r.state->setText(stateText);
        r.detail->setText(detailText);
        r.detail->setVisible(!detailText.isEmpty());

        // Primary action
        if (busy) {
            r.primary->setText(tr("Cancel", "tools.cancel"));
            r.primary->setEnabled(true);
            r.primary->show();
        } else {
            QString label;
            if (!r.error.isEmpty())
                label = tr("Retry", "tools.retry");
            else if (!st.found || st.versionMismatch)
                label = tr("Download", "tools.download");
            else if (st.updateAvailable)
                label = tr("Update", "tools.update");
            const bool show = !label.isEmpty() && st.downloadable;
            r.primary->setText(label);
            r.primary->setVisible(show);
            r.primary->setEnabled(show);
            if (show)
                anyWork = true;
        }
        // Secondary action: switch between FUP's copy and the one on the computer.
        r.secondary->setVisible(false);
        if (!busy) {
            if (st.preferSystem && st.managedInstalled) {
                r.secondary->setText(tr("Use FUP's copy", "tools.use_managed"));
                r.secondary->show();
            } else if (!st.preferSystem && st.source == ToolsManager::Managed && st.systemFound) {
                r.secondary->setText(tr("Use system", "tools.use_system"));
                r.secondary->show();
            } else if (!st.found && st.systemFound && st.preferSystem) {
                r.secondary->setText(tr("Use system", "tools.use_system"));
                r.secondary->show();
            }
        }
        if (st.problem())
            anyProblem = true;
    }

    downloadAll_->setEnabled(!tm.isBusy() && !tm.missingTools().isEmpty());
    checkNow_->setEnabled(!tm.isBusy());
    if (tm.isBusy())
        summary_->setText(QString());
    else if (!anyProblem)
        summary_->setText(tr("Everything is ready. FUP works without an internet connection from here.",
                             "tools.summary.ready"));
    else if (anyWork)
        summary_->setText(tr("Some tools are missing. Download them to continue, or use your own installs from Settings.",
                             "tools.summary.missing"));
    else
        summary_->setText(tr("Some tools are missing and cannot be downloaded for this computer.",
                             "tools.summary.cannot"));
}

void ToolsPage::onInstallStarted(ToolsManager::Tool tool)
{
    Row &r = rows_[tool];
    r.error.clear();
    r.stage = tr("Waiting...", "tools.state.waiting");
    r.bar->setRange(0, 0);
    refresh();
}

void ToolsPage::onInstallStage(ToolsManager::Tool tool, const QString &stage)
{
    Row &r = rows_[tool];
    r.stage = stage;
    r.state->setText(stage);
}

void ToolsPage::onInstallProgress(ToolsManager::Tool tool, qint64 received, qint64 total)
{
    Row &r = rows_[tool];
    if (total > 0) {
        r.bar->setRange(0, 1000);
        r.bar->setValue(static_cast<int>((received * 1000) / total));
        r.state->setText(tr("Downloading... %1%", "tools.state.downloading_percent")
                             .arg(QString::number((received * 100) / total)));
    } else {
        r.bar->setRange(0, 0);
    }
}

void ToolsPage::onInstallFinished(ToolsManager::Tool tool, bool ok, const QString &error)
{
    Row &r = rows_[tool];
    r.stage.clear();
    r.error = ok ? QString() : error;
    refresh();
}

void ToolsPage::onUpdateAvailable(const QString &release, const QStringList &)
{
    Q_UNUSED(release);
    banner_->setText(tr("A newer set of tools is available. Update to get the latest versions.",
                        "tools.update_banner"));
    banner_->show();
    applyUpdate_->show();
}

void ToolsPage::onUpdateCheckFinished(bool ok, const QString &error)
{
    checkNow_->setEnabled(!ToolsManager::instance().isBusy());
    if (!ok) {
        summary_->setText(error);
        return;
    }
    if (ToolsManager::instance().pendingRelease().isEmpty())
        summary_->setText(tr("Your tools are up to date.", "tools.up_to_date"));
}

void ToolsPage::primaryClicked(int tool)
{
    ToolsManager &tm = ToolsManager::instance();
    const auto t = static_cast<ToolsManager::Tool>(tool);
    if (tm.isInstalling(t)) {
        tm.cancel(t);
        return;
    }
    rows_[tool].error.clear();
    tm.install(t);
    refresh();
}

void ToolsPage::secondaryClicked(int tool)
{
    ToolsManager &tm = ToolsManager::instance();
    const auto t = static_cast<ToolsManager::Tool>(tool);
    tm.setPreferSystem(t, !tm.preferSystem(t));
    // The scrcpy client and its server must come from the same place.
    if (t == ToolsManager::Scrcpy)
        tm.setPreferSystem(ToolsManager::ScrcpyServer, tm.preferSystem(t));
    tm.invalidateCache();
    refresh();
}

// ---------------------------------------------------------------------------------------------
// Phone
// ---------------------------------------------------------------------------------------------

PhonePage::PhonePage(QWidget *parent) : QWizardPage(parent)
{
    setTitle(tr("Connect your phone", "onboarding.phone.title"));
    setSubTitle(tr("Turn on USB debugging once, then connect the phone with a USB cable.",
                   "onboarding.phone.subtitle"));
    auto *layout = new QVBoxLayout(this);
    auto *steps = new QLabel(
        tr("1. On the phone open Settings > About phone and tap Build number 7 times to enable "
           "Developer options.\n"
           "2. Open Settings > Developer options and turn on USB debugging. On some phones "
           "(Xiaomi, for example) also turn on Install via USB.\n"
           "3. Connect the phone to this computer and accept the \"Allow USB debugging\" prompt.\n\n"
           "The first time a phone connects, FUP installs its Android app and asks for the "
           "permissions it needs.", "onboarding.phone.steps"),
        this);
    steps->setWordWrap(true);
    steps->setTextFormat(Qt::PlainText);
    layout->addWidget(steps);

    layout->addWidget(new QLabel(tr("Connected phones", "onboarding.phone.list_label"), this));
    devices_ = new QListWidget(this);
    devices_->setSelectionMode(QAbstractItemView::NoSelection);
    layout->addWidget(devices_, 1);
    hint_ = new QLabel(this);
    hint_->setWordWrap(true);
    hint_->setTextFormat(Qt::PlainText);
    layout->addWidget(hint_);

    adb_.setProcessChannelMode(QProcess::MergedChannels);
    connect(&adb_, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int, QProcess::ExitStatus) { onPollFinished(); });
    connect(&adb_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            devices_->clear();
            hint_->setText(tr("adb is not available yet. Go back and download the tools.",
                              "onboarding.phone.no_adb"));
        }
    });
    timer_.setInterval(2500);
    connect(&timer_, &QTimer::timeout, this, &PhonePage::poll);
}

void PhonePage::initializePage()
{
    poll();
    timer_.start();
}

void PhonePage::cleanupPage()
{
    stopPolling();
}

bool PhonePage::validatePage()
{
    stopPolling();
    return true;
}

void PhonePage::stopPolling()
{
    timer_.stop();
    if (adb_.state() != QProcess::NotRunning)
        adb_.kill();
}

void PhonePage::poll()
{
    if (adb_.state() != QProcess::NotRunning)
        return;
    Config config;
    adb_.start(config.adbPath(), QStringList() << QStringLiteral("devices") << QStringLiteral("-l"));
}

void PhonePage::onPollFinished()
{
    // Text from adb is untrusted: shown as plain item text only.
    const QString out = QString::fromUtf8(adb_.readAll()).remove(QLatin1Char('\r'));
    static const QRegularExpression line(QStringLiteral("^(\\S+)\\s+(device|unauthorized|offline)\\b(.*)$"));
    static const QRegularExpression modelRe(QStringLiteral("model:(\\S+)"));
    devices_->clear();
    bool ready = false;
    bool unauthorized = false;
    for (const QString &raw : out.split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch m = line.match(raw.trimmed());
        if (!m.hasMatch())
            continue;
        const QString state = m.captured(2);
        QString name = modelRe.match(m.captured(3)).captured(1);
        name.replace(QLatin1Char('_'), QLatin1Char(' '));
        QString label = name.isEmpty() ? m.captured(1) : name + QStringLiteral(" (") + m.captured(1) + QLatin1Char(')');
        if (state == QLatin1String("device")) {
            label += QStringLiteral(" - ") + tr("ready", "onboarding.phone.state_ready");
            ready = true;
        } else if (state == QLatin1String("unauthorized")) {
            label += QStringLiteral(" - ") + tr("accept the USB debugging prompt on the phone",
                                                "onboarding.phone.state_unauthorized");
            unauthorized = true;
        } else {
            label += QStringLiteral(" - ") + tr("offline", "onboarding.phone.state_offline");
        }
        devices_->addItem(label);
    }
    if (ready)
        hint_->setText(tr("A phone is connected. You can finish the setup.", "onboarding.phone.hint_ready"));
    else if (unauthorized)
        hint_->setText(tr("Look at the phone screen and tap Allow.", "onboarding.phone.hint_allow"));
    else
        hint_->setText(tr("No phone detected yet. You can also continue and connect it later.",
                          "onboarding.phone.hint_none"));
}

// ---------------------------------------------------------------------------------------------
// Done
// ---------------------------------------------------------------------------------------------

DonePage::DonePage(QWidget *parent) : QWizardPage(parent)
{
    setTitle(tr("All set", "onboarding.done.title"));
    auto *layout = new QVBoxLayout(this);
    text_ = new QLabel(this);
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::PlainText);
    layout->addWidget(text_);
    layout->addStretch();
}

void DonePage::initializePage()
{
    if (ToolsManager::instance().requiredToolsReady())
        text_->setText(tr("FUP is ready. It stays in the menu bar; open the window from its icon.\n\n"
                          "You can check the tools again any time from Settings or the tray menu.",
                          "onboarding.done.ready"));
    else
        text_->setText(tr("Some tools are still missing, so FUP will not work yet. Open the setup again "
                          "from Settings or the tray menu to finish it.", "onboarding.done.missing"));
}

#include "onboarding_dialog.h"
#include "file_integration.h"

#include "config.h"
#include "mac_effects.h"
#include "mac_material.h"
#include "native_dialogs.h"

#include <QLinearGradient>
#include <QSvgRenderer>
#include <QMouseEvent>
#include <QPainterPath>
#include <QWindow>
#include <QPainter>
#include <QRadialGradient>

#include <QAbstractButton>
#include <QCheckBox>
#include <QDebug>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPointer>
#include <QStyle>
#include <QTimer>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>


// ---------------------------------------------------------------------------------------------
// Illustrations and page header
// ---------------------------------------------------------------------------------------------

namespace {
enum class ArtKind { Welcome, Tools, Notifications, FileMenu, Phone, Done };

/// Illustration from the resources (imgs/onboarding/ill_*.svg), scaled to fit.
class OnboardingArt : public QWidget
{
public:
    OnboardingArt(ArtKind kind, QWidget *parent) : QWidget(parent)
    {
        const char *name = "welcome";
        switch (kind) {
        case ArtKind::Welcome: name = "welcome"; break;
        case ArtKind::Tools: name = "tools"; break;
        case ArtKind::Notifications: name = "notifications"; break;
        case ArtKind::FileMenu: name = "finder"; break;
        case ArtKind::Phone: name = "usb"; break;
        case ArtKind::Done: name = "done"; break;
        }
        renderer_.load(QStringLiteral(":/onboarding/ill_%1.svg").arg(QLatin1String(name)));
        setFixedHeight(150);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal s = qMin(width() / 300.0, height() / 180.0);
        const QRectF target((width() - 300 * s) / 2, (height() - 180 * s) / 2, 300 * s, 180 * s);
        renderer_.render(&p, target);
    }

private:
    QSvgRenderer renderer_;
};

/// Illustration, big title and one short line: the top of every page.
QWidget *makeHeader(QWidget *parent, ArtKind kind, const QString &title, const QString &subtitle)
{
    auto *box = new QWidget(parent);
    box->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    auto *l = new QVBoxLayout(box);
    l->setContentsMargins(0, 0, 0, 6);
    l->setSpacing(6);
    l->addWidget(new OnboardingArt(kind, box));
    auto *t = new QLabel(title, box);
    QFont f = t->font();
    f.setPointSizeF(f.pointSizeF() * 1.7);
    f.setBold(true);
    t->setFont(f);
    t->setAlignment(Qt::AlignCenter);
    t->setTextFormat(Qt::PlainText);
    l->addWidget(t);
    if (!subtitle.isEmpty()) {
        auto *s = new QLabel(subtitle, box);
        s->setAlignment(Qt::AlignCenter);
        s->setWordWrap(true);
        s->setTextFormat(Qt::PlainText);
        const bool dark = parent != nullptr && parent->palette().window().color().lightness() < 128;
        if (native_dialogs::enabled())
            s->setStyleSheet(dark ? QStringLiteral("color: rgba(255,255,255,0.62); font-size: 14px;")
                                  : QStringLiteral("color: rgba(0,0,0,0.55); font-size: 14px;"));
        else
            s->setStyleSheet(dark ? QStringLiteral("color: #9FB2CB; font-size: 14px;")
                                  : QStringLiteral("color: #51647C; font-size: 14px;"));
        l->addWidget(s);
    }
    return box;
}
} // namespace

// ---------------------------------------------------------------------------------------------
// Wizard
// ---------------------------------------------------------------------------------------------

OnboardingDialog::OnboardingDialog(QWidget *parent, PageId start) : QWizard(parent)
{
    setWindowTitle(tr("Set up FUP", "onboarding.title"));
    // No title bar: a rounded, draggable surface with its own close button.
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground);
    setOption(QWizard::NoBackButtonOnStartPage, true);
    setOption(QWizard::NoCancelButtonOnLastPage, true);
    setOption(QWizard::HaveHelpButton, false);
#ifdef Q_OS_MAC
    alertLook = native_dialogs::enabled();
#endif
    setMinimumSize(alertLook ? QSize(700, 0) : QSize(700, 720));
    setWizardStyle(QWizard::ClassicStyle);
    setContentsMargins(26, 22, 26, 18);   // the layout is created on first show
    setPage(WelcomePageId, new WelcomePage);
    setPage(ToolsPageId, new ToolsPage);
    setPage(NotificationsPageId, new NotificationsPage);
    setPage(FileMenuPageId, new FileMenuPage);
    setPage(PhonePageId, new PhonePage);
    setPage(DonePageId, new DonePage);
    setStartId(start);
    setButtonText(QWizard::FinishButton, tr("Done", "onboarding.done_button"));
    // Explicit texts so the wizard never shows Qt's English defaults when qtbase_<lang>.qm is missing.
    setButtonText(QWizard::NextButton, tr("Next", "onboarding.next_button"));
    setButtonText(QWizard::BackButton, tr("Back", "onboarding.back_button"));
    setButtonText(QWizard::CancelButton, tr("Cancel", "onboarding.cancel_button"));

    const bool dark = palette().window().color().lightness() < 128;
    const QString text = alertLook ? (dark ? QStringLiteral("#F2F4F7") : QStringLiteral("#14161A"))
                                   : (dark ? QStringLiteral("#E8EEF6") : QStringLiteral("#1F2A3A"));
    if (alertLook) {
        // The look of a system alert: translucent card, neutral buttons, the system accent for the main one.
        material = new MacMaterial(this, mac_effects::Material::Popover, mac_effects::Blending::BehindWindow, 26);
        QColor accent = mac_effects::accentColor();
        if (!accent.isValid())
            accent = QColor(0x0A, 0x84, 0xFF);
        const QString text2 = dark ? QStringLiteral("#F2F4F7") : QStringLiteral("#14161A");
        const QString neutral = dark ? QStringLiteral("rgba(255,255,255,0.14)") : QStringLiteral("rgba(0,0,0,0.08)");
        const QString neutralHover = dark ? QStringLiteral("rgba(255,255,255,0.22)") : QStringLiteral("rgba(0,0,0,0.14)");
        setStyleSheet(QStringLiteral(
            "QWizard QPushButton { border-radius: 17px; padding: 6px 22px; min-height: 22px; border: none;"
            "  background: %2; color: %1; font-size: 14px; }"
            "QWizard QPushButton:hover { background: %3; }"
            "QWizard QPushButton:disabled { color: rgba(128,128,128,0.7); background: rgba(128,128,128,0.10); }"
            "QWizard QPushButton[primary=\"true\"] { background: %4; color: white; font-weight: 600; }"
            "QWizard QPushButton[primary=\"true\"]:hover { background: %5; }"
            "QWizard QPushButton[primary=\"true\"]:disabled { background: rgba(128,128,128,0.25); color: rgba(255,255,255,0.7); }"
            "QWizard QProgressBar { background: rgba(128,128,128,0.25); border: none; border-radius: 4px; }"
            "QWizard QProgressBar::chunk { background: %4; border-radius: 4px; }"
            "QWizard QListWidget { background: rgba(128,128,128,0.12); border: none; border-radius: 12px; padding: 6px; }")
            .arg(text2, neutral, neutralHover, accent.name(), accent.lighter(115).name()));
    } else
    setStyleSheet(QStringLiteral(
        "QWizard QPushButton { border-radius: 14px; padding: 8px 22px; min-height: 22px;"
        "  background: rgba(127,155,190,0.20); border: 1px solid rgba(127,155,190,0.38); color: %1; }"
        "QWizard QPushButton:hover { background: rgba(127,155,190,0.34); }"
        "QWizard QPushButton:pressed { background: rgba(127,155,190,0.48); }"
        "QWizard QPushButton:disabled { color: rgba(127,127,127,0.7); background: rgba(127,155,190,0.08); }"
        "QWizard QPushButton[primary=\"true\"] { background: #1A8247; border: none; color: white; font-weight: 600; }"
        "QWizard QPushButton[primary=\"true\"]:hover { background: #1F9654; }"
        "QWizard QPushButton[primary=\"true\"]:pressed { background: #166B3A; }"
        "QWizard QPushButton[primary=\"true\"]:disabled { background: rgba(26,130,71,0.35); color: rgba(255,255,255,0.7); }"
        "QWizard QProgressBar { background: rgba(127,155,190,0.25); border: none; border-radius: 4px; }"
        "QWizard QProgressBar::chunk { background: #1A8247; border-radius: 4px; }"
        "QWizard QListWidget { background: rgba(127,155,190,0.10); border: 1px solid rgba(127,155,190,0.25);"
        "  border-radius: 12px; padding: 6px; }").arg(text));
    for (QWizard::WizardButton b : {QWizard::NextButton, QWizard::FinishButton, QWizard::CommitButton})
    {
        button(b)->setProperty("primary", true);
        button(b)->style()->unpolish(button(b));
        button(b)->style()->polish(button(b));
    }

    auto *closeButton = new QPushButton(QStringLiteral("\u00D7"), this);
    closeButton->setObjectName(QStringLiteral("onboardingClose"));
    closeButton->setFixedSize(28, 28);
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setStyleSheet(QStringLiteral(
        "QPushButton { border: none; border-radius: 14px; background: transparent; font-size: 18px; padding: 0; color: %1; }"
        "QPushButton:hover { background: rgba(127,155,190,0.30); }").arg(text));
    closeButton->setAccessibleName(tr("Close", "onboarding.close"));
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    closeButton->move(width() - 40, 12);
    closeButton->raise();

    hideRulers();
    if (alertLook) {
        connect(this, &QWizard::currentIdChanged, this, [this]() { QTimer::singleShot(0, this, [this]() { fitToPage(); }); });
    }
}

void OnboardingDialog::fitToPage()
{
    QWizardPage *page = currentPage();
    if (page == nullptr || !isVisible())
        return;
    // The pages share one stack whose height is that of the tallest page: the others stop counting.
    for (int pid : pageIds()) {
        QWizardPage *other = this->page(pid);
        other->setSizePolicy(QSizePolicy::Preferred, other == page ? QSizePolicy::Preferred : QSizePolicy::Ignored);
        other->updateGeometry();
    }
    layout()->invalidate();
    layout()->activate();
    // Everything around the page (margins, buttons) is what the window has beyond the page itself.
    const int chrome = height() - page->height();
    const int wanted = page->sizeHint().height() + chrome + 8;
    setMinimumHeight(0);
    resize(width(), qMax(wanted, 360));
}

void OnboardingDialog::hideRulers()
{
    // QWizard draws divider lines (QWizardRuler) around the page: this design has none.
    // The ruler class has no meta object of its own, so it is found by shape: a thin, wide child.
    for (QWidget *w : findChildren<QWidget *>()) {
        if (qobject_cast<QAbstractButton *>(w) != nullptr || qobject_cast<QLabel *>(w) != nullptr)
            continue;
        const bool thin = w->isVisible() && w->height() <= 4 && w->width() >= width() / 3;
        if (thin) {
            qDebug() << "hiding ruler" << w->metaObject()->className() << w->geometry();
            w->hide();
        }
    }
}

void OnboardingDialog::showEvent(QShowEvent *event)
{
    QWizard::showEvent(event);
#ifdef Q_OS_MAC
    if (alertLook)
        mac_effects::setSystemShadow(this, true);
#endif
    hideRulers();
    QTimer::singleShot(0, this, [this]() { hideRulers(); if (alertLook) fitToPage(); });
}

void OnboardingDialog::resizeEvent(QResizeEvent *event)
{
    QWizard::resizeEvent(event);
    if (auto *b = findChild<QPushButton *>(QStringLiteral("onboardingClose")))
        b->move(width() - 40, 12);
}

void OnboardingDialog::mousePressEvent(QMouseEvent *event)
{
    // Dragging anywhere on the free surface moves the window (there is no title bar).
    if (event->button() == Qt::LeftButton && windowHandle() != nullptr)
        windowHandle()->startSystemMove();
    QWizard::mousePressEvent(event);
}

static OnboardingDialog::PermissionRequester &requesterStorage()
{
    static OnboardingDialog::PermissionRequester requester;
    return requester;
}

void OnboardingDialog::setNotificationRequester(PermissionRequester requester)
{
    requesterStorage() = std::move(requester);
}

OnboardingDialog::PermissionRequester OnboardingDialog::notificationRequester()
{
    return requesterStorage();
}

int OnboardingDialog::nextId() const
{
    int next = QWizard::nextId();
    // Without a permission to ask for (not macOS) the Notifications page is skipped.
    if (next == NotificationsPageId && !requesterStorage())
        next = FileMenuPageId;
    // The file manager menu page only exists where the system has such a menu entry.
    if (next == FileMenuPageId && !FileIntegration::isSupported())
        next = PhonePageId;
    return next;
}

void OnboardingDialog::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    if (alertLook) {
        QPainter ap(this);
        ap.setRenderHint(QPainter::Antialiasing);
        QPainterPath card;
        card.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 26, 26);
        const bool isDark = palette().window().color().lightness() < 128;
        QColor tint = isDark ? QColor(0x2A, 0x2A, 0x2C) : QColor(0xF6, 0xF6, 0xF6);
        tint.setAlpha(material != nullptr && material->isActive() ? (isDark ? 120 : 140) : 255);
        ap.fillPath(card, tint);
        ap.setPen(QPen(isDark ? QColor(255, 255, 255, 30) : QColor(0, 0, 0, 30), 1));
        ap.setBrush(Qt::NoBrush);
        ap.drawPath(card);
        return;
    }
    // Same backdrop as the phone app: soft slate-blue glows, no grid.
    const bool dark = palette().window().color().lightness() < 128;
    const QColor base = dark ? QColor(0x0B, 0x1B, 0x2E) : QColor(0xF4, 0xF7, 0xFB);
    const QColor blob = dark ? QColor(0x3E, 0x6A, 0xA8) : QColor(0x7F, 0x9B, 0xBE);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(rect()), 22, 22);
    p.setClipPath(clip);
    p.fillRect(rect(), base);
    QRadialGradient top(QPointF(0, height() * 0.1), width() * 0.95);
    top.setColorAt(0, QColor(blob.red(), blob.green(), blob.blue(), 140));
    top.setColorAt(1, QColor(blob.red(), blob.green(), blob.blue(), 0));
    p.fillRect(rect(), top);
    QRadialGradient bottom(QPointF(width(), height()), width() * 0.9);
    bottom.setColorAt(0, QColor(blob.red(), blob.green(), blob.blue(), 95));
    bottom.setColorAt(1, QColor(blob.red(), blob.green(), blob.blue(), 0));
    p.fillRect(rect(), bottom);
    p.setClipping(false);
    p.setPen(QPen(QColor(blob.red(), blob.green(), blob.blue(), 110), 1));
    p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 22, 22);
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
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(makeHeader(this, ArtKind::Welcome, tr("Your phone, on your computer", "onboarding.welcome.title2"),
                                 tr("Notifications, calls and apps. Setup takes a minute.", "onboarding.welcome.sub")));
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
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(makeHeader(this, ArtKind::Tools, tr("Tools to get started", "onboarding.tools.title2"),
                                 tr("FUP uses supporting tools to connect to your phone and display its apps. It can download what it needs, or use tools already installed on this computer.", "onboarding.tools.sub2")));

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
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(makeHeader(this, ArtKind::Phone, tr("Connect your phone", "onboarding.phone.title2"),
                                 tr("USB debugging and a cable, or pair over Wi-Fi from the tray.", "onboarding.phone.sub2")));
    auto *steps = new QLabel(
        tr("1  Settings > About phone: tap Build number 7 times\n"
           "2  Developer options: turn on USB debugging\n"
           "3  Plug it in and accept the prompt", "onboarding.phone.steps2"),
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

FileMenuPage::FileMenuPage(QWidget *parent) : QWizardPage(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(makeHeader(this, ArtKind::FileMenu, tr("Install apps from your files", "onboarding.menu.title"),
                                 tr("Right-click an .apk or .aab file and choose \"Install on Android with FUP\".",
                                    "onboarding.menu.sub")));
    allow_ = new QPushButton(tr("Add it to the right-click menu", "onboarding.menu.allow"), this);
    layout->addWidget(allow_);
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    layout->addWidget(status_);
    open_ = new QPushButton(tr("Open the extension settings...", "onboarding.menu.open"), this);
    open_->hide();
    layout->addWidget(open_);
    layout->addStretch();
    connect(open_, &QPushButton::clicked, this, []() { FileIntegration::openMenuSettings(); });
    connect(allow_, &QPushButton::clicked, this, [this]() {
        FileIntegration().requestMenu();
        refresh();
    });
}

void FileMenuPage::initializePage()
{
    refresh();
}

void FileMenuPage::refresh()
{
    const FileIntegration::MenuState state = FileIntegration().menuState();
    switch (state) {
    case FileIntegration::MenuState::Enabled:
        status_->setText(tr("The menu entry is on. You can turn it off later in Settings.", "onboarding.menu.ok"));
        allow_->setEnabled(false);
        open_->hide();
        break;
    case FileIntegration::MenuState::Disabled:
        status_->setText(tr("The entry exists but the system keeps it off. Turn it on in System Settings > Extensions > Finder.",
                            "onboarding.menu.disabled"));
        allow_->setEnabled(true);
        open_->setVisible(true);
        break;
    default:
        status_->setText(tr("Not added yet. This is optional: you can also add it later in Settings.", "onboarding.menu.none"));
        allow_->setEnabled(true);
        open_->hide();
        break;
    }
}

NotificationsPage::NotificationsPage(QWidget *parent) : QWizardPage(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(makeHeader(this, ArtKind::Notifications, tr("Allow notifications", "onboarding.notif.title2"),
                                 tr("Phone alerts appear here, with reply.", "onboarding.notif.sub")));
    allow_ = new QPushButton(tr("Allow notifications", "onboarding.notif.allow"), this);
    layout->addWidget(allow_);
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto *openSettings = new QPushButton(tr("Open Notification Settings...", "onboarding.notif.open"), this);
    openSettings->hide();
    layout->addWidget(openSettings);
    layout->addStretch();
    connect(openSettings, &QPushButton::clicked, this, []() { mac_effects::openNotificationSettings(); });
    connect(allow_, &QPushButton::clicked, this, [this, openSettings]() {
        const auto request = OnboardingDialog::notificationRequester();
        if (!request)
            return;
        allow_->setEnabled(false);
        QPointer<NotificationsPage> self(this);
        request([self, openSettings](bool ok) {
            if (self.isNull())
                return;
            self->allow_->setEnabled(!ok);
            self->status_->setText(ok ? tr("Notifications are allowed.", "onboarding.notif.ok")
                                      : tr("Not allowed. You can turn it on in System Settings > Notifications > FUP.",
                                           "onboarding.notif.denied"));
            openSettings->setVisible(!ok);
        });
    });
}

DonePage::DonePage(QWidget *parent) : QWizardPage(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(makeHeader(this, ArtKind::Done, tr("All set", "onboarding.done.title"), QString()));
    text_ = new QLabel(this);
    text_->setWordWrap(true);
    text_->setTextFormat(Qt::PlainText);
    text_->setAlignment(Qt::AlignCenter);
    layout->addWidget(text_);
    layout->addStretch();
}

void DonePage::initializePage()
{
    if (ToolsManager::instance().requiredToolsReady())
        text_->setText(tr("FUP is ready. Find it in the menu bar.", "onboarding.done.ready2"));
    else
        text_->setText(tr("Some tools are missing. Run the setup again from the tray menu.", "onboarding.done.missing2"));
}

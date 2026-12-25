#include "device_settings_panel.h"
#include "native_dialogs.h"

#include "Defs.h"
#include "config.h"
#include "launchpad_settings.h"
#include "launchpad_settings_dialog.h"

#include <algorithm>
#include <QCheckBox>
#include <QIcon>
#include <QPixmap>
#include <QSignalBlocker>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QRegularExpressionValidator>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {
const QString kInherit = QStringLiteral("");

/// Modes whose size is edited in the grid; they must not show up in the per-app list.
bool isModeKey(const QString &key) {
    return key == Defs::ActionMainScreen || key == Defs::ActionVirtualDesktop || key == Defs::ActionAudio
           || key == Defs::ActionCallAudio;
}

QWidget *scrolled(QWidget *content, QWidget *parent) {
    auto *area = new QScrollArea(parent);
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(content);
    return area;
}

QVBoxLayout *pageLayout(QWidget *page) {
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(12);
    return layout;
}

QLabel *hint(const QString &text, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    QPalette p = label->palette();
    p.setColor(QPalette::WindowText, p.color(QPalette::Disabled, QPalette::WindowText));
    label->setPalette(p);
    return label;
}
/// One row of the "Apps that show notifications" list: check box, large icon and name, all centered
/// on the same line. A click anywhere on the row flips the check box.
class NotifAppRow : public QWidget
{
public:
    NotifAppRow(const QString &pkg, const QString &name, const QPixmap &icon, bool checked, QWidget *parent)
        : QWidget(parent)
    {
        setProperty("pkgId", pkg);
        setProperty("label", name);
        setMinimumHeight(56);
        auto *row = new QHBoxLayout(this);
        row->setContentsMargins(8, 4, 8, 4);
        row->setSpacing(12);
        box = new QCheckBox(this);
        box->setChecked(checked);
        box->setAccessibleName(name);
        row->addWidget(box, 0, Qt::AlignVCenter);
        auto *iconLabel = new QLabel(this);
        iconLabel->setFixedSize(40, 40);
        iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        if (!icon.isNull()) {
            // Device pixels: a 40 pt label on a 2x screen needs an 80 px pixmap marked as such,
            // otherwise it is drawn at 80 pt and cropped.
            const qreal dpr = devicePixelRatioF();
            QPixmap scaled = icon.scaled(QSize(qRound(40 * dpr), qRound(40 * dpr)), Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
            scaled.setDevicePixelRatio(dpr);
            iconLabel->setPixmap(scaled);
        }
        row->addWidget(iconLabel, 0, Qt::AlignVCenter);
        // Name with the package id as a smaller, dimmer subtitle; the pair is centered as a block.
        auto *textColumn = new QVBoxLayout;
        textColumn->setContentsMargins(0, 0, 0, 0);
        textColumn->setSpacing(1);
        auto *text = new QLabel(name, this);
        text->setTextFormat(Qt::PlainText);
        text->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        auto *subtitle = new QLabel(pkg, this);
        subtitle->setTextFormat(Qt::PlainText);
        subtitle->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        QFont small = subtitle->font();
        small.setPointSizeF(qMax<qreal>(8.0, small.pointSizeF() - 2.0));
        subtitle->setFont(small);
        QPalette dim = subtitle->palette();
        dim.setColor(QPalette::WindowText, dim.color(QPalette::Disabled, QPalette::WindowText));
        subtitle->setPalette(dim);
        textColumn->addWidget(text);
        textColumn->addWidget(subtitle);
        row->addLayout(textColumn, 1);
    }

    QCheckBox *checkBox() const { return box; }

protected:
    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->pos()))
            box->toggle();
        QWidget::mouseReleaseEvent(event);
    }

private:
    QCheckBox *box = nullptr;
};

} // namespace

DeviceSettingsPanel::DeviceSettingsPanel(Config *configArg, QWidget *parent)
    : PreferencesTabWidget(parent), config(configArg)
{
    setDocumentMode(true);
    setUsesScrollButtons(true);

    generalHolder = new QWidget;
    auto *holderLayout = new QVBoxLayout(generalHolder);
    holderLayout->setContentsMargins(0, 0, 0, 0);

    addTab(scrolled(buildHomePage(), this), QStringLiteral("square.grid.2x2"), tr("Apps", "cc.tab.apps"));
    addTab(scrolled(buildAlertsPage(), this), QStringLiteral("bell.badge"), tr("Notifications and calls", "cc.page.alerts"));

    auto *mediaContent = new QWidget;
    auto *mediaLayout = pageLayout(mediaContent);
    mediaLayout->addWidget(buildDisplayPage());
    mediaLayout->addWidget(buildAudioPage());
    mediaLayout->addStretch(1);
    addTab(scrolled(mediaContent, this), QStringLiteral("display"), tr("Display and audio", "cc.tab.display_audio"));

    addTab(scrolled(buildDevicePage(), this), QStringLiteral("iphone"), tr("Device", "cc.tab.device"));
}

void DeviceSettingsPanel::setGeneralPage(QWidget *page)
{
    page->setParent(generalHolder);
    generalHolder->layout()->addWidget(page);
}

void DeviceSettingsPanel::showPage(const QString &name)
{
    if (name == QLatin1String("apps") || name == QLatin1String("home"))
        setCurrentIndex(0);
    else if (name == QLatin1String("alerts"))
        setCurrentIndex(1);
    else if (name == QLatin1String("display") || name == QLatin1String("audio")
             || name == QLatin1String("displayAudio"))
        setCurrentIndex(2);
    else if (name == QLatin1String("device") || name == QLatin1String("general")
             || name == QLatin1String("advanced"))
        setCurrentIndex(3);
}

QWidget *DeviceSettingsPanel::takePage(int index)
{
    if (index < 0 || index >= count())
        return nullptr;
    QWidget *page = widget(index);
    removeTab(index);
    page->setParent(nullptr);
    return page;
}

// ---------------------------------------------------------------- building

QComboBox *DeviceSettingsPanel::overrideCombo(const QList<QPair<QString, QString>> &choices, QWidget *parent)
{
    auto *combo = new QComboBox(parent);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(14);
    combo->addItem(tr("Same as global settings", "cc.set.inherit"), kInherit);
    for (const auto &choice : choices)
        combo->addItem(choice.first, choice.second);
    return combo;
}

QWidget *DeviceSettingsPanel::buildDisplayPage()
{
    auto *page = new QWidget;
    auto *root = pageLayout(page);

    // Where phone apps open: each in its own window (coherence mode) or on the mirrored screen.
    auto *modeBox = new QGroupBox(tr("Phone apps", "cc.set.coherence.title"), page);
    auto *modeForm = new QFormLayout(modeBox);
    coherenceCombo = overrideCombo({{tr("On", "ui.motion.on"), "on"}, {tr("Off", "ui.motion.off"), "off"}}, modeBox);
    coherenceCombo->setAccessibleName(tr("Coherence mode", "settings.coherence"));
    modeForm->addRow(tr("Coherence mode", "settings.coherence"), coherenceCombo);
    coherenceHint = hint(QString(), modeBox);
    modeForm->addRow(coherenceHint);
    bindOverrideCombo(coherenceCombo, "coherence");
    root->addWidget(modeBox);

    auto *sizeBox = new QGroupBox(tr("Virtual display size", "cc.set.size.title"), page);
    auto *grid = new QGridLayout(sizeBox);
    grid->addWidget(new QLabel(tr("Mode", "cc.set.size.mode"), sizeBox), 0, 0);
    grid->addWidget(new QLabel(tr("Custom", "cc.set.size.custom"), sizeBox), 0, 1);
    grid->addWidget(new QLabel(tr("Size (WxH)", "cc.set.size.size"), sizeBox), 0, 2);
    grid->addWidget(new QLabel(tr("DPI", "cc.set.size.dpi"), sizeBox), 0, 3);

    const struct { QString pkg; QString dpi; QString label; } defs[] = {
        {QString(), "default", tr("Apps (default)", "cc.set.mode.default")},
        {Defs::ActionMainScreen, "main", tr("Phone screen", "cc.set.mode.main")},
        {Defs::ActionVirtualDesktop, "desktop", tr("Virtual desktop", "cc.set.mode.desktop")},
    };
    static const QRegularExpression sizePattern(QStringLiteral("\\d{0,5}x?\\d{0,5}"));
    int rowIndex = 1;
    for (const auto &def : defs) {
        SizeRow row;
        row.pkgKey = def.pkg;
        row.dpiName = def.dpi;
        row.custom = new QCheckBox(sizeBox);
        row.custom->setAccessibleName(tr("Custom size: %1", "cc.set.size.custom_for").arg(def.label));
        row.size = new QLineEdit(sizeBox);
        row.size->setPlaceholderText(QStringLiteral("1920x1080"));
        row.size->setValidator(new QRegularExpressionValidator(sizePattern, row.size));
        row.size->setMinimumWidth(80);
        row.size->setAccessibleName(tr("Size of %1", "cc.set.size.of").arg(def.label));
        row.dpi = new QSpinBox(sizeBox);
        row.dpi->setRange(0, 640);
        row.dpi->setSpecialValueText(tr("Auto", "cc.set.dpi.auto"));
        row.dpi->setKeyboardTracking(false);
        row.dpi->setAccessibleName(tr("DPI of %1", "cc.set.dpi.of").arg(def.label));
        grid->addWidget(new QLabel(def.label, sizeBox), rowIndex, 0);
        grid->addWidget(row.custom, rowIndex, 1);
        grid->addWidget(row.size, rowIndex, 2);
        grid->addWidget(row.dpi, rowIndex, 3);
        rows.append(row);
        const int index = rows.size() - 1;
        connect(row.custom, &QCheckBox::toggled, this, [this, index] { if (!loading) commitSizeRow(index); });
        connect(row.size, &QLineEdit::editingFinished, this, [this, index] { if (!loading) commitSizeRow(index); });
        connect(row.dpi, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, index](int) {
            if (!loading) commitSizeRow(index);
        });
        ++rowIndex;
    }
    sizeError = new QLabel(sizeBox);
    sizeError->setWordWrap(true);
    sizeError->setTextFormat(Qt::PlainText);
    sizeError->setAccessibleName(tr("Error", "cc.icon.error_name"));
    sizeError->hide();
    grid->addWidget(sizeError, rowIndex, 0, 1, 4);
    grid->addWidget(hint(tr("A size or DPI left empty uses the automatic value. DPI is between 72 and 640.",
                            "cc.set.size.hint"), sizeBox), rowIndex + 1, 0, 1, 4);
    grid->setColumnStretch(2, 1);
    root->addWidget(sizeBox);

    auto *videoBox = new QGroupBox(tr("Video", "cc.set.video.title"), page);
    auto *form = new QFormLayout(videoBox);
    renderCombo = overrideCombo({{tr("Scale to the window", "device.render.scale"), "scale"},
                                 {tr("Center, real size", "device.render.center"), "center"},
                                 {tr("Force a large resolution", "device.render.force"), "force"}}, videoBox);
    renderCombo->setAccessibleName(tr("Video in windows", "device.render"));
    codecCombo = overrideCombo({{"H.264", "h264"}, {"H.265", "h265"}, {"AV1", "av1"}}, videoBox);
    codecCombo->setAccessibleName(tr("Video codec", "cc.set.codec"));
    flexCombo = overrideCombo({{tr("On", "ui.motion.on"), "true"}, {tr("Off", "ui.motion.off"), "false"}}, videoBox);
    flexCombo->setAccessibleName(tr("Resize display with the window", "cc.set.flex"));
    form->addRow(tr("Video in windows", "device.render"), renderCombo);
    form->addRow(tr("Video codec", "cc.set.codec"), codecCombo);
    form->addRow(tr("Resize display with the window", "cc.set.flex"), flexCombo);
    desktopCombo = new QComboBox(videoBox);
    desktopCombo->addItem(tr("Automatic", "cc.set.desktop.auto"), QStringLiteral("auto"));
    desktopCombo->addItem(tr("The phone's own desktop", "cc.set.desktop.system"), QStringLiteral("system"));
    desktopCombo->addItem(tr("FUP desktop (workaround)", "cc.set.desktop.fup"), QStringLiteral("fup"));
    desktopCombo->setAccessibleName(tr("Virtual desktop", "cc.set.desktop"));
    desktopCombo->setToolTip(tr("Automatic uses the phone's own desktop mode when it has one and FUP's desktop "
                                "otherwise. The workaround always uses FUP's desktop and turns on freeform "
                                "windows on the phone.", "cc.set.desktop.tip"));
    form->addRow(tr("Virtual desktop", "cc.set.desktop"), desktopCombo);
    connect(desktopCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        if (loading || id.isEmpty())
            return;
        const QString v = desktopCombo->currentData().toString();
        config->setDeviceSetting(id, "desktopMode", v == "auto" ? QVariant() : QVariant(v));
        changed("desktopMode");
    });
    bindOverrideCombo(renderCombo, "renderMode");
    bindOverrideCombo(codecCombo, "videoCodec");
    bindOverrideCombo(flexCombo, "flexDisplay");
    root->addWidget(videoBox);

    auto *appsBox = new QGroupBox(tr("Size per app", "cc.set.apps.title"), page);
    auto *appsLayout = new QVBoxLayout(appsBox);
    appSizes = new QListWidget(appsBox);
    appSizes->setAccessibleName(tr("Size per app", "cc.set.apps.title"));
    appSizes->setMaximumHeight(110);
    // Empty: a line of text instead of a big blank box.
    auto *appsEmpty = hint(tr("No custom size for any app. Add one below.", "cc.set.apps.empty"), appsBox);
    appsLayout->addWidget(appsEmpty);
    appsLayout->addWidget(appSizes);
    const auto refreshAppsList = [this, appsEmpty]() {
        const bool none = appSizes->count() == 0;
        appSizes->setVisible(!none);
        appsEmpty->setVisible(none);
    };
    connect(appSizes->model(), &QAbstractItemModel::rowsInserted, this, refreshAppsList);
    connect(appSizes->model(), &QAbstractItemModel::rowsRemoved, this, refreshAppsList);
    connect(appSizes->model(), &QAbstractItemModel::modelReset, this, refreshAppsList);
    refreshAppsList();
    auto *addRow = new QHBoxLayout;
    appPkg = new QLineEdit(appsBox);
    appPkg->setPlaceholderText(tr("Package id", "cc.set.apps.pkg"));
    appPkg->setMinimumWidth(80);
    appPkg->setAccessibleName(tr("Package id", "cc.set.apps.pkg"));
    appSize = new QLineEdit(appsBox);
    appSize->setPlaceholderText(QStringLiteral("1280x720"));
    appSize->setValidator(new QRegularExpressionValidator(sizePattern, appSize));
    appSize->setMinimumWidth(70);
    appSize->setAccessibleName(tr("Size (WxH)", "cc.set.size.size"));
    appAdd = new QPushButton(tr("Add", "cc.set.apps.add"), appsBox);
    appRemove = new QPushButton(tr("Remove", "cc.set.apps.remove"), appsBox);
    addRow->addWidget(appPkg, 2);
    addRow->addWidget(appSize, 1);
    addRow->addWidget(appAdd);
    addRow->addWidget(appRemove);
    appsLayout->addLayout(addRow);
    connect(appAdd, &QPushButton::clicked, this, &DeviceSettingsPanel::addAppSize);
    connect(appPkg, &QLineEdit::returnPressed, this, &DeviceSettingsPanel::addAppSize);
    connect(appSize, &QLineEdit::returnPressed, this, &DeviceSettingsPanel::addAppSize);
    connect(appRemove, &QPushButton::clicked, this, &DeviceSettingsPanel::removeAppSize);
    connect(appSizes, &QListWidget::itemSelectionChanged, this, [this] { appRemove->setEnabled(!appSizes->selectedItems().isEmpty()); });
    root->addWidget(appsBox);
    root->addStretch(1);
    return page;
}

QWidget *DeviceSettingsPanel::buildAudioPage()
{
    auto *page = new QWidget;
    auto *root = pageLayout(page);
    auto *box = new QGroupBox(tr("Sound", "cc.set.audio.title"), page);
    auto *form = new QFormLayout(box);
    audioCombo = overrideCombo({{tr("On", "ui.motion.on"), "on"}, {tr("Off", "ui.motion.off"), "off"}}, box);
    audioCombo->setAccessibleName(tr("Sound from app windows", "cc.set.audio.label"));
    form->addRow(tr("Sound from app windows", "cc.set.audio.label"), audioCombo);
    audioHint = hint(QString(), box);
    form->addRow(audioHint);
    bindOverrideCombo(audioCombo, "audio");
    root->addWidget(box);
    root->addStretch(1);
    return page;
}

namespace {
std::function<QList<DeviceSettingsPanel::AppEntry>(const QString &)> &appProvider()
{
    static std::function<QList<DeviceSettingsPanel::AppEntry>(const QString &)> provider;
    return provider;
}
} // namespace

void DeviceSettingsPanel::setAppProvider(std::function<QList<AppEntry>(const QString &deviceId)> provider)
{
    appProvider() = std::move(provider);
}

bool DeviceSettingsPanel::notifAllChecked() const
{
    if (notifApps == nullptr || notifApps->count() == 0)
        return false;
    for (int i = 0; i < notifApps->count(); ++i) {
        const auto *row = dynamic_cast<const NotifAppRow *>(notifApps->itemWidget(notifApps->item(i)));
        if (row != nullptr && !row->checkBox()->isChecked())
            return false;
    }
    return true;
}

void DeviceSettingsPanel::updateNotifToggleAll()
{
    if (notifToggleAll == nullptr)
        return;
    notifToggleAll->setEnabled(notifApps != nullptr && notifApps->count() > 0);
    notifToggleAll->setText(notifAllChecked() ? tr("Select none", "cc.set.notif_apps.none")
                                              : tr("Select all", "cc.set.notif_apps.all"));
}

// One checkable row per app of the phone (plus apps already switched off that the phone no longer lists).
void DeviceSettingsPanel::refreshNotifApps()
{
    if (notifApps == nullptr)
        return;
    const QSignalBlocker blocker(notifApps);
    if (id.isEmpty()) {
        notifApps->clear();
        updateNotifToggleAll();
        return;
    }
    QList<AppEntry> apps = appProvider() ? appProvider()(id) : QList<AppEntry>();
    const QStringList blocked = config->notificationBlockedApps(id);
    for (const QString &pkg : blocked) {
        const bool known = std::any_of(apps.cbegin(), apps.cend(), [&](const AppEntry &a) { return a.pkgId == pkg; });
        if (!known)
            apps.append({pkg, pkg});
    }
    std::sort(apps.begin(), apps.end(), [](const AppEntry &a, const AppEntry &b) {
        return a.label.compare(b.label, Qt::CaseInsensitive) < 0;
    });
    const QString filter = notifAppFilter != nullptr ? notifAppFilter->text().trimmed() : QString();
    QList<AppEntry> shown;
    for (const AppEntry &app : apps) {
        if (filter.isEmpty() || app.label.contains(filter, Qt::CaseInsensitive)
                || app.pkgId.contains(filter, Qt::CaseInsensitive))
            shown.append(app);
    }
    // Nothing changed: leave the list alone, so scroll and a click in progress survive.
    auto rowAt = [this](int i) { return dynamic_cast<NotifAppRow *>(notifApps->itemWidget(notifApps->item(i))); };
    bool same = notifApps->count() == shown.size();
    for (int i = 0; same && i < shown.size(); ++i) {
        const NotifAppRow *row = rowAt(i);
        same = row != nullptr && row->property("pkgId").toString() == shown.at(i).pkgId
               && row->property("label").toString() == shown.at(i).label
               && row->checkBox()->isChecked() == !blocked.contains(shown.at(i).pkgId);
    }
    if (same) {
        updateNotifToggleAll();
        return;
    }
    const int scroll = notifApps->verticalScrollBar()->value();
    notifApps->clear();
    const QString device = id;
    for (const AppEntry &app : shown) {
        auto *item = new QListWidgetItem(notifApps);
        item->setSizeHint(QSize(0, 56));
        item->setFlags(Qt::ItemIsEnabled);
        // A custom row: the check box, the large icon and the name share one centered line.
        QPixmap icon;
        if (Defs::isSafePathComponent(app.pkgId))
            icon = QPixmap(Defs::localIconsPath(id) + QLatin1Char('/') + app.pkgId);
        auto *row = new NotifAppRow(app.pkgId, app.label, icon, !blocked.contains(app.pkgId), notifApps);
        const QString pkg = app.pkgId;
        connect(row->checkBox(), &QCheckBox::toggled, this, [this, device, pkg](bool on) {
            if (loading || device != id)
                return;
            config->setAppNotificationsEnabled(device, pkg, on);
            changed("notifBlocked");
            updateNotifToggleAll();
        });
        notifApps->setItemWidget(item, row);
    }
    notifApps->verticalScrollBar()->setValue(scroll);
    updateNotifToggleAll();
}

QWidget *DeviceSettingsPanel::buildAlertsPage()
{
    auto *page = new QWidget;
    auto *root = pageLayout(page);
    auto *box = new QGroupBox(tr("Notifications and calls", "cc.page.alerts"), page);
    auto *layout = new QVBoxLayout(box);
    notifCheck = new QCheckBox(tr("Show this phone's notifications on the computer", "cc.set.notif"), box);
    callsCheck = new QCheckBox(tr("Show incoming calls on the computer", "cc.set.calls"), box);
    layout->addWidget(notifCheck);
    layout->addWidget(callsCheck);
    auto *otpForm = new QFormLayout;
    otpCombo = new QComboBox(box);
    otpCombo->addItem(tr("Use global", "otp.use_global"), QString());
    otpCombo->addItem(tr("On", "otp.on"), QStringLiteral("on"));
    otpCombo->addItem(tr("Off", "otp.off"), QStringLiteral("off"));
    otpForm->addRow(tr("Copy OTP codes automatically", "otp.device.label"), otpCombo);
    layout->addLayout(otpForm);
    bindOverrideCombo(otpCombo, "otpAutoCopy");
    layout->addWidget(hint(tr("Popup style, position and motion are in the global Settings.", "cc.set.alerts.hint"), box));
    root->addWidget(box);

    // Per-app switch: only the checked apps show their notifications on the computer.
    notifAppsBox = new QGroupBox(tr("Apps that show notifications", "cc.set.notif_apps"), page);
    auto *appsLayout = new QVBoxLayout(notifAppsBox);
    notifAppFilter = new QLineEdit(notifAppsBox);
    notifAppFilter->setClearButtonEnabled(true);
    notifAppFilter->setPlaceholderText(tr("Search apps", "cc.set.notif_apps.search"));
    notifApps = new QListWidget(notifAppsBox);
    notifApps->setMinimumHeight(260);
    notifApps->setIconSize(QSize(40, 40));
    notifApps->setUniformItemSizes(true);
    notifApps->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    // One button that alternates: "Select all" until every listed app is checked, then "Select none".
    notifToggleAll = new QPushButton(tr("Select all", "cc.set.notif_apps.all"), notifAppsBox);
    auto *searchRow = new QHBoxLayout;
    searchRow->setSpacing(8);
    searchRow->addWidget(notifAppFilter, 1);
    searchRow->addWidget(notifToggleAll);
    appsLayout->addLayout(searchRow);
    appsLayout->addWidget(notifApps);
    appsLayout->addWidget(hint(tr("Unchecked apps never show their notifications on the computer. They still show on the phone.", "cc.set.notif_apps.hint"), notifAppsBox));
    connect(notifAppFilter, &QLineEdit::textChanged, this, [this] { refreshNotifApps(); });
    const auto setVisibleApps = [this](bool on) {
        if (id.isEmpty())
            return;
        for (int i = 0; i < notifApps->count(); ++i) {
            const QWidget *row = notifApps->itemWidget(notifApps->item(i));
            if (row != nullptr)
                config->setAppNotificationsEnabled(id, row->property("pkgId").toString(), on);
        }
        refreshNotifApps();
        changed("notifBlocked");
    };
    connect(notifToggleAll, &QPushButton::clicked, this, [this, setVisibleApps] {
        // After the click the text flips: what is offered is what the next click does.
        setVisibleApps(!notifAllChecked());
    });
    connect(notifCheck, &QCheckBox::toggled, notifAppsBox, &QWidget::setEnabled);
    root->addWidget(notifAppsBox);
    connect(notifCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (loading) return;
        config->setDeviceSetting(id, "notifications", on ? QVariant() : QVariant(false));
        changed("notifications");
    });
    connect(callsCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (loading) return;
        config->setDeviceSetting(id, "calls", on ? QVariant() : QVariant(false));
        changed("calls");
    });
    root->addStretch(1);
    return page;
}

QWidget *DeviceSettingsPanel::buildHomePage()
{
    auto *page = new QWidget;
    auto *root = pageLayout(page);
    // The Home (launchpad) settings live here as content; the Launchpad also opens them in its own dialog.
    auto *box = new QGroupBox(tr("Home", "cc.group.home"), page);
    auto *layout = new QVBoxLayout(box);
    homePanel = new LaunchpadSettingsPanel(QString(), box);
    homePanel->setAutoApply(true);
    layout->addWidget(homePanel);
    connect(homePanel, &LaunchpadSettingsPanel::settingsApplied, this,
            [this](const QString &deviceId) { emit homeSettingsApplied(deviceId); });
    connect(homePanel, &LaunchpadSettingsPanel::homeLauncherRequested, this,
            [this](const QString &deviceId) { emit homeLauncherRequested(deviceId); });
    root->addWidget(box);
    root->addStretch(1);
    return page;
}

QWidget *DeviceSettingsPanel::buildAdvancedPage()
{
    auto *page = new QWidget;
    auto *root = pageLayout(page);
    auto *conn = new QGroupBox(tr("Connection", "cc.group.connection"), page);
    auto *cl = new QVBoxLayout(conn);
    reconnectCheck = new QCheckBox(tr("Reconnect automatically when the connection drops", "cc.set.autoreconnect"), conn);
    reconnectNow = new QPushButton(tr("Reconnect", "cc.act.reconnect"), conn);
    cl->addWidget(reconnectCheck);
    cl->addWidget(reconnectNow, 0, Qt::AlignLeft);
    connect(reconnectCheck, &QCheckBox::toggled, this, [this](bool on) {
        if (loading) return;
        config->setDeviceSetting(id, "autoReconnect", on ? QVariant() : QVariant(false));
        changed("autoReconnect");
    });
    connect(reconnectNow, &QPushButton::clicked, this, [this] { emit reconnectRequested(id); });
    root->addWidget(conn);

    auto *reset = new QGroupBox(tr("Reset", "cc.set.reset.title"), page);
    auto *rl = new QVBoxLayout(reset);
    resetButton = new QPushButton(tr("Reset this device's settings...", "cc.set.reset"), reset);
    rl->addWidget(resetButton, 0, Qt::AlignLeft);
    rl->addWidget(hint(tr("Removes the sizes, video, sound and alert choices of this device. Name, icon and pairing stay.", "cc.set.reset.hint"), reset));
    connect(resetButton, &QPushButton::clicked, this, &DeviceSettingsPanel::resetDevice);
    root->addWidget(reset);

    auto *danger = new QGroupBox(tr("Forget", "cc.set.forget.title"), page);
    auto *dl = new QVBoxLayout(danger);
    forgetButton = new QPushButton(tr("Forget device...", "cc.act.forget"), danger);
    dl->addWidget(forgetButton, 0, Qt::AlignLeft);
    connect(forgetButton, &QPushButton::clicked, this, [this] { emit forgetClicked(id); });
    root->addWidget(danger);
    root->addStretch(1);
    return page;
}

QWidget *DeviceSettingsPanel::buildDevicePage()
{
    auto *page = new QWidget;
    auto *root = pageLayout(page);
    root->addWidget(generalHolder);
    root->addWidget(buildAdvancedPage());
    root->addStretch(1);
    return page;
}

void DeviceSettingsPanel::bindOverrideCombo(QComboBox *combo, const QString &name)
{
    connect(combo, QOverload<int>::of(&QComboBox::activated), this, [this, combo, name](int) {
        if (loading || id.isEmpty())
            return;
        const QString value = combo->currentData().toString();
        if (name == "flexDisplay")
            config->setDeviceSetting(id, name, value.isEmpty() ? QVariant() : QVariant(value == "true"));
        else
            config->setDeviceSetting(id, name, value.isEmpty() ? QVariant() : QVariant(value));
        changed(name);
    });
}

// ---------------------------------------------------------------- values

void DeviceSettingsPanel::setCombo(QComboBox *combo, const QString &value)
{
    const int index = combo->findData(value);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}

void DeviceSettingsPanel::setDevice(const QString &deviceId, bool connected)
{
    Q_UNUSED(connected)
    const bool sameDevice = deviceId == id;
    id = deviceId;
    for (int i = 1; i < count(); ++i)
        widget(i)->setEnabled(!id.isEmpty());
    // The window refreshes the panel on every state change: for the same phone only the app list
    // (it may have arrived) and the Home summary change. A full reload would rebuild the lists
    // and overwrite half-typed values while the user is working on them.
    if (sameDevice && !id.isEmpty()) {
        refreshNotifApps();
        refreshHome();
        return;
    }
    reload();
}

void DeviceSettingsPanel::reload()
{
    loading = true;
    sizeError->hide();
    for (SizeRow &row : rows) {
        const QString stored = id.isEmpty() ? QString() : config->ownScreenSize(id, row.pkgKey);
        row.custom->setChecked(!stored.isEmpty());
        row.size->setText(stored);
        row.size->setEnabled(!stored.isEmpty());
        row.dpi->setValue(id.isEmpty() ? 0 : config->displayDpi(id, row.dpiName));
        row.size->setStyleSheet(QString());
    }
    auto raw = [this](const QString &name) { return id.isEmpty() ? QVariant() : config->deviceSetting(id, name); };
    setCombo(renderCombo, raw("renderMode").toString());
    setCombo(codecCombo, raw("videoCodec").toString());
    const QVariant flex = raw("flexDisplay");
    setCombo(flexCombo, flex.isValid() ? (flex.toBool() ? "true" : "false") : QString());
    setCombo(audioCombo, raw("audio").toString());
    setCombo(coherenceCombo, raw("coherence").toString());
    coherenceHint->setText(config->coherenceMode
                               ? tr("Global setting: each phone app opens in its own window.", "cc.set.coherence.global_on")
                               : tr("Global setting: apps open on the mirrored phone screen.", "cc.set.coherence.global_off"));
    setCombo(otpCombo, raw("otpAutoCopy").toString());
    setCombo(desktopCombo, config->desktopMode(id));
    audioHint->setText((id.isEmpty() ? config->coherenceMode : config->coherenceEnabled(id))
                           ? tr("Global setting: the app windows are silent.", "cc.set.audio.global_off")
                           : tr("Global setting: the app windows play sound.", "cc.set.audio.global_on"));
    notifCheck->setChecked(id.isEmpty() || config->notificationsEnabled(id));
    notifAppsBox->setEnabled(notifCheck->isChecked());
    callsCheck->setChecked(id.isEmpty() || config->callsEnabled(id));
    reconnectCheck->setChecked(id.isEmpty() || config->autoReconnect(id));
    loading = false;
    refreshNotifApps();
    refreshAppSizes();
    refreshHome();
}

void DeviceSettingsPanel::changed(const QString &name)
{
    emit settingChanged(id, name);
}

void DeviceSettingsPanel::commitSizeRow(int index)
{
    SizeRow &row = rows[index];
    row.size->setEnabled(row.custom->isChecked());
    const QString text = row.size->text().trimmed();
    if (!row.custom->isChecked()) {
        config->removeScreenSize4Pkg(id, row.pkgKey);
        row.size->setStyleSheet(QString());
        sizeError->hide();
    } else if (text.isEmpty()) {
        row.size->setStyleSheet(QString()); // waiting for a value: nothing stored yet
    } else if (!Defs::isValidScreenSize(text)) {
        row.size->setStyleSheet(QStringLiteral("QLineEdit { border: 1px solid #d33; }"));
        sizeError->setText(tr("Enter the size as width x height, for example 1920x1080.", "cc.set.size.err"));
        sizeError->show();
        return;
    } else {
        row.size->setStyleSheet(QString());
        sizeError->hide();
        config->setScreenSize4Pkg(id, text, row.pkgKey);
    }
    const int dpi = row.dpi->value();
    config->setDeviceSetting(id, "dpi." + row.dpiName, (dpi >= 72 && dpi <= 640) ? QVariant(dpi) : QVariant());
    changed("display");
}

void DeviceSettingsPanel::refreshAppSizes()
{
    appSizes->clear();
    if (!id.isEmpty()) {
        const QMap<QString, QString> sizes = config->appScreenSizes(id);
        for (auto it = sizes.constBegin(); it != sizes.constEnd(); ++it) {
            if (isModeKey(it.key()))
                continue;
            auto *item = new QListWidgetItem(it.key() + "  ·  " + it.value(), appSizes);
            item->setData(Qt::UserRole, it.key());
        }
    }
    appRemove->setEnabled(false);
}

void DeviceSettingsPanel::addAppSize()
{
    const QString pkg = appPkg->text().trimmed();
    const QString size = appSize->text().trimmed();
    if (id.isEmpty() || !launchpad::isValidPackageId(pkg) || isModeKey(pkg) || !Defs::isValidScreenSize(size)) {
        sizeError->setText(tr("Enter a package id and a size such as 1280x720.", "cc.set.apps.err"));
        sizeError->show();
        return;
    }
    sizeError->hide();
    config->setScreenSize4Pkg(id, size, pkg);
    appPkg->clear();
    appSize->clear();
    refreshAppSizes();
    changed("display");
}

void DeviceSettingsPanel::removeAppSize()
{
    const auto selected = appSizes->selectedItems();
    if (selected.isEmpty() || id.isEmpty())
        return;
    config->removeScreenSize4Pkg(id, selected.first()->data(Qt::UserRole).toString());
    refreshAppSizes();
    changed("display");
}

void DeviceSettingsPanel::refreshHome()
{
    // Same device: nothing to reload (every change is saved at once), only the clear buttons follow
    // the pins and recents that the Launchpad changes.
    if (homePanel == nullptr)
        return;
    homePanel->setDevice(id);
    homePanel->refreshClearButtons();
}

void DeviceSettingsPanel::setHomeLauncherState(bool supported, bool exists)
{
    if (homePanel != nullptr)
        homePanel->setHomeLauncherState(supported, exists);
}

void DeviceSettingsPanel::resetDevice()
{
    if (id.isEmpty())
        return;
    QMessageBox box(QMessageBox::Question, tr("Reset this device's settings", "cc.set.reset.title2"),
                    tr("Sizes, video, sound and alert choices of this device go back to the global settings. "
                       "Name, icon and pairing do not change.", "cc.set.reset.body"),
                    QMessageBox::NoButton, this);
    QPushButton *yes = box.addButton(tr("Reset", "cc.icon.reset"), QMessageBox::DestructiveRole);
    QPushButton *no = box.addButton(tr("Cancel", "cc.icon.cancel"), QMessageBox::RejectRole);
    box.setDefaultButton(no);
    box.setEscapeButton(no);
    native_dialogs::exec(&box);
    if (box.clickedButton() != yes)
        return;
    config->clearDeviceSettings(id);
    config->removeScreenSize4Pkg(id, QString());
    config->removeScreenSize4Pkg(id, Defs::ActionMainScreen);
    config->removeScreenSize4Pkg(id, Defs::ActionVirtualDesktop);
    const QStringList pkgs = config->appScreenSizes(id).keys();
    for (const QString &pkg : pkgs)
        config->removeScreenSize4Pkg(id, pkg);
    reload();
    changed("reset");
}

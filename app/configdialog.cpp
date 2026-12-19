#include "configdialog.h"
#include "native_dialogs.h"
#include "qautostart.h"
#include "file_integration.h"
#include "onboarding_dialog.h"
#include "tools_manager.h"
#include "mac_effects.h"
#include "notification_skin.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QSpinBox>
#include "preferences_tabs.h"
#include <QGuiApplication>
#include <QScreen>
#include <QScrollArea>
#include <QTabWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
ConfigDialog::NotificationHooks g_notificationHooks;
std::function<void(const QString &)> g_previewHook;
std::function<void()> g_updateHook;

constexpr int kDefaultWidth = 1080;
constexpr int kDefaultHeight = 2400;

void selectData(QComboBox *combo, const QString &value)
{
    const int index = combo->findData(value);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}
}

void ConfigDialog::setNotificationHooks(NotificationHooks hooks){
    g_notificationHooks = std::move(hooks);
}

void ConfigDialog::setUpdateHook(std::function<void()> hook){
    g_updateHook = std::move(hook);
}

void ConfigDialog::setPreviewHook(std::function<void(const QString &)> hook){
    g_previewHook = std::move(hook);
}

QWidget *ConfigDialog::newPage(QVBoxLayout **layout){
    auto *page = new QWidget;
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(12, 8, 12, 8);
    outer->setSpacing(6);
    *layout = outer;
    return page;
}

QLabel *ConfigDialog::hint(const QString &text, QWidget *parent){
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setTextFormat(Qt::PlainText);
    QPalette p = label->palette();
    p.setColor(QPalette::WindowText, p.color(QPalette::PlaceholderText));
    label->setPalette(p);
    return label;
}

// Pages scroll when the screen is shorter than their content.
QWidget *ConfigDialog::scrolledPage(QWidget *content){
    auto *area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setWidget(content);
    area->viewport()->setAutoFillBackground(false);
    content->setAutoFillBackground(false);
    return area;
}

ConfigDialog::ConfigDialog(QWidget *parent) : QDialog(parent){
    // Own copy of the settings: every change stays here until OK, and Cancel drops it.
    config = new Config();
    setWindowTitle(tr("Settings", "settings.title"));
    setMinimumWidth(560);

    auto *root = new QVBoxLayout(this);
    tabs = new PreferencesTabWidget(this);
    tabs->addTab(scrolledPage(buildGeneralPage()), QStringLiteral("gearshape"), tr("General", "settings.tab.general"));
    tabs->addTab(scrolledPage(buildNotificationsPage()), QStringLiteral("bell"), tr("Notifications", "settings.tab.notifications"));
    tabs->addTab(scrolledPage(buildWindowsPage()), QStringLiteral("macwindow"), tr("Windows", "settings.tab.windows"));
    tabs->addTab(scrolledPage(buildAdvancedPage()), QStringLiteral("gearshape.2"), tr("Advanced", "settings.tab.advanced"));
    root->addWidget(tabs, 1);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &ConfigDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &ConfigDialog::reject);
    root->addWidget(buttons);

    // Tall enough for the longest page, but never taller than the screen: the rest scrolls.
    int content = 0, contentWidth = 0;
    for (int i = 0; i < tabs->count(); ++i) {
        if (auto *area = qobject_cast<QScrollArea *>(tabs->widget(i))) {
            content = qMax(content, area->widget()->sizeHint().height());
            contentWidth = qMax(contentWidth, area->widget()->sizeHint().width());
        }
    }
    const QScreen *screen = parent != nullptr && parent->screen() != nullptr ? parent->screen() : QGuiApplication::primaryScreen();
    const int available = screen != nullptr ? screen->availableGeometry().height() - 80 : 700;
    const int chrome = 130;   // tab bar, buttons and margins
    resize(qBound(560, contentWidth + 40, 900), qBound(420, content + chrome, available));
}

ConfigDialog::~ConfigDialog(){
    delete config;
}

// ----------------------------------------------------------------------------------- General

QWidget *ConfigDialog::buildGeneralPage(){
    QVBoxLayout *page = nullptr;
    QWidget *widget = newPage(&page);

    // Look of FUP's own dialogs: the system's (default) or the FUP look. Applies to dialogs opened afterwards.
    auto *look = new QGroupBox(tr("Appearance", "settings.group.appearance"), widget);
    auto *lookForm = new QFormLayout(look);
    dialogStyleCombo = new QComboBox(look);
    dialogStyleCombo->addItem(tr("System (native)", "settings.dialog_style.native"), "native");
    dialogStyleCombo->addItem(tr("FUP", "settings.dialog_style.fup"), "fup");
    selectData(dialogStyleCombo, config->uiSetting("ui/dialogStyle", "native").toString());
    dialogStyleCombo->setToolTip(tr("System: message boxes drawn by your operating system (macOS alerts, Windows task dialogs). FUP: the Qt message box. Applies the next time one opens.",
                                    "settings.dialog_style.tip"));
    lookForm->addRow(tr("Dialog style", "settings.dialog_style"), dialogStyleCombo);
    page->addWidget(look);

    // Start with the system. The entry itself (registry value, LaunchAgent or .desktop file) is the
    // source of truth; it is only written on OK.
    if (QAutostart::isSupported()) {
        auto *startup = new QGroupBox(tr("Startup", "settings.group.startup"), widget);
        auto *startupLayout = new QVBoxLayout(startup);
        autostartCheck = new QCheckBox(tr("Start FUP when I sign in to the computer", "settings.autostart"), startup);
        hiddenCheck = new QCheckBox(tr("Start hidden in the system tray", "settings.autostart.hidden"), startup);
        hiddenCheck->setToolTip(tr("FUP starts without opening its window. Open it from the tray icon (the menu bar on macOS). Needs a system tray.",
                                   "settings.autostart.hidden.tip"));
        const QAutostart autostart;
        autostartWas = autostart.isAutostart();
        hiddenWas = autostartWas && autostart.startsHidden();
        autostartCheck->setChecked(autostartWas);
        hiddenCheck->setChecked(hiddenWas);
        hiddenCheck->setEnabled(autostartWas);
        connect(autostartCheck, &QCheckBox::toggled, hiddenCheck, &QWidget::setEnabled);
        startupLayout->addWidget(autostartCheck);
        // Indented: it only matters while the option above is on.
        auto *hiddenRow = new QHBoxLayout;
        hiddenRow->setContentsMargins(24, 0, 0, 0);
        hiddenRow->addWidget(hiddenCheck);
        startupLayout->addLayout(hiddenRow);
        page->addWidget(startup);
    }

    // Install .apk / .aab files from the file manager (right-click) or the command line.
    auto *install = new QGroupBox(tr("Install apps (.apk and .aab)", "settings.group.install"), widget);
    auto *installForm = new QFormLayout(install);
    pickerModeCombo = new QComboBox(install);
    pickerModeCombo->addItem(tr("List", "settings.install.mode.list"), "list");
    pickerModeCombo->addItem(tr("Icons", "settings.install.mode.icons"), "icons");
    selectData(pickerModeCombo, config->uiSetting("install/pickerMode", "list").toString());
    installForm->addRow(tr("Phone menu", "settings.install.mode"), pickerModeCombo);
    singleDeviceCombo = new QComboBox(install);
    singleDeviceCombo->addItem(tr("Install right away", "settings.install.single.install"), "install");
    singleDeviceCombo->addItem(tr("Ask first", "settings.install.single.ask"), "ask");
    selectData(singleDeviceCombo, config->uiSetting("install/singleDevice", "install").toString());
    installForm->addRow(tr("With one phone connected", "settings.install.single"), singleDeviceCombo);
    if (FileIntegration::isSupported()) {
        fileMenuCheck = new QCheckBox(tr("Add \"Install on Android with FUP\" to the right-click menu of .apk and .aab",
                                         "settings.install.file_menu"), install);
        fileMenuCheck->setToolTip(tr("Adds an entry to the file manager's own menu (Finder, Explorer, GNOME Files, Dolphin, Nemo). Nothing needs administrator rights.",
                                     "settings.install.file_menu.tip"));
        fileMenuWas = FileIntegration().isInstalled();
        fileMenuCheck->setChecked(fileMenuWas);
        installForm->addRow(QString(), fileMenuCheck);
        // Ask the system for the entry again (it may have been switched off, or moved with the app).
        fileMenuStatus = new QLabel(install);
        fileMenuStatus->setWordWrap(true);
        fileMenuStatus->setTextFormat(Qt::PlainText);
        fileMenuRequest = new QPushButton(tr("Request the menu entry again", "settings.install.file_menu.request"), install);
        fileMenuOpen = new QPushButton(tr("Open the extension settings...", "onboarding.menu.open"), install);
        auto *menuButtons = new QHBoxLayout;
        menuButtons->addWidget(fileMenuRequest);
        menuButtons->addWidget(fileMenuOpen);
        menuButtons->addStretch(1);
        installForm->addRow(tr("Menu entry", "settings.install.file_menu.status"), fileMenuStatus);
        installForm->addRow(QString(), menuButtons);
        connect(fileMenuRequest, &QPushButton::clicked, this, [this]() {
            FileIntegration().requestMenu();
            fileMenuWas = FileIntegration().isInstalled();
            fileMenuCheck->setChecked(fileMenuWas);
            refreshFileMenuStatus();
        });
        connect(fileMenuOpen, &QPushButton::clicked, this, []() { FileIntegration::openMenuSettings(); });
        refreshFileMenuStatus();
    }
    installForm->addRow(hint(tr("With several phones, a menu asks which one to install on.", "settings.install.hint"), install));
    page->addWidget(install);

    auto *phones = new QGroupBox(tr("Phones", "settings.group.phones"), widget);
    auto *phonesLayout = new QVBoxLayout(phones);
    wifiLinkCheck = new QCheckBox(tr("Keep phones connected over Wi-Fi after USB or adb disconnects", "wifi.autolink"), phones);
    wifiLinkCheck->setToolTip(tr("When a phone connects over adb, FUP turns on the Wi-Fi link (this computer must be on the same network) and reconnects over Wi-Fi when adb is gone.",
                                 "wifi.autolink.tip"));
    wifiLinkCheck->setChecked(config->wifiAutoLink());
    phonesLayout->addWidget(wifiLinkCheck);
    page->addWidget(phones);

    // FUP's own updates: a daily silent check (a notification only when a newer version exists).
    auto *updates = new QGroupBox(tr("Updates", "settings.group.updates"), widget);
    auto *updatesLayout = new QVBoxLayout(updates);
    appUpdatesCheck = new QCheckBox(tr("Check for FUP updates automatically", "settings.app_updates"), updates);
    appUpdatesCheck->setChecked(config->uiSetting("updates/appAuto", true).toBool());
    auto *appCheckButton = new QPushButton(tr("Check for updates", "settings.app_updates.check"), updates);
    connect(appCheckButton, &QPushButton::clicked, this, []() { if (g_updateHook) g_updateHook(); });
    auto *appCheckRow = new QHBoxLayout;
    appCheckRow->addWidget(appUpdatesCheck);
    appCheckRow->addStretch(1);
    appCheckRow->addWidget(appCheckButton);
    updatesLayout->addLayout(appCheckRow);
    updatesLayout->addWidget(hint(tr("FUP checks once a day and tells you when a new version is available.", "settings.app_updates.hint"), updates));
    page->addWidget(updates);

    page->addWidget(hint(tr("Each phone can override most of these settings in the control center.", "settings.hint.per_device"), widget));
    page->addStretch(1);
    return widget;
}

// ----------------------------------------------------------------------------- Notifications

QWidget *ConfigDialog::buildNotificationsPage(){
    QVBoxLayout *page = nullptr;
    QWidget *widget = newPage(&page);

    // --- Notifications: where they show and whether they make a sound.
    auto *general = new QGroupBox(tr("Notifications", "settings.group.notifications"), widget);
    auto *generalForm = new QFormLayout(general);
    styleCombo = new QComboBox(general);
    styleCombo->addItem(tr("Popup with buttons", "ui.style.popup"), "popup");
    styleCombo->addItem(tr("System notification", "ui.style.system"), "system");
    selectData(styleCombo, config->notificationStyle());
    generalForm->addRow(tr("Notification style", "ui.style.label"), styleCombo);
    soundCheck = new QCheckBox(tr("Play a sound with notifications", "ui.sound"), general);
    soundCheck->setToolTip(tr("Applies to the popup cards and to system notifications. Silent notifications never play it.",
                              "ui.sound.tip"));
    soundCheck->setChecked(config->uiSetting("ui/notificationSound", true).toBool());
    generalForm->addRow(QString(), soundCheck);
#ifdef Q_OS_MACOS
    // macOS asks for the permission only once per app. Once it was refused the only way back is
    // its settings; the phone apps (one small notifier app each) can be reset to be asked again.
    auto *statusLabel = new QLabel(general);
    auto *askButton = new QPushButton(tr("Ask for permission", "ui.notifications.ask"), general);
    auto *openButton = new QPushButton(tr("Open macOS Notification Settings...", "ui.notifications.system_settings"), general);
    auto *resetButton = new QPushButton(tr("Reset phone app permissions...", "ui.notifications.reset"), general);
    resetButton->setToolTip(tr("Each phone app notifies through its own small app and macOS keeps the permission of each one. This removes them, so macOS asks again at the next notification of each phone app.",
                               "ui.notifications.reset.tip"));
    // One under the other: the labels are long and a single row gets cut.
    auto *permissionButtons = new QVBoxLayout;
    permissionButtons->setSpacing(6);
    for (QPushButton *button : {askButton, openButton, resetButton}) {
        auto *row = new QHBoxLayout;
        row->addWidget(button);
        row->addStretch(1);
        permissionButtons->addLayout(row);
    }
    if (g_notificationHooks.status) {
        generalForm->addRow(tr("Permission", "ui.notifications.status"), statusLabel);
        generalForm->addRow(QString(), permissionButtons);
    } else {
        askButton->hide();
        resetButton->hide();
        generalForm->addRow(QString(), openButton);
    }
    connect(openButton, &QPushButton::clicked, this, []() { mac_effects::openNotificationSettings(); });
    if (g_notificationHooks.status) {
        QPointer<QLabel> label(statusLabel);
        QPointer<QPushButton> ask(askButton);
        refreshNotificationStatus = [label, ask]() {
            g_notificationHooks.status([label, ask](int state, bool sound) {
                if (label.isNull() || ask.isNull())
                    return;
                if (state == 1 && !sound)
                    label->setText(tr("Allowed, sound is off in macOS settings.", "ui.notifications.no_sound"));
                else if (state == 1)
                    label->setText(tr("Notifications are allowed.", "ui.notifications.allowed"));
                else if (state == 0)
                    label->setText(tr("Not asked yet.", "ui.notifications.not_asked"));
                else
                    label->setText(tr("Turned off. Turn them on in macOS settings.", "ui.notifications.denied"));
                ask->setVisible(state == 0);
            });
        };
        connect(askButton, &QPushButton::clicked, this, [this]() {
            if (!g_notificationHooks.request)
                return;
            g_notificationHooks.request([this](bool) {
                if (refreshNotificationStatus)
                    refreshNotificationStatus();
            });
        });
        connect(resetButton, &QPushButton::clicked, this, [this]() {
            if (!g_notificationHooks.resetApps)
                return;
            QMessageBox box(QMessageBox::Question, tr("Reset phone app permissions", "ui.notifications.reset.title"),
                            tr("Reset the notification permissions of the phone apps?", "ui.notifications.reset.text"),
                            QMessageBox::Yes | QMessageBox::Cancel, this);
            box.setInformativeText(tr("macOS will ask again, once per app, the next time that phone app notifies.",
                                      "ui.notifications.reset.info"));
            box.setDefaultButton(QMessageBox::Cancel);
            native_dialogs::exec(&box);
            if (box.clickedButton() != nullptr && box.standardButton(box.clickedButton()) == QMessageBox::Yes)
                g_notificationHooks.resetApps();
        });
        refreshNotificationStatus();
    }
#endif
    page->addWidget(general);

    // --- Popup cards: only used by the "Popup with buttons" style.
    auto *popups = new QGroupBox(tr("Popup cards", "settings.group.popups"), widget);
    auto *popupForm = new QFormLayout(popups);
    // "Automatic" follows this system; the rest imitate each system's own notification. The list
    // comes from notification_skin.cpp, so a new skin shows up here by itself.
    skinCombo = new QComboBox(popups);
    skinCombo->addItem(tr("Automatic (this system)", "ui.skin.auto"), "auto");
    for (const notification_skin::Skin &skin : notification_skin::all())
        skinCombo->addItem(QCoreApplication::translate("NotificationSkin", skin.name), skin.id);
    selectData(skinCombo, config->uiSetting("ui/notificationSkin", "auto").toString());
    auto *previewButton = new QPushButton(tr("Preview", "ui.skin.preview"), popups);
    connect(previewButton, &QPushButton::clicked, this, [this]() {
        if (g_previewHook)
            g_previewHook(skinCombo->currentData().toString());
    });
    auto *skinRow = new QHBoxLayout;
    skinRow->addWidget(skinCombo, 1);
    skinRow->addWidget(previewButton);
    popupForm->addRow(tr("Popup appearance", "ui.skin.label"), skinRow);
    cornerCombo = new QComboBox(popups);
    cornerCombo->addItem(tr("Automatic", "ui.corner.auto"), "auto");
    cornerCombo->addItem(tr("Top center", "ui.corner.top_center"), "topCenter");
    cornerCombo->addItem(tr("Top right", "ui.corner.top_right"), "topRight");
    cornerCombo->addItem(tr("Bottom right", "ui.corner.bottom_right"), "bottomRight");
    cornerCombo->addItem(tr("Top left", "ui.corner.top_left"), "topLeft");
    cornerCombo->addItem(tr("Bottom left", "ui.corner.bottom_left"), "bottomLeft");
    selectData(cornerCombo, config->uiSetting("ui/popupCorner", "auto").toString());
    popupForm->addRow(tr("Popup position", "ui.corner.label"), cornerCombo);
    motionCombo = new QComboBox(popups);
    motionCombo->addItem(tr("Automatic", "ui.motion.auto"), "auto");
    motionCombo->addItem(tr("On", "ui.motion.on"), "on");
    motionCombo->addItem(tr("Off", "ui.motion.off"), "off");
    selectData(motionCombo, config->uiSetting("ui/reducedMotion", "auto").toString());
    popupForm->addRow(tr("Reduce motion", "ui.reduced_motion"), motionCombo);
    popupForm->addRow(hint(tr("Appearance, position and motion apply to the popup style.", "settings.popups.hint"), popups));
    page->addWidget(popups);

    // --- One-time codes.
    auto *codes = new QGroupBox(tr("One-time codes", "settings.group.codes"), widget);
    auto *codesLayout = new QVBoxLayout(codes);
    otpCheck = new QCheckBox(tr("Automatically copy OTP codes", "otp.auto_copy"), codes);
    otpCheck->setToolTip(tr("When a notification contains a one-time code, copy only the code to the clipboard.",
                            "otp.auto_copy.tip"));
    otpCheck->setChecked(config->otpAutoCopy());
    otpRulesCheck = new QCheckBox(tr("Update OTP detection rules online", "otp.rules_online"), codes);
    otpRulesCheck->setToolTip(tr("Downloads the newest OTP detection rules from the FUP releases on GitHub (a plain download; nothing about you is sent). The rules built into this version are used otherwise.",
                                 "otp.rules_online.tip"));
    otpRulesCheck->setChecked(config->uiSetting("otp/remoteRules", true).toBool());
    codesLayout->addWidget(otpCheck);
    codesLayout->addWidget(otpRulesCheck);
    page->addWidget(codes);

    // --- Calls.
    auto *calls = new QGroupBox(tr("Calls", "settings.group.calls"), widget);
    auto *callsLayout = new QVBoxLayout(calls);
    listenCheck = new QCheckBox(tr("Listen (experimental)", "call.listen"), calls);
    listenCheck->setToolTip(tr("Plays the call audio from the phone on this computer. You can hear the call, but the other person cannot hear you. It may stay silent on some phones.",
                               "call.listen.tooltip"));
    listenCheck->setChecked(config->uiSetting("calls/listenExperimental", true).toBool());
    callsLayout->addWidget(listenCheck);
    page->addWidget(calls);

    page->addStretch(1);
    return widget;
}

// ---------------------------------------------------------------------------------- Windows

QWidget *ConfigDialog::buildWindowsPage(){
    QVBoxLayout *page = nullptr;
    QWidget *widget = newPage(&page);

    auto *apps = new QGroupBox(tr("Phone apps", "settings.group.windows"), widget);
    auto *form = new QFormLayout(apps);
    coherenceCheck = new QCheckBox(tr("Coherence mode", "settings.coherence"), apps);
    coherenceCheck->setToolTip(tr("Each phone app opens in its own window, on its own virtual display, instead of on the mirrored phone screen.",
                                  "settings.coherence.tip"));
    coherenceCheck->setChecked(config->coherenceMode);
    form->addRow(QString(), coherenceCheck);

    renderCombo = new QComboBox(apps);
    renderCombo->addItem(tr("Scale to the window", "device.render.scale"), "scale");
    renderCombo->addItem(tr("Center, real size", "device.render.center"), "center");
    renderCombo->addItem(tr("Force a large resolution", "device.render.force"), "force");
    renderCombo->setToolTip(tr("Scale: the picture is stretched to the window. Center: real size, with "
                               "borders if the window is bigger. Force: large resolution, experimental.",
                               "device.render.tip"));
    selectData(renderCombo, config->renderMode());
    form->addRow(tr("Video in windows", "device.render"), renderCombo);
    connect(renderCombo, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        if (renderCombo->currentData().toString() != QLatin1String("force"))
            return;
        QMessageBox warn(QMessageBox::Warning, tr("Force a large resolution", "device.render.force"),
                         tr("The phone will encode the video with its software encoder, which accepts "
                            "resolutions above what the hardware encoder allows. This can be unstable: "
                            "high CPU use and heat on the phone, more battery drain, more delay or "
                            "dropped frames, and some phones reject it and the window will not open.\n\n"
                            "Use it only if you need a sharper picture in big windows.",
                            "device.render.force.warn"),
                         QMessageBox::Yes | QMessageBox::Cancel, this);
        warn.setDefaultButton(QMessageBox::Cancel);
        warn.button(QMessageBox::Yes)->setText(tr("Enable", "device.render.enable"));
        native_dialogs::exec(&warn);
        if (warn.clickedButton() == nullptr || warn.standardButton(warn.clickedButton()) != QMessageBox::Yes)
            selectData(renderCombo, config->renderMode());
    });
    page->addWidget(apps);

    // Default size of the windows: only when the switch is on (stored with a leading "!" when off).
    sizeBox = new QGroupBox(tr("Custom default window size", "settings.size"), widget);
    sizeBox->setCheckable(true);
    auto *sizeLayout = new QHBoxLayout(sizeBox);
    widthEdit = new QSpinBox(sizeBox);
    heightEdit = new QSpinBox(sizeBox);
    for (QSpinBox *spin : {widthEdit, heightEdit}) {
        spin->setRange(0, 99999);
        spin->setSuffix(tr(" px", "settings.size.px"));
        spin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        spin->setMinimumWidth(100);
    }
    widthEdit->setValue(kDefaultWidth);
    heightEdit->setValue(kDefaultHeight);
    sizeLayout->addWidget(new QLabel(tr("Width", "settings.size.width"), sizeBox));
    sizeLayout->addWidget(widthEdit);
    sizeLayout->addWidget(new QLabel(QStringLiteral("×"), sizeBox));
    sizeLayout->addWidget(new QLabel(tr("Height", "settings.size.height"), sizeBox));
    sizeLayout->addWidget(heightEdit);
    sizeLayout->addStretch(1);
    const QString stored = config->customScreenSize(false);
    sizeBox->setChecked(!stored.isEmpty() && !stored.startsWith(QLatin1Char('!')));
    if (!stored.isEmpty()) {
        QString text = stored;
        const QStringList parts = text.remove(QLatin1Char('!')).split(QLatin1Char('x'));
        if (parts.size() == 2) {
            widthEdit->setValue(parts.first().toInt());
            heightEdit->setValue(parts.last().toInt());
        }
    }
    page->addWidget(sizeBox);

    page->addWidget(hint(tr("Each phone can override these in the control center.", "settings.hint.per_device_short"), widget));
    page->addStretch(1);
    return widget;
}

// -------------------------------------------------------------------------------- Advanced

ConfigDialog::PathRow ConfigDialog::buildPathRow(QWidget *parent, const QString &title, const QString &dialogTitle,
                                                 const QString &value, const QString &defaultValue){
    PathRow row;
    row.original = value;
    row.defaultValue = defaultValue;
    QString text = value;
    text.remove(QLatin1Char('!'));
    row.box = new QGroupBox(title, parent);
    row.box->setCheckable(true);
    // On only for a path of the user's own; "!" in front means the switch was turned off.
    row.box->setChecked(!value.startsWith(QLatin1Char('!')) && !text.isEmpty() && text != defaultValue);
    auto *layout = new QHBoxLayout(row.box);
    row.edit = new QLineEdit(text, row.box);
    auto *browse = new QToolButton(row.box);
    browse->setText(tr("...", "settings.browse"));
    browse->setToolTip(tr("Choose a file", "settings.browse.tip"));
    layout->addWidget(row.edit, 1);
    layout->addWidget(browse);
    QGroupBox *box = row.box;
    QLineEdit *edit = row.edit;
    connect(browse, &QToolButton::clicked, this, [this, box, edit, dialogTitle]() {
        const QString file = QFileDialog::getOpenFileName(this, dialogTitle, edit->text());
        if (file.isEmpty())
            return;
        edit->setText(file);
        box->setChecked(true);   // choosing a file means using it
    });
    return row;
}

QString ConfigDialog::storedPath(const PathRow &row){
    QString originalText = row.original;
    originalText.remove(QLatin1Char('!'));
    const QString text = row.edit->text().trimmed();
    const bool checked = row.box->isChecked();
    const bool originalChecked = !row.original.startsWith(QLatin1Char('!')) && !originalText.isEmpty()
                                 && originalText != row.defaultValue;
    if (text == originalText && checked == originalChecked)
        return row.original;   // untouched: keep exactly what was stored
    if (text.isEmpty())
        return row.defaultValue;
    return checked ? text : QStringLiteral("!") + text;
}

QWidget *ConfigDialog::buildAdvancedPage(){
    QVBoxLayout *page = nullptr;
    QWidget *widget = newPage(&page);
    page->addWidget(hint(tr("FUP manages adb and scrcpy by itself. Turn a path on only to use your own copy.",
                            "settings.advanced.hint"), widget));

    auto *tools = new QGroupBox(tr("Tools", "settings.group.tools"), widget);
    auto *toolsLayout = new QVBoxLayout(tools);
    // "Check tools..." opens the setup wizard on its Tools page; the automatic check is a setting.
    auto *checkButton = new QPushButton(tr("Check tools...", "settings.check_tools"), tools);
    updatesCheck = new QCheckBox(tr("Check for tool updates automatically", "tools.auto_check_settings"), tools);
    updatesCheck->setChecked(config->checkUpdates());
    auto *checkRow = new QHBoxLayout;
    checkRow->addWidget(checkButton);
    checkRow->addStretch(1);
    toolsLayout->addLayout(checkRow);
    toolsLayout->addWidget(updatesCheck);
    toolsLayout->addWidget(hint(tr("adb and scrcpy are downloaded and updated by FUP.", "settings.tools.hint"), tools));
    page->addWidget(tools);
    connect(checkButton, &QPushButton::clicked, this, [this]() {
        OnboardingDialog::runToolsCheck(this);
        // The wizard may have changed what "automatic" resolves to.
        ToolsManager::instance().invalidateCache();
    });

    adbRow = buildPathRow(widget, tr("Custom adb path", "settings.path.adb"), tr("Select adb executable", "settings.path.adb.pick"),
                          config->adbPath(false), Config::adbDefaultPath);
    scrcpyRow = buildPathRow(widget, tr("Custom scrcpy path", "settings.path.scrcpy"), tr("Select scrcpy executable", "settings.path.scrcpy.pick"),
                             config->scrcpyPath(false), Config::scrcpyDefaultPath);
    serverRow = buildPathRow(widget, tr("Custom scrcpy-server path", "settings.path.server"), tr("Select scrcpy-server executable", "settings.path.server.pick"),
                             config->scrcpyServerPath(false), Config::scrcpyServerDefaultPath);
    page->addWidget(adbRow.box);
    page->addWidget(scrcpyRow.box);
    page->addWidget(serverRow.box);
    page->addStretch(1);
    return widget;
}

// ----------------------------------------------------------------------------------- Events

void ConfigDialog::snapshotPages(const QString &dir){
    QDir().mkpath(dir);
    ConfigDialog dialog;
    dialog.resize(760, 640);
    dialog.show();
    QCoreApplication::processEvents();
    for (int i = 0; i < dialog.tabs->count(); ++i) {
        dialog.tabs->setCurrentIndex(i);
        QCoreApplication::processEvents();
        dialog.grab().save(QStringLiteral("%1/settings_%2.png").arg(dir).arg(i + 1));
    }
    dialog.hide();
}

void ConfigDialog::refreshFileMenuStatus(){
    if (fileMenuStatus == nullptr)
        return;
    switch (FileIntegration().menuState()) {
    case FileIntegration::MenuState::Enabled:
        fileMenuStatus->setText(tr("On.", "settings.install.file_menu.on"));
        fileMenuOpen->setVisible(false);
        break;
    case FileIntegration::MenuState::Disabled:
        fileMenuStatus->setText(tr("Off in the system. Turn it on in System Settings > Extensions > Finder.",
                                   "settings.install.file_menu.off"));
        fileMenuOpen->setVisible(true);
        break;
    default:
        fileMenuStatus->setText(tr("Not added.", "settings.install.file_menu.none"));
        fileMenuOpen->setVisible(false);
        break;
    }
}

void ConfigDialog::changeEvent(QEvent *event){
    QDialog::changeEvent(event);
    // Back from System Settings: the permission may have changed there.
    if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
        if (refreshNotificationStatus)
            refreshNotificationStatus();
        refreshFileMenuStatus();   // the user may have switched the entry on in System Settings
    }
}

void ConfigDialog::accept(){
    // General
    config->setUiSetting("ui/dialogStyle", dialogStyleCombo->currentData().toString());
    if (autostartCheck != nullptr) {
        const bool enable = autostartCheck->isChecked();
        const bool hidden = enable && hiddenCheck->isChecked();
        // Written again while it is on, so the entry follows the app if it was moved.
        if (enable || autostartWas) {
            if (!QAutostart().setAutostart(enable, hidden)) {
                native_dialogs::warning(this, tr("Settings", "settings.title"),
                                     tr("Could not change the start-up entry of FUP. Check that you can write to your login items.",
                                        "settings.autostart.failed"));
            }
        }
    }
    if (fileMenuCheck != nullptr) {
        const bool enable = fileMenuCheck->isChecked();
        // Written again while it is on, so the entries follow the app if it was moved.
        if (enable || fileMenuWas) {
            if (!FileIntegration().setInstalled(enable)) {
                native_dialogs::warning(this, tr("Settings", "settings.title"),
                                     tr("Could not change the right-click menu entries of your file manager.",
                                        "settings.install.file_menu.failed"));
            }
        }
    }
    config->setUiSetting("install/pickerMode", pickerModeCombo->currentData().toString());
    config->setUiSetting("install/singleDevice", singleDeviceCombo->currentData().toString());
    config->setUiSetting("wifi/autoLink", wifiLinkCheck->isChecked());
    config->setCheckUpdates(updatesCheck->isChecked());
    config->setUiSetting("updates/appAuto", appUpdatesCheck->isChecked());
    // Notifications
    config->setUiSetting("ui/notificationStyle", styleCombo->currentData().toString());
    config->setUiSetting("ui/notificationSound", soundCheck->isChecked());
    config->setUiSetting("ui/notificationSkin", skinCombo->currentData().toString());
    config->setUiSetting("ui/popupCorner", cornerCombo->currentData().toString());
    config->setUiSetting("ui/reducedMotion", motionCombo->currentData().toString());
    config->setOtpAutoCopy(otpCheck->isChecked());
    config->setUiSetting("otp/remoteRules", otpRulesCheck->isChecked());
    config->setUiSetting("calls/listenExperimental", listenCheck->isChecked());
    // Windows
    config->coherenceMode = coherenceCheck->isChecked();
    config->setRenderMode(renderCombo->currentData().toString());
    const QString size = QString::number(widthEdit->value()) + QLatin1Char('x') + QString::number(heightEdit->value());
    const QString storedSize = config->customScreenSize(false);
    if (sizeBox->isChecked())
        config->customScreenSize(size);
    else if (!storedSize.isEmpty())
        config->customScreenSize(QStringLiteral("!") + size);
    // Advanced
    config->setAdbPath(storedPath(adbRow));
    config->setScrcpyPath(storedPath(scrcpyRow));
    config->setScrcpyServerPath(storedPath(serverRow));
    config->save();
    QDialog::accept();
}

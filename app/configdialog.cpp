#include "configdialog.h"
#include "ui_configdialog.h"
#include "onboarding_dialog.h"
#include "tools_manager.h"
#include "mac_effects.h"
#include "notification_skin.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QPointer>
#include <QPushButton>
#include <QMessageBox>
#include <QLabel>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>

ConfigDialog::ConfigDialog(QWidget *parent)
    : QDialog(parent), ui(new Ui::ConfigDialog){
    this->config = new Config();
    ui->setupUi(this);
    // The .ui file carries the placeholder "Dialog".
    setWindowTitle(tr("Settings"));
    ui->adbEdit->setText(config->adbPath(false).remove("!"));
    ui->adbCheck->setChecked(config->adbPath(false) != Config::adbDefaultPath ||
                             config->adbPath(false).startsWith("!"));

    ui->scrcpyEdit->setText(config->scrcpyPath(false).remove("!"));
    ui->scrcpyCheck->setChecked(config->scrcpyPath(false) !=
                                    Config::scrcpyDefaultPath ||
                                config->scrcpyPath(false).startsWith("!"));

    ui->scrcpyServerEdit->setText(config->scrcpyServerPath(false).remove("!"));
    ui->scrcpyServerCheck->setChecked(
        config->scrcpyServerPath(false) != Config::scrcpyServerDefaultPath ||
        config->scrcpyServerPath(false).startsWith("!"));


    buildToolsSettings();
    buildPopupSettings();
    ui->coherenceCheck->setChecked(config->coherenceMode);
    auto *renderLabel = new QLabel(tr("Video in windows", "device.render"), this);
    auto *renderCombo = new QComboBox(this);
    renderCombo->addItem(tr("Scale to the window", "device.render.scale"), "scale");
    renderCombo->addItem(tr("Center, real size", "device.render.center"), "center");
    renderCombo->addItem(tr("Force a large resolution", "device.render.force"), "force");
    renderCombo->setToolTip(tr("Scale: the picture is stretched to the window. Center: real size, with "
                               "borders if the window is bigger. Force: large resolution, experimental.",
                               "device.render.tip"));
    renderCombo->setCurrentIndex(qMax(0, renderCombo->findData(config->renderMode())));
    ui->formLayout->addRow(renderLabel, renderCombo);
    connect(renderCombo, QOverload<int>::of(&QComboBox::activated), this, [this, renderCombo](int) {
        const QString mode = renderCombo->currentData().toString();
        if (mode == "force") {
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
            if (warn.exec() != QMessageBox::Yes) {
                renderCombo->setCurrentIndex(qMax(0, renderCombo->findData(config->renderMode())));
                return;
            }
        }
        config->setRenderMode(mode);
    });
    bool a = !config->customScreenSize(false).isEmpty();
    bool b = !config->customScreenSize(false).startsWith("!");
    ui->customScreenSizeCheck->setChecked(a && b);
    if(!config->customScreenSize(false).isEmpty()){
        QStringList l = config->customScreenSize(false).remove("!").split("x");
        ui->widthEdit->setValue(l.first().toInt());
        ui->heightEdit->setValue(l.last().toInt());
    }
}

ConfigDialog::~ConfigDialog()
{
    delete ui;
}

void ConfigDialog::setCoherenceMode(bool v){
    config->coherenceMode = v;
}

namespace {
ConfigDialog::NotificationHooks g_notificationHooks;
}

void ConfigDialog::setNotificationHooks(NotificationHooks hooks){
    g_notificationHooks = std::move(hooks);
}

namespace {
std::function<void(const QString &)> g_previewHook;
}

void ConfigDialog::setPreviewHook(std::function<void(const QString &)> hook){
    g_previewHook = std::move(hook);
}

void ConfigDialog::changeEvent(QEvent *event){
    QDialog::changeEvent(event);
    // Back from System Settings: the permission may have changed there.
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && refreshNotificationStatus)
        refreshNotificationStatus();
}

void ConfigDialog::buildPopupSettings(){
    auto *form = new QWidget(this);
    auto *layout = new QFormLayout(form);
    layout->setContentsMargins(6, 0, 6, 0);

    styleCombo = new QComboBox(form);
    styleCombo->addItem(tr("Popup with buttons", "ui.style.popup"), "popup");
    styleCombo->addItem(tr("System notification", "ui.style.system"), "system");
    // The look of the popup card: "Automatic" follows this system; the rest imitate each system's
    // own notification. The list comes from notification_skin.cpp, so a new skin shows up here.
    skinCombo = new QComboBox(form);
    skinCombo->addItem(tr("Automatic (this system)", "ui.skin.auto"), "auto");
    for (const notification_skin::Skin &skin : notification_skin::all())
        skinCombo->addItem(QCoreApplication::translate("NotificationSkin", skin.name), skin.id);
    auto *previewButton = new QPushButton(tr("Preview", "ui.skin.preview"), form);
    connect(previewButton, &QPushButton::clicked, this, [this]() {
        if (g_previewHook)
            g_previewHook(skinCombo->currentData().toString());
    });
    cornerCombo = new QComboBox(form);
    cornerCombo->addItem(tr("Automatic", "ui.corner.auto"), "auto");
    cornerCombo->addItem(tr("Top center", "ui.corner.top_center"), "topCenter");
    cornerCombo->addItem(tr("Top right", "ui.corner.top_right"), "topRight");
    cornerCombo->addItem(tr("Bottom right", "ui.corner.bottom_right"), "bottomRight");
    cornerCombo->addItem(tr("Top left", "ui.corner.top_left"), "topLeft");
    cornerCombo->addItem(tr("Bottom left", "ui.corner.bottom_left"), "bottomLeft");
    motionCombo = new QComboBox(form);
    motionCombo->addItem(tr("Automatic", "ui.motion.auto"), "auto");
    motionCombo->addItem(tr("On", "ui.motion.on"), "on");
    motionCombo->addItem(tr("Off", "ui.motion.off"), "off");
    listenCheck = new QCheckBox(tr("Listen (experimental)", "call.listen"), form);
    listenCheck->setToolTip(tr("Plays the call audio from the phone on this computer. You can hear the call, but the other person cannot hear you. It may stay silent on some phones.",
                               "call.listen.tooltip"));

    layout->addRow(tr("Notification style", "ui.style.label"), styleCombo);
#ifdef Q_OS_MACOS
    auto *notificationSettingsButton = new QPushButton(
        tr("Open macOS Notification Settings...", "ui.notifications.system_settings"), form);
    connect(notificationSettingsButton, &QPushButton::clicked, this, []() {
        mac_effects::openNotificationSettings();
    });
    layout->addRow(QString(), notificationSettingsButton);
    if (g_notificationHooks.status) {
        // Permission recovery: macOS asks only once per app. Once it was refused, the only way back
        // is its settings; the phone apps (one small notifier app each) can be reset to be asked again.
        auto *statusLabel = new QLabel(form);
        auto *askButton = new QPushButton(tr("Ask for permission", "ui.notifications.ask"), form);
        auto *resetButton = new QPushButton(tr("Reset phone app permissions...", "ui.notifications.reset"), form);
        resetButton->setToolTip(tr("Each phone app notifies through its own small app and macOS keeps the permission of each one. This removes them, so macOS asks again at the next notification of each phone app.",
                                   "ui.notifications.reset.tip"));
        layout->addRow(tr("Permission", "ui.notifications.status"), statusLabel);
        layout->addRow(QString(), askButton);
        layout->addRow(QString(), resetButton);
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
                    label->setText(tr("Turned off. Turn them on in macOS settings.",
                                      "ui.notifications.denied"));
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
            if (box.exec() == QMessageBox::Yes)
                g_notificationHooks.resetApps();
        });
        refreshNotificationStatus();
    }
#endif
    auto *skinRow = new QWidget(form);
    auto *skinLayout = new QHBoxLayout(skinRow);
    skinLayout->setContentsMargins(0, 0, 0, 0);
    skinLayout->addWidget(skinCombo, 1);
    skinLayout->addWidget(previewButton);
    layout->addRow(tr("Popup appearance", "ui.skin.label"), skinRow);
    layout->addRow(tr("Popup position", "ui.corner.label"), cornerCombo);
    layout->addRow(tr("Reduce motion", "ui.reduced_motion"), motionCombo);
    otpCheck = new QCheckBox(tr("Automatically copy OTP codes", "otp.auto_copy"), form);
    otpCheck->setToolTip(tr("When a notification contains a one-time code, copy only the code to the clipboard.",
                            "otp.auto_copy.tip"));
    soundCheck = new QCheckBox(tr("Play a sound with notifications", "ui.sound"), form);
    soundCheck->setToolTip(tr("Applies to the popup cards and to system notifications. Silent notifications never play it.",
                              "ui.sound.tip"));
    layout->addRow(QString(), soundCheck);
    layout->addRow(QString(), listenCheck);
    layout->addRow(QString(), otpCheck);
    otpRulesCheck = new QCheckBox(tr("Update OTP detection rules online", "otp.rules_online"), form);
    otpRulesCheck->setToolTip(tr("Downloads the newest OTP detection rules from the FUP releases on GitHub (a plain download; nothing about you is sent). The rules built into this version are used otherwise.",
                                 "otp.rules_online.tip"));
    layout->addRow(QString(), otpRulesCheck);
    wifiLinkCheck = new QCheckBox(tr("Keep phones connected over Wi-Fi after USB or adb disconnects", "wifi.autolink"), form);
    wifiLinkCheck->setToolTip(tr("When a phone connects over adb, FUP turns on the Wi-Fi link (this computer must be on the same network) and reconnects over Wi-Fi when adb is gone.",
                                 "wifi.autolink.tip"));
    layout->addRow(QString(), wifiLinkCheck);

    auto select = [](QComboBox *combo, const QString &value) {
        const int index = combo->findData(value);
        combo->setCurrentIndex(index >= 0 ? index : 0);
    };
    select(styleCombo, config->notificationStyle());
    select(skinCombo, config->uiSetting("ui/notificationSkin", "auto").toString());
    select(cornerCombo, config->uiSetting("ui/popupCorner", "auto").toString());
    soundCheck->setChecked(config->uiSetting("ui/notificationSound", true).toBool());
    select(motionCombo, config->uiSetting("ui/reducedMotion", "auto").toString());
    listenCheck->setChecked(config->uiSetting("calls/listenExperimental", true).toBool());
    otpCheck->setChecked(config->otpAutoCopy());
    otpRulesCheck->setChecked(config->uiSetting("otp/remoteRules", true).toBool());
    wifiLinkCheck->setChecked(config->wifiAutoLink());

    ui->gridLayout->removeWidget(ui->buttonBox);
    ui->gridLayout->addWidget(form, 1, 0, 1, 1);
    ui->gridLayout->addWidget(ui->buttonBox, 2, 0, 1, 1);
}

void ConfigDialog::buildToolsSettings(){
    // "Check tools..." opens the setup wizard on its Tools page; the automatic check is a setting.
    auto *box = new QWidget(this);
    auto *layout = new QHBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *checkButton = new QPushButton(tr("Check tools...", "settings.check_tools"), box);
    updatesCheck = new QCheckBox(tr("Check for tool updates automatically", "tools.auto_check_settings"), box);
    updatesCheck->setChecked(config->checkUpdates());
    layout->addWidget(checkButton);
    layout->addWidget(updatesCheck, 1);
    ui->gridLayout_2->addWidget(box, 4, 0);
    connect(checkButton, &QPushButton::clicked, this, [this]() {
        OnboardingDialog::runToolsCheck(this);
        // The wizard may have changed what "automatic" resolves to.
        ToolsManager::instance().invalidateCache();
    });
}

void ConfigDialog::accept(){
    config->setCheckUpdates(updatesCheck->isChecked());
    config->setUiSetting("ui/notificationStyle", styleCombo->currentData().toString());
    config->setUiSetting("ui/notificationSkin", skinCombo->currentData().toString());
    config->setUiSetting("ui/popupCorner", cornerCombo->currentData().toString());
    config->setUiSetting("ui/notificationSound", soundCheck->isChecked());
    config->setUiSetting("ui/reducedMotion", motionCombo->currentData().toString());
    config->setUiSetting("calls/listenExperimental", listenCheck->isChecked());
    config->setOtpAutoCopy(otpCheck->isChecked());
    config->setUiSetting("otp/remoteRules", otpRulesCheck->isChecked());
    config->setUiSetting("wifi/autoLink", wifiLinkCheck->isChecked());
    config->save();
    QDialog::accept();
}

void ConfigDialog::editAdbPath(){
    QString v = QFileDialog::getOpenFileName(this, tr("Select adb executable"),
                                 config->adbPath(false));
    if(!v.isEmpty()){
        QString a = ui->adbCheck->isChecked() ? "" : "!";
        config->setAdbPath(a+v);
        ui->adbEdit->setText(v);
    }
}

void ConfigDialog::editScrcpyPath(){
    QString v = QFileDialog::getOpenFileName(this, tr("Select scrcpy executable"),
                                             config->scrcpyPath(false));
    if(!v.isEmpty()){
        QString a = ui->scrcpyCheck->isChecked() ? "" : "!";
        config->setScrcpyPath(a+v);
        ui->scrcpyEdit->setText(v);
    }
}

void ConfigDialog::editScrcpyServerPath(){

    QString v = QFileDialog::getOpenFileName(this, tr("Select scrcpy-server executable"),
                                             config->scrcpyServerPath(false));
    if(!v.isEmpty()){
        QString a = ui->scrcpyServerCheck->isChecked() ? "" : "!";
        config->setScrcpyServerPath(a+v);
        ui->scrcpyServerEdit->setText(v);
    }
}

void ConfigDialog::toggleCustomAdbPath(bool v){
    if(!v){
        config->setAdbPath("!"+config->adbPath(false));
    }else{
        config->setAdbPath(config->adbPath(false).remove("!"));
    }
}

void ConfigDialog::toggleCustomScrcpyPath(bool v){
    if(!v){
        config->setScrcpyPath("!"+config->scrcpyPath(false));
    }else{
        config->setScrcpyPath(config->scrcpyPath(false).remove("!"));
    }
}

void ConfigDialog::toggleCustomScrcpyServerPath(bool v){
    if(!v){
        config->setScrcpyServerPath("!"+config->scrcpyServerPath(false));
    }else{
        config->setScrcpyServerPath(config->scrcpyServerPath(false).remove("!"));
    }
}

void ConfigDialog::setAdbPath(QString v){
    config->setAdbPath(v);
}

void ConfigDialog::setScrcpyPath(QString v){
    config->setScrcpyPath(v);
}

void ConfigDialog::setScrcpyServerPath(QString v){
    config->setScrcpyServerPath(v);
}

void ConfigDialog::on_customScreenSizeCheck_toggled(bool checked) {
    config->customScreenSize(checked ? config->customScreenSize(false).remove("!")
                                     : ("!" + config->customScreenSize(false)));
}

void ConfigDialog::on_widthEdit_valueChanged(int) {
    config->customScreenSize(QString().setNum(ui->widthEdit->value()) + "x" +
                             QString().setNum(ui->heightEdit->value()));
}

void ConfigDialog::on_heightEdit_valueChanged(int) {
    config->customScreenSize(QString().setNum(ui->widthEdit->value()) + "x" +
                             QString().setNum(ui->heightEdit->value()));
}

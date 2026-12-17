#include "configdialog.h"
#include "ui_configdialog.h"

#include <QCheckBox>
#include <QPushButton>
#include <QMessageBox>
#include <QLabel>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>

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

void ConfigDialog::buildPopupSettings(){
    auto *form = new QWidget(this);
    auto *layout = new QFormLayout(form);
    layout->setContentsMargins(6, 0, 6, 0);

    styleCombo = new QComboBox(form);
    styleCombo->addItem(tr("Popup with buttons", "ui.style.popup"), "popup");
    styleCombo->addItem(tr("System notification", "ui.style.system"), "system");
    cornerCombo = new QComboBox(form);
    cornerCombo->addItem(tr("Automatic", "ui.corner.auto"), "auto");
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
    layout->addRow(tr("Popup position", "ui.corner.label"), cornerCombo);
    layout->addRow(tr("Reduce motion", "ui.reduced_motion"), motionCombo);
    layout->addRow(QString(), listenCheck);

    auto select = [](QComboBox *combo, const QString &value) {
        const int index = combo->findData(value);
        combo->setCurrentIndex(index >= 0 ? index : 0);
    };
    select(styleCombo, config->uiSetting("ui/notificationStyle", "popup").toString());
    select(cornerCombo, config->uiSetting("ui/popupCorner", "auto").toString());
    select(motionCombo, config->uiSetting("ui/reducedMotion", "auto").toString());
    listenCheck->setChecked(config->uiSetting("calls/listenExperimental", false).toBool());

    ui->gridLayout->removeWidget(ui->buttonBox);
    ui->gridLayout->addWidget(form, 1, 0, 1, 1);
    ui->gridLayout->addWidget(ui->buttonBox, 2, 0, 1, 1);
}

void ConfigDialog::accept(){
    config->setUiSetting("ui/notificationStyle", styleCombo->currentData().toString());
    config->setUiSetting("ui/popupCorner", cornerCombo->currentData().toString());
    config->setUiSetting("ui/reducedMotion", motionCombo->currentData().toString());
    config->setUiSetting("calls/listenExperimental", listenCheck->isChecked());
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

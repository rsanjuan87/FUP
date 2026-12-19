#include "app_settings_dialog.h"

#include "Defs.h"
#include "config.h"
#include "popup_style.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpressionValidator>
#include <QSpinBox>
#include <QVBoxLayout>

QString AppSettingsDialog::phoneScreenKey(const QString &pkgId)
{
    return QStringLiteral("phoneScreen.") + pkgId;
}

QString AppSettingsDialog::dpiMode(const QString &pkgId)
{
    return QStringLiteral("app.") + pkgId;
}

AppSettingsDialog::AppSettingsDialog(Config *configArg, const QString &deviceIdArg, const QString &pkgIdArg,
                                     const QString &label, QWidget *parent)
    : QDialog(parent), config(configArg), deviceId(deviceIdArg), pkgId(pkgIdArg)
{
    // The label comes from the phone: plain text only.
    setWindowTitle(tr("Settings of %1", "app.settings.title").arg(popup_style::sanitizePlain(label, 60)));
    setMinimumWidth(420);
    auto *root = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    const QString own = config->ownScreenSize(deviceId, pkgId);
    customSize = new QCheckBox(tr("Custom window size", "app.settings.size"), this);
    customSize->setChecked(!own.isEmpty() && !own.startsWith(QLatin1Char('!')));
    sizeEdit = new QLineEdit(own.startsWith(QLatin1Char('!')) ? own.mid(1) : own, this);
    sizeEdit->setPlaceholderText(QStringLiteral("1280x720"));
    static const QRegularExpression pattern(QStringLiteral("\\d{0,5}x?\\d{0,5}"));
    sizeEdit->setValidator(new QRegularExpressionValidator(pattern, sizeEdit));
    sizeEdit->setEnabled(customSize->isChecked());
    connect(customSize, &QCheckBox::toggled, sizeEdit, &QWidget::setEnabled);
    form->addRow(customSize, sizeEdit);

    dpiSpin = new QSpinBox(this);
    dpiSpin->setRange(0, 640);
    dpiSpin->setSpecialValueText(tr("Auto", "cc.set.dpi.auto"));
    dpiSpin->setValue(config->displayDpi(deviceId, dpiMode(pkgId)));
    form->addRow(tr("Density (DPI)", "app.settings.dpi"), dpiSpin);

    phoneScreen = new QCheckBox(tr("Open on the mirrored phone screen instead of its own window", "app.settings.phone_screen"), this);
    phoneScreen->setChecked(config->deviceSetting(deviceId, phoneScreenKey(pkgId)).toBool());
    form->addRow(QString(), phoneScreen);
    root->addLayout(form);

    error = new QLabel(this);
    error->setWordWrap(true);
    error->hide();
    QPalette p = error->palette();
    p.setColor(QPalette::WindowText, QColor(0xD6, 0x3B, 0x3B));
    error->setPalette(p);
    root->addWidget(error);
    auto *note = new QLabel(tr("Changes apply the next time the app is opened.", "app.settings.note"), this);
    QPalette np = note->palette();
    np.setColor(QPalette::WindowText, np.color(QPalette::PlaceholderText));
    note->setPalette(np);
    root->addWidget(note);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &AppSettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &AppSettingsDialog::reject);
    root->addWidget(buttons);
}

void AppSettingsDialog::accept()
{
    const QString size = sizeEdit->text().trimmed();
    if (customSize->isChecked() && !Defs::isValidScreenSize(size)) {
        error->setText(tr("Enter the size as width x height, for example 1280x720.", "app.settings.err"));
        error->show();
        return;
    }
    if (customSize->isChecked())
        config->setScreenSize4Pkg(deviceId, size, pkgId);
    else
        config->removeScreenSize4Pkg(deviceId, pkgId);
    const int dpi = dpiSpin->value();
    config->setDeviceSetting(deviceId, QStringLiteral("dpi.") + dpiMode(pkgId),
                             (dpi >= 72 && dpi <= 640) ? QVariant(dpi) : QVariant());
    config->setDeviceSetting(deviceId, phoneScreenKey(pkgId), phoneScreen->isChecked() ? QVariant(true) : QVariant());
    QDialog::accept();
}

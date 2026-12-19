#ifndef APP_SETTINGS_DIALOG_H
#define APP_SETTINGS_DIALOG_H

#include <QDialog>

class Config;
class QCheckBox;
class QLineEdit;
class QSpinBox;
class QLabel;

/// Options of one phone app on one device: the size and density of its window and whether it opens on
/// the mirrored phone screen instead of its own window. Stored in the device settings of `Config`;
/// they apply the next time the app is opened.
class AppSettingsDialog : public QDialog
{
    Q_OBJECT
public:
    AppSettingsDialog(Config *config, const QString &deviceId, const QString &pkgId, const QString &label,
                      QWidget *parent = nullptr);

    /// Key of the "open on the phone screen" flag in the device settings.
    static QString phoneScreenKey(const QString &pkgId);
    /// Mode name of the app's density (`dpi.<mode>`).
    static QString dpiMode(const QString &pkgId);

public slots:
    void accept() override;

private:
    Config *config;
    QString deviceId;
    QString pkgId;
    QCheckBox *customSize = nullptr;
    QLineEdit *sizeEdit = nullptr;
    QSpinBox *dpiSpin = nullptr;
    QCheckBox *phoneScreen = nullptr;
    QLabel *error = nullptr;
};

#endif

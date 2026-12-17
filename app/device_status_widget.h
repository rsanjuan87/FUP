#ifndef DEVICE_STATUS_WIDGET_H
#define DEVICE_STATUS_WIDGET_H

#include <QPointer>
#include <QWidget>

class Device;
class QLabel;
class QPushButton;

/// Pairing and connection strip of the main window (icon, label, action). The same text feeds
/// the tray menu row (see trayLine()).
class DeviceStatusWidget : public QWidget
{
    Q_OBJECT
public:
    enum class Action { None, Unpair, PairAgain, Pair };

    struct Status {
        QString label;
        QString tooltip;
        QString iconPath;
        QString actionText;
        Action action = Action::None;
        bool quiet = false; ///< Paired and live: secondary text color.
    };

    explicit DeviceStatusWidget(QWidget *parent = nullptr);

    /// Pass nullptr when there is no device.
    void setDevice(Device *device);
    Device *device() const;

    static Status describe(Device *device);
    /// "<device> - <label>" for the tray menu.
    static QString trayLine(Device *device);

private:
    void refresh();
    void onAction();

    QPointer<Device> current;
    Action action = Action::None;
    QLabel *iconLabel = nullptr;
    QLabel *textLabel = nullptr;
    QPushButton *actionButton = nullptr;
};

#endif // DEVICE_STATUS_WIDGET_H

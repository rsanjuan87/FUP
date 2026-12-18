#ifndef DEVICE_PICKER_H
#define DEVICE_PICKER_H

#include <QList>
#include <QPixmap>
#include <QPoint>
#include <QString>
#include <functional>

class QWidget;

/// A small popup that lets the user choose one of the connected phones (for instance to install an
/// .apk on). Two looks, chosen in Settings: a plain menu (list) or a grid of device icons.
/// Everything shown is plain text.
namespace device_picker {

enum class Mode { List, Icons };

struct Entry {
    QString id;       ///< Returned to the callback.
    QString name;     ///< Display name of the phone.
    QString detail;   ///< Second line / tooltip, for instance "USB" or "Wi-Fi".
    QPixmap icon;     ///< Device icon (any size; it is scaled).
};

/// "list" or "icons" (anything else gives the list).
Mode modeFromSetting(const QString &setting);

/// Shows the popup at `pos` (global coordinates), kept inside the screen. `title` is the heading
/// ("Install on..."). `chosen(id)` runs once when an entry is picked; nothing runs when the popup
/// is dismissed. Returns at once.
void show(QWidget *parent, const QString &title, const QList<Entry> &entries, Mode mode,
          const QPoint &pos, std::function<void(const QString &id)> chosen);

} // namespace device_picker

#endif // DEVICE_PICKER_H

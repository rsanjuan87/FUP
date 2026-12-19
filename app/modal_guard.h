#ifndef MODAL_GUARD_H
#define MODAL_GUARD_H

#include <QObject>

class QWidget;

/// Keeps modal dialogs reachable.
///
/// FUP lives in the tray: its windows are often hidden and the app is not the active one. A modal
/// dialog opened from there could appear behind another application's windows, and because it
/// blocks the rest of FUP there was no way to reach it. This guard
///  - brings every modal dialog to the front, activates the application and (macOS, Windows) keeps
///    the dialog above the other windows when it is shown;
///  - raises the open modal dialog again whenever the application is activated, the Dock icon or
///    the tray icon is clicked, or "Bring dialogs to front" is chosen in the tray menu.
class ModalGuard : public QObject
{
    Q_OBJECT
public:
    static ModalGuard &instance();
    /// Installs the filter on the application. Call once after QApplication exists.
    void install();

    /// Raises the active modal dialog (or, failing that, the visible dialog of FUP). True when
    /// there was one.
    static bool raiseModal();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    ModalGuard() = default;
    static void bringToFront(QWidget *dialog);
    bool installed = false;
};

#endif // MODAL_GUARD_H

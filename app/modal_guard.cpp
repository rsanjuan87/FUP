#include "modal_guard.h"

#include "mac_effects.h"

#include <QApplication>
#include <QDialog>
#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

ModalGuard &ModalGuard::instance()
{
    static ModalGuard guard;
    return guard;
}

void ModalGuard::install()
{
    if (installed || qApp == nullptr)
        return;
    installed = true;
    qApp->installEventFilter(this);
}

void ModalGuard::bringToFront(QWidget *dialog)
{
    if (dialog == nullptr || !dialog->isVisible())
        return;
    if (dialog->isMinimized())
        dialog->setWindowState(dialog->windowState() & ~Qt::WindowMinimized);
#ifdef Q_OS_MAC
    mac_effects::activateApplication();
    mac_effects::setFloatingLevel(dialog);
#endif
#ifdef Q_OS_WIN
    // Above the other windows even when another program has the foreground.
    SetWindowPos(reinterpret_cast<HWND>(dialog->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
    dialog->raise();
    dialog->activateWindow();
    // Desktops that refuse to move focus (GNOME, KDE) still flash / mark the window.
    QApplication::alert(dialog, 0);
}

/// Keeps every open dialog above the other applications' windows without taking the focus. The
/// system drops the floating level when FUP stops being the active application, which is exactly
/// when a dialog goes behind another program's window.
static void keepDialogsAbove()
{
    const QWidgetList tops = QApplication::topLevelWidgets();
    for (QWidget *w : tops) {
        auto *dialog = qobject_cast<QDialog *>(w);
        if (dialog == nullptr || !dialog->isVisible() || !dialog->isModal())
            continue;
#ifdef Q_OS_MAC
        mac_effects::setFloatingLevel(dialog);
#endif
#ifdef Q_OS_WIN
        SetWindowPos(reinterpret_cast<HWND>(dialog->winId()), HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
#endif
    }
}

bool ModalGuard::raiseModal()
{
    QWidget *target = QApplication::activeModalWidget();
    if (target == nullptr) {
        // A dialog that is not modal can be lost too: raise the visible ones.
        bool any = false;
        const QWidgetList tops = QApplication::topLevelWidgets();
        for (QWidget *w : tops) {
            if (w->isVisible() && qobject_cast<QDialog *>(w) != nullptr) {
                bringToFront(w);
                any = true;
            }
        }
        return any;
    }
    bringToFront(target);
    return true;
}

bool ModalGuard::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Show: {
        auto *widget = qobject_cast<QWidget *>(watched);
        auto *dialog = qobject_cast<QDialog *>(watched);
        if (dialog != nullptr && dialog->isWindow() && dialog->isModal()) {
            // After the show has finished: the native window exists then.
            QPointer<QWidget> guarded(widget);
            QTimer::singleShot(0, this, [guarded]() { bringToFront(guarded); });
        }
        break;
    }
    case QEvent::ApplicationStateChange:
        if (watched == qApp) {
            if (QGuiApplication::applicationState() == Qt::ApplicationActive) {
                QTimer::singleShot(0, this, []() { raiseModal(); });
            } else {
                // Not active any more: the system resets the level in its own time, so set it again
                // now and once more shortly after.
                QTimer::singleShot(0, this, []() { keepDialogsAbove(); });
                QTimer::singleShot(250, this, []() { keepDialogsAbove(); });
            }
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

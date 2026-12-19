#ifndef NATIVE_DIALOGS_H
#define NATIVE_DIALOGS_H

#include <QString>
#include <QStringList>

class QMessageBox;
class QWidget;

/// Message boxes drawn by the operating system, so they look and behave like the ones of every other
/// application: NSAlert on macOS, TaskDialog on Windows. Linux keeps the Qt box, which takes its
/// look from the desktop's platform theme (GTK or KDE).
///
/// The call sites keep building an ordinary `QMessageBox` (title, text, buttons, roles, default
/// button, checkbox); `exec()` / `open()` here show it natively and report the answer the way
/// QMessageBox does (`clickedButton()`, `result()`, `finished`). Settings > General > "Dialog style"
/// ("native", the default, or "fup" for the Qt box) decides.
namespace native_dialogs {

/// True when native boxes are on and this platform has them.
bool enabled();

/// Blocks until answered (like QMessageBox::exec). Returns box->result().
int exec(QMessageBox *box);
/// Shows it without waiting for the answer in the caller (like QMessageBox::open): the box emits
/// `finished` / `buttonClicked` afterwards. The box is deleted when WA_DeleteOnClose is set.
void open(QMessageBox *box);

/// Static helpers with the same meaning as the QMessageBox ones.
void warning(QWidget *parent, const QString &title, const QString &text);
void information(QWidget *parent, const QString &title, const QString &text);
/// Yes / No question. True for Yes.
bool question(QWidget *parent, const QString &title, const QString &text);
/// "About" box: title, text.
void about(QWidget *parent, const QString &title, const QString &text);

// ---- Backend data (plain, so the platform files do not need QMessageBox) -------------------------

struct Button {
    QString text;
    bool isDefault = false;
    bool isCancel = false;       ///< Esc / the system's "cancel" key
    bool destructive = false;
};
struct Spec {
    enum Style { Information, Warning, Critical, Question } style = Information;
    QString headline;            ///< Short first line (bold)
    QString informative;         ///< Explanation under it
    QString detail;              ///< Technical detail (codes), may be empty
    QList<Button> buttons;       ///< In the order the system should list them: default first, cancel last
    QString checkText;           ///< Empty: no checkbox
    bool checkValue = false;
};
/// Shows the spec with the system's box. Returns the index of the pressed button, or -1 when the
/// platform has none (the caller then uses the Qt box). `checked` receives the checkbox state.
int showNative(const Spec &spec, QWidget *parent, bool *checked);

} // namespace native_dialogs

#endif // NATIVE_DIALOGS_H

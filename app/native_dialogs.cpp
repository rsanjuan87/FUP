#include "native_dialogs.h"

#include "config.h"
#include "mac_effects.h"
#include "popup_style.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <QWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#include <commctrl.h>
#endif

namespace native_dialogs {

namespace {

QString plainButtonText(QString text)
{
    // Qt marks the mnemonic with '&' ("&Yes"); the system boxes draw their own.
    text.remove(QLatin1Char('&'));
    return text.trimmed();
}

/// The Qt box described as backend data. `order` maps the position in the spec to the QMessageBox button.
Spec specFor(const QMessageBox *box, QList<QAbstractButton *> *order)
{
    Spec spec;
    switch (box->icon()) {
    case QMessageBox::Warning: spec.style = Spec::Warning; break;
    case QMessageBox::Critical: spec.style = Spec::Critical; break;
    case QMessageBox::Question: spec.style = Spec::Question; break;
    default: spec.style = Spec::Information; break;
    }
    // Many boxes put the question in the title and the details in the text; the system box has one
    // headline and one explanation, so the first non-empty of (text, title) leads.
    const QString title = popup_style::sanitizePlain(box->windowTitle(), 200);
    const QString text = popup_style::sanitizePlain(box->text(), 1500);
    const QString info = popup_style::sanitizePlain(box->informativeText(), 1500);
    if (!text.isEmpty()) {
        spec.headline = text;
        spec.informative = info;
        // A title that adds information (and is not just "FUP") is kept as the first line of the explanation.
        if (!title.isEmpty() && title != QLatin1String("FUP") && title != text && spec.informative.isEmpty())
            spec.informative = QString();
    } else {
        spec.headline = title.isEmpty() ? QStringLiteral("FUP") : title;
        spec.informative = info;
    }
    spec.detail = popup_style::sanitizePlain(box->detailedText(), 800);
    if (!spec.detail.isEmpty())
        spec.informative += (spec.informative.isEmpty() ? QString() : QStringLiteral("\n\n")) + spec.detail;

    QAbstractButton *def = box->defaultButton();
    QAbstractButton *esc = box->escapeButton();
    QList<QAbstractButton *> all = box->buttons();
    if (all.isEmpty()) {
        // QMessageBox without buttons shows "OK".
        Button ok;
        ok.text = QCoreApplication::translate("QPlatformTheme", "OK");
        ok.isDefault = true;
        spec.buttons.append(ok);
        order->append(nullptr);
    } else {
        if (def == nullptr) {
            for (QAbstractButton *b : all) {
                const auto role = box->buttonRole(b);
                if (role == QMessageBox::AcceptRole || role == QMessageBox::YesRole) { def = b; break; }
            }
        }
        if (def == nullptr)
            def = all.first();
        if (esc == nullptr) {
            for (QAbstractButton *b : all) {
                const auto role = box->buttonRole(b);
                if (role == QMessageBox::RejectRole || role == QMessageBox::NoRole) { esc = b; break; }
            }
        }
        // The system lists the default first and the cancel button last.
        QList<QAbstractButton *> ordered;
        ordered.append(def);
        for (QAbstractButton *b : all) {
            if (b != def && b != esc)
                ordered.append(b);
        }
        if (esc != nullptr && esc != def)
            ordered.append(esc);
        for (QAbstractButton *b : std::as_const(ordered)) {
            Button button;
            button.text = plainButtonText(b->text());
            button.isDefault = b == def;
            button.isCancel = b == esc;
            button.destructive = box->buttonRole(b) == QMessageBox::DestructiveRole;
            spec.buttons.append(button);
            order->append(b);
        }
    }
    if (box->checkBox() != nullptr) {
        spec.checkText = plainButtonText(box->checkBox()->text());
        spec.checkValue = box->checkBox()->isChecked();
    }
    return spec;
}

/// Reports the answer to the Qt box exactly as if the user had clicked that button.
void answer(QMessageBox *box, QAbstractButton *button, bool checked)
{
    if (box->checkBox() != nullptr)
        box->checkBox()->setChecked(checked);
    if (button != nullptr) {
        button->click();   // sets clickedButton(), emits buttonClicked() and done()
    } else {
        box->done(QMessageBox::Ok);
    }
    if (box->testAttribute(Qt::WA_DeleteOnClose))
        box->deleteLater();
}

} // namespace

bool enabled()
{
#if defined(Q_OS_MAC) || defined(Q_OS_WIN)
    const QString forced = qEnvironmentVariable("FUP_DIALOG_STYLE");
    if (forced == QLatin1String("native") || forced == QLatin1String("fup"))
        return forced == QLatin1String("native");
    return Config::readSetting(QStringLiteral("ui/dialogStyle"), QStringLiteral("native")).toString() != QLatin1String("fup");
#else
    return false;
#endif
}

int exec(QMessageBox *box)
{
    if (box == nullptr)
        return 0;
    if (enabled()) {
        QList<QAbstractButton *> order;
        const Spec spec = specFor(box, &order);
        bool checked = spec.checkValue;
        const int index = showNative(spec, box->parentWidget(), &checked);
        if (index >= 0 && index < order.size()) {
            QAbstractButton *button = order.at(index);
            if (box->checkBox() != nullptr)
                box->checkBox()->setChecked(checked);
            if (button != nullptr)
                button->click();
            else
                box->done(QMessageBox::Ok);
            return box->result();
        }
    }
    return box->exec();
}

void open(QMessageBox *box)
{
    if (box == nullptr)
        return;
    if (enabled()) {
        QList<QAbstractButton *> order;
        const Spec spec = specFor(box, &order);
        QPointer<QMessageBox> guarded(box);
        // After the caller returned: the native box runs its own loop and must not nest in the click handler.
        QTimer::singleShot(0, qApp, [guarded, spec, order]() {
            if (guarded.isNull())
                return;
            bool checked = spec.checkValue;
            const int index = showNative(spec, guarded->parentWidget(), &checked);
            if (guarded.isNull())
                return;
            if (index < 0) {
                guarded->open();   // no native box on this platform after all
                return;
            }
            answer(guarded, index < order.size() ? order.at(index) : nullptr, checked);
        });
        return;
    }
    box->open();
}

void warning(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    exec(&box);
}

void information(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Information, title, text, QMessageBox::Ok, parent);
    box.setTextFormat(Qt::PlainText);
    exec(&box);
}

bool question(QWidget *parent, const QString &title, const QString &text)
{
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Yes | QMessageBox::No, parent);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::Yes);
    exec(&box);
    return box.clickedButton() != nullptr && box.standardButton(box.clickedButton()) == QMessageBox::Yes;
}

void about(QWidget *parent, const QString &title, const QString &text)
{
    information(parent, title, text);
}

// =================================================================================== backends

#if defined(Q_OS_MAC)

int showNative(const Spec &spec, QWidget *, bool *checked)
{
    QStringList titles;
    int cancel = -1;
    for (int i = 0; i < spec.buttons.size(); ++i) {
        titles << spec.buttons.at(i).text;
        if (spec.buttons.at(i).isCancel)
            cancel = i;
    }
    return mac_effects::showAlert(spec.style == Spec::Critical ? 2 : (spec.style == Spec::Warning ? 1 : 0),
                                  spec.headline, spec.informative, titles, cancel, spec.checkText, checked);
}

#elif defined(Q_OS_WIN)

namespace {
using TaskDialogIndirectFn = HRESULT(WINAPI *)(const TASKDIALOGCONFIG *, int *, int *, BOOL *);

std::wstring wide(const QString &s) { return s.toStdWString(); }
} // namespace

int showNative(const Spec &spec, QWidget *parent, bool *checked)
{
    // TaskDialog is in comctl32 version 6; it is looked up at run time, so an older comctl32 just
    // means "no native box" and the Qt one is used.
    static TaskDialogIndirectFn taskDialog = []() -> TaskDialogIndirectFn {
        HMODULE module = LoadLibraryW(L"comctl32.dll");
        return module != nullptr ? reinterpret_cast<TaskDialogIndirectFn>(GetProcAddress(module, "TaskDialogIndirect")) : nullptr;
    }();
    if (taskDialog == nullptr || spec.buttons.isEmpty())
        return -1;

    std::vector<std::wstring> texts;
    texts.reserve(spec.buttons.size() + 4);
    std::vector<TASKDIALOG_BUTTON> buttons;
    int defaultId = 0, cancelId = 0;
    for (int i = 0; i < spec.buttons.size(); ++i) {
        texts.push_back(wide(spec.buttons.at(i).text));
        buttons.push_back({1000 + i, texts.back().c_str()});
        if (spec.buttons.at(i).isDefault) defaultId = 1000 + i;
        if (spec.buttons.at(i).isCancel) cancelId = 1000 + i;
    }
    const std::wstring title = wide(QCoreApplication::applicationName().isEmpty() ? QStringLiteral("FUP") : QCoreApplication::applicationName());
    const std::wstring headline = wide(spec.headline);
    const std::wstring content = wide(spec.informative);
    const std::wstring verification = wide(spec.checkText);

    TASKDIALOGCONFIG config = {};
    config.cbSize = sizeof(config);
    config.hwndParent = parent != nullptr && parent->window() != nullptr ? reinterpret_cast<HWND>(parent->window()->winId()) : nullptr;
    config.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | (spec.checkValue ? TDF_VERIFICATION_FLAG_CHECKED : 0);
    config.pszWindowTitle = title.c_str();
    config.pszMainInstruction = headline.c_str();
    config.pszContent = content.empty() ? nullptr : content.c_str();
    config.pszMainIcon = spec.style == Spec::Critical ? TD_ERROR_ICON
                         : spec.style == Spec::Warning ? TD_WARNING_ICON
                         : TD_INFORMATION_ICON;
    config.cButtons = UINT(buttons.size());
    config.pButtons = buttons.data();
    config.nDefaultButton = defaultId != 0 ? defaultId : 1000;
    if (!spec.checkText.isEmpty())
        config.pszVerificationText = verification.c_str();

    int pressed = 0;
    BOOL verified = FALSE;
    if (FAILED(taskDialog(&config, &pressed, nullptr, &verified)))
        return -1;
    if (checked != nullptr)
        *checked = verified != FALSE;
    if (pressed >= 1000 && pressed < 1000 + spec.buttons.size())
        return pressed - 1000;
    // Esc / the close button: the cancel button, or the last one.
    return cancelId >= 1000 ? cancelId - 1000 : int(spec.buttons.size()) - 1;
}

#else

int showNative(const Spec &, QWidget *, bool *)
{
    return -1;   // Linux: the Qt box, drawn with the desktop's platform theme
}

#endif

} // namespace native_dialogs

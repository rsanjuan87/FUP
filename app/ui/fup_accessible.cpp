#include "fup_button.h"
#include "fup_card.h"
#include "fup_list_row.h"
#include "fup_progress_bar.h"
#include "fup_progress_ring.h"
#include "fup_toggle.h"

#include <QAccessible>
#include <QAccessibleWidget>

namespace {

/// Accessible interface that only adds a role (and the checked state for toggles) to the widget
/// defaults; names and descriptions come from accessibleName()/accessibleDescription().
class FupAccessible : public QAccessibleWidget
{
public:
    FupAccessible(QWidget *w, QAccessible::Role role) : QAccessibleWidget(w, role) {}

    QAccessible::State state() const override
    {
        QAccessible::State s = QAccessibleWidget::state();
        if (auto *toggle = qobject_cast<FupToggle *>(widget())) {
            s.checkable = true;
            s.checked = toggle->isChecked();
        }
        return s;
    }
};

QAccessibleInterface *fupFactory(const QString &className, QObject *object)
{
    auto *w = qobject_cast<QWidget *>(object);
    if (!w)
        return nullptr;
    if (className == QLatin1String("FupButton") || className == QLatin1String("FupListRow"))
        return new FupAccessible(w, QAccessible::Button);
    if (className == QLatin1String("FupToggle"))
        return new FupAccessible(w, QAccessible::CheckBox);
    if (className == QLatin1String("FupCard")) {
        auto *card = qobject_cast<FupCard *>(w);
        return new FupAccessible(w, card && card->isClickable() ? QAccessible::Button
                                                                  : QAccessible::Grouping);
    }
    if (className == QLatin1String("FupProgressBar") || className == QLatin1String("FupProgressRing"))
        return new FupAccessible(w, QAccessible::ProgressBar);
    return nullptr;
}

} // namespace

void fupInstallAccessibleFactory()
{
    QAccessible::installFactory(fupFactory);
}

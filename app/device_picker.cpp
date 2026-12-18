#include "device_picker.h"

#include "popup_style.h"

#include <QAction>
#include <QApplication>
#include <QFrame>
#include <QGridLayout>
#include <QGuiApplication>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QToolButton>
#include <QVBoxLayout>
#include <memory>

namespace device_picker {

namespace {

constexpr int kIconSize = 56;
constexpr int kCellWidth = 112;
constexpr int kMaxColumns = 4;
constexpr int kMenuIconSize = 24;

QString plain(const QString &text, int maxLength)
{
    return popup_style::sanitizePlain(text, maxLength).replace(QLatin1Char('\n'), QLatin1Char(' '));
}

/// Grid of device icons in a popup window.
class IconPopup : public QFrame
{
public:
    IconPopup(const QString &title, const QList<Entry> &entries, std::function<void(const QString &)> chosen,
              QWidget *parent)
        : QFrame(parent, Qt::Popup | Qt::FramelessWindowHint), callback(std::move(chosen))
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setAttribute(Qt::WA_TranslucentBackground);
        setFocusPolicy(Qt::StrongFocus);

        auto *outer = new QVBoxLayout(this);
        outer->setContentsMargins(14, 12, 14, 14);
        outer->setSpacing(10);
        auto *heading = new QLabel(plain(title, 120), this);
        heading->setTextFormat(Qt::PlainText);
        QFont headingFont = heading->font();
        headingFont.setBold(true);
        heading->setFont(headingFont);
        outer->addWidget(heading);

        auto *grid = new QGridLayout;
        grid->setSpacing(8);
        const int columns = qBound(1, int(entries.size()), kMaxColumns);
        for (int i = 0; i < entries.size(); ++i) {
            const Entry &entry = entries.at(i);
            auto *button = new QToolButton(this);
            button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
            button->setAutoRaise(true);
            button->setIconSize(QSize(kIconSize, kIconSize));
            button->setIcon(QIcon(entry.icon));
            button->setFixedWidth(kCellWidth);
            // Two lines at most: the name, then how it is connected.
            const QString name = QFontMetrics(button->font()).elidedText(plain(entry.name, 64), Qt::ElideRight,
                                                                           kCellWidth - 16);
            button->setText(entry.detail.isEmpty() ? name : name + QLatin1Char('\n') + plain(entry.detail, 32));
            button->setToolTip(plain(entry.name, 128));
            button->setAccessibleName(plain(entry.name, 128));
            const QString id = entry.id;
            connect(button, &QToolButton::clicked, this, [this, id]() {
                picked = true;
                const auto cb = callback;
                close();
                if (cb)
                    cb(id);
            });
            grid->addWidget(button, i / columns, i % columns);
        }
        outer->addLayout(grid);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        QPainterPath path;
        path.addRoundedRect(bounds, 12, 12);
        p.fillPath(path, popup_style::cardFill(palette()));
        p.setPen(QPen(popup_style::cardBorder(palette()), 1));
        p.drawPath(path);
    }

private:
    std::function<void(const QString &)> callback;
    bool picked = false;
};

} // namespace

Mode modeFromSetting(const QString &setting)
{
    return setting == QLatin1String("icons") ? Mode::Icons : Mode::List;
}

void show(QWidget *parent, const QString &title, const QList<Entry> &entries, Mode mode, const QPoint &pos,
          std::function<void(const QString &id)> chosen)
{
    if (entries.isEmpty())
        return;

    if (mode == Mode::List) {
        auto *menu = new QMenu(parent);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->setToolTipsVisible(true);
        QAction *heading = menu->addAction(plain(title, 120));
        heading->setEnabled(false);
        QFont font = menu->font();
        font.setBold(true);
        heading->setFont(font);
        menu->addSeparator();
        for (const Entry &entry : entries) {
            QString label = entry.detail.isEmpty() ? plain(entry.name, 64)
                                                          : plain(entry.name, 64) + QStringLiteral("  ·  ")
                                                                + plain(entry.detail, 32);
            QAction *action = menu->addAction(QIcon(entry.icon.scaled(QSize(kMenuIconSize, kMenuIconSize) * 2,
                                                                    Qt::KeepAspectRatio, Qt::SmoothTransformation)),
                                              label.replace(QLatin1Char('&'), QStringLiteral("&&")));
            action->setIconVisibleInMenu(true);
            const QString id = entry.id;
            QObject::connect(action, &QAction::triggered, menu, [chosen, id]() {
                if (chosen)
                    chosen(id);
            });
        }
        menu->popup(pos);
        return;
    }

    auto *popup = new IconPopup(title, entries, chosen, parent);
    popup->adjustSize();
    QScreen *screen = QGuiApplication::screenAt(pos);
    if (screen == nullptr)
        screen = QGuiApplication::primaryScreen();
    const QRect area = screen != nullptr ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    QPoint at = pos;
    at.setX(qBound(area.left() + 8, at.x(), qMax(area.left() + 8, area.right() - popup->width() - 8)));
    at.setY(qBound(area.top() + 8, at.y(), qMax(area.top() + 8, area.bottom() - popup->height() - 8)));
    popup->move(at);
    popup->show();
    popup->raise();
    popup->activateWindow();
}

} // namespace device_picker

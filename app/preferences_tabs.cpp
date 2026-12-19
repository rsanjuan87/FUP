#include "preferences_tabs.h"

#include "mac_effects.h"
#include "popup_style.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionTab>

PreferencesTabBar::PreferencesTabBar(QWidget *parent) : QTabBar(parent)
{
    setDrawBase(false);
    setExpanding(false);
    setDocumentMode(true);
    setCursor(Qt::PointingHandCursor);
    setUsesScrollButtons(true);
}

void PreferencesTabBar::setSymbol(int index, const QString &symbol)
{
    symbols.insert(index, symbol);
    update();
}

QSize PreferencesTabBar::tabSizeHint(int index) const
{
    const int textWidth = fontMetrics().horizontalAdvance(tabText(index));
    return QSize(qMax(76, textWidth + 28), 62);
}

void PreferencesTabBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPalette pal = palette();
    const bool dark = popup_style::isDark(pal);
    QColor accent = mac_effects::accentColor();
    if (!accent.isValid())
        accent = pal.color(QPalette::Highlight);
    const QColor idle = dark ? QColor(255, 255, 255, 150) : QColor(0, 0, 0, 140);
    const qreal dpr = devicePixelRatioF();
    for (int i = 0; i < count(); ++i) {
        const QRect r = tabRect(i).adjusted(2, 2, -2, -2);
        const bool selected = i == currentIndex();
        const bool enabled = isTabEnabled(i);
        if (selected) {
            QPainterPath path;
            path.addRoundedRect(r, 8, 8);
            p.fillPath(path, dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 20));
        }
        QColor tint = selected ? accent : idle;
        if (!enabled)
            tint.setAlpha(70);
        const int icon = 26;
        QImage image = mac_effects::symbolImage(symbols.value(i), int(icon * dpr), tint);
        if (image.isNull() && !tabIcon(i).isNull())
            image = tabIcon(i).pixmap(QSize(icon, icon) * dpr).toImage();
        if (!image.isNull()) {
            image.setDevicePixelRatio(dpr);
            p.drawImage(QPoint(r.center().x() - icon / 2, r.top() + 6), image);
        }
        QFont f = font();
        f.setPixelSize(12);
        p.setFont(f);
        p.setPen(tint);
        p.drawText(QRect(r.left(), r.top() + 6 + icon + 2, r.width(), 16), Qt::AlignCenter, tabText(i));
    }
}

PreferencesTabWidget::PreferencesTabWidget(QWidget *parent) : QTabWidget(parent)
{
    bar = new PreferencesTabBar(this);
    setTabBar(bar);
    setDocumentMode(true);
}

int PreferencesTabWidget::addTab(QWidget *page, const QString &symbol, const QString &label)
{
    const int index = QTabWidget::addTab(page, label);
    bar->setSymbol(index, symbol);
    // Like the system preferences: tabs centered, groups without a box (a title and a divider).
    page->setStyleSheet(QStringLiteral(
        "QGroupBox { border: none; border-top: 1px solid rgba(128,128,128,0.35); margin-top: 16px; padding-top: 10px; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 0px; padding: 0 6px 0 0; font-weight: 600; }"));

    return index;
}

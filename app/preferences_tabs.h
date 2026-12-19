#ifndef PREFERENCES_TABS_H
#define PREFERENCES_TABS_H

#include <QTabBar>
#include <QTabWidget>

/// Tab bar in the style of macOS preferences windows: icon over the label, the selected tab on a
/// soft rounded highlight. Icons are SF Symbols on macOS (names set with setSymbol) and the tab icon
/// elsewhere.
class PreferencesTabBar : public QTabBar
{
    Q_OBJECT
public:
    explicit PreferencesTabBar(QWidget *parent = nullptr);
    void setSymbol(int index, const QString &symbol);
    QSize tabSizeHint(int index) const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QHash<int, QString> symbols;
};

/// QTabWidget with the preferences-style bar and a flat page area.
class PreferencesTabWidget : public QTabWidget
{
    Q_OBJECT
public:
    explicit PreferencesTabWidget(QWidget *parent = nullptr);
    int addTab(QWidget *page, const QString &symbol, const QString &label);
    using QTabWidget::addTab;
private:
    PreferencesTabBar *bar = nullptr;
};

#endif

#ifndef FUP_FIELD_H
#define FUP_FIELD_H

#include "fup_theme.h"
#include "spring_animation.h"

#include <QWidget>

class QLineEdit;
class QShortcut;

/// Text field (section 4.2): 28 px body, radius 8, `fill` background that becomes
/// secondaryBackground with a 3 px accent ring on focus. Kind::Search adds a magnifier and a clear
/// button (x in a circle) shown while there is text; Esc clears (and, when already empty, lets the
/// key through). The widget is 2 * FupTheme::kFocusInset px larger than the visible field.
class FupField : public QWidget
{
    Q_OBJECT
public:
    enum class Kind { Text, Search };

    explicit FupField(Kind kind = Kind::Text, QWidget *parent = nullptr);

    static FupField *search(QWidget *parent = nullptr) { return new FupField(Kind::Search, parent); }
    static FupField *text(QWidget *parent = nullptr) { return new FupField(Kind::Text, parent); }

    QString text() const;
    void setText(const QString &text);
    void setPlaceholderText(const QString &text);
    /// Direct access for validators, echo mode, completers, max length.
    QLineEdit *lineEdit() const { return m_edit; }
    void setAccessibleLabel(const QString &name);
    /// Cmd/Ctrl+F focuses this field (window-wide shortcut). Search kind only; default off.
    void setFindShortcutEnabled(bool enabled);
    /// Body width used by sizeHint (default 240 for Search, 200 for Text).
    void setBodyWidth(int width);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void textChanged(const QString &text);
    void returnPressed();
    /// Search kind: the clear button or Esc emptied the field.
    void cleared();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void changeEvent(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;

private:
    QRectF bodyRect() const;
    QRectF clearRect() const;
    void applyEditStyle();
    void layoutEdit();

    Kind m_kind;
    QLineEdit *m_edit;
    SpringAnimation *m_focus;
    QShortcut *m_find = nullptr;
    int m_bodyWidth;
    bool m_overClear = false;
};

#endif // FUP_FIELD_H

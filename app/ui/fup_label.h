#ifndef FUP_LABEL_H
#define FUP_LABEL_H

#include "fup_theme.h"

#include <QWidget>

/// Plain-text label with the kit's type roles: role font with tracking, per-line line height,
/// word wrapping and elision. Replaces QLabel inside the kit. Text is always plain.
class FupLabel : public QWidget
{
    Q_OBJECT
public:
    explicit FupLabel(const QString &text = QString(), FupTheme::Role role = FupTheme::Role::Body,
                      QWidget *parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString &text);
    void setRole(FupTheme::Role role);
    FupTheme::Role role() const { return m_role; }
    /// Color from a token (follows the theme). Default: Label.
    void setToken(FupTheme::Token token);
    /// Fixed color (does not follow the theme).
    void setColor(const QColor &color);
    void setAlignment(Qt::Alignment alignment);
    void setWordWrap(bool wrap);
    /// 0 = unlimited. With a limit the last line is elided with an ellipsis.
    void setMaxLines(int lines);
    /// Text on a translucent material: one weight up and +0.1 px tracking (section 1.2).
    void setOnMaterial(bool onMaterial);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    bool hasHeightForWidth() const override { return m_wrap; }
    int heightForWidth(int width) const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    struct Layout {
        QVector<QString> lines;
        qreal lineHeight = 0;
        qreal textWidth = 0;
    };
    Layout layoutFor(int width) const;
    QFont currentFont() const;
    QColor currentColor() const;

    QString m_text;
    FupTheme::Role m_role;
    FupTheme::Token m_token = FupTheme::Token::Label;
    QColor m_color;
    bool m_useColor = false;
    Qt::Alignment m_alignment = Qt::AlignLeft | Qt::AlignVCenter;
    bool m_wrap = false;
    bool m_onMaterial = false;
    int m_maxLines = 0;
};

#endif // FUP_LABEL_H

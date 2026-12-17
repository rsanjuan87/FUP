#ifndef FUP_BADGE_H
#define FUP_BADGE_H

#include "fup_theme.h"

#include <QWidget>

/// Badge (section 4.4): 18 px pill, tint(color) fill, caption semibold text in the color
/// (accentText for accent), optional 12 px glyph. Dot variant: 8 px circle plus text, no fill.
/// Always text or glyph, never color alone.
class FupBadge : public QWidget
{
    Q_OBJECT
public:
    enum class Tone { Accent, Success, Warning, Danger, Neutral };

    explicit FupBadge(const QString &text = QString(), Tone tone = Tone::Neutral, QWidget *parent = nullptr);

    void setText(const QString &text);
    void setTone(Tone tone);
    /// Kit icon name shown at 12 px before the text.
    void setIconName(const QString &name);
    void setDot(bool dot);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor toneColor() const;
    QFont badgeFont() const;

    QString m_text;
    QString m_icon;
    Tone m_tone;
    bool m_dot = false;
};

#endif // FUP_BADGE_H

#include "fup_field.h"

#include "fup_icon.h"

#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QShortcut>

FupField::FupField(Kind kind, QWidget *parent)
    : QWidget(parent), m_kind(kind), m_bodyWidth(kind == Kind::Search ? 240 : 200)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setMouseTracking(true);
    m_edit = new QLineEdit(this);
    m_edit->setFrame(false);
    m_edit->setAttribute(Qt::WA_MacShowFocusRect, false);
    m_edit->setTextMargins(0, 0, 0, 0);
    m_edit->installEventFilter(this);
    setFocusProxy(m_edit);
    m_focus = new SpringAnimation(this, springs::Focus);
    connect(m_focus, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(m_edit, &QLineEdit::textChanged, this, [this](const QString &t) {
        layoutEdit();
        update();
        emit textChanged(t);
    });
    connect(m_edit, &QLineEdit::returnPressed, this, &FupField::returnPressed);
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, [this]() { applyEditStyle(); update(); });
    applyEditStyle();
}

void FupField::applyEditStyle()
{
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Window, Qt::transparent);
    pal.setColor(QPalette::Text, FupTheme::color(FupTheme::Token::Label));
    pal.setColor(QPalette::PlaceholderText, FupTheme::color(FupTheme::Token::TertiaryLabel));
    pal.setColor(QPalette::Highlight, FupTheme::withAlpha(FupTheme::color(FupTheme::Token::Accent), 0.35));
    pal.setColor(QPalette::HighlightedText, FupTheme::color(FupTheme::Token::Label));
    m_edit->setPalette(pal);
    m_edit->setFont(FupTheme::font(FupTheme::Role::Body));
    m_edit->setAutoFillBackground(false);
    m_edit->setStyleSheet(QStringLiteral("QLineEdit { background: transparent; border: none; }"));
}

QString FupField::text() const { return m_edit->text(); }
void FupField::setText(const QString &text) { m_edit->setText(text); }
void FupField::setPlaceholderText(const QString &text) { m_edit->setPlaceholderText(text); }

void FupField::setAccessibleLabel(const QString &name)
{
    setAccessibleName(name);
    m_edit->setAccessibleName(name);
}

void FupField::setBodyWidth(int width)
{
    m_bodyWidth = width;
    updateGeometry();
}

void FupField::setFindShortcutEnabled(bool enabled)
{
    if (enabled && !m_find) {
        m_find = new QShortcut(QKeySequence::Find, this, nullptr, nullptr, Qt::WindowShortcut);
        connect(m_find, &QShortcut::activated, this, [this]() {
            m_edit->setFocus(Qt::ShortcutFocusReason);
            m_edit->selectAll();
        });
    }
    if (m_find)
        m_find->setEnabled(enabled);
}

QSize FupField::sizeHint() const
{
    return QSize(m_bodyWidth + 2 * FupTheme::kFocusInset, 28 + 2 * FupTheme::kFocusInset);
}

QSize FupField::minimumSizeHint() const
{
    return QSize(80 + 2 * FupTheme::kFocusInset, 28 + 2 * FupTheme::kFocusInset);
}

QRectF FupField::bodyRect() const
{
    const int i = FupTheme::kFocusInset;
    return QRectF(rect()).adjusted(i, i, -i, -i);
}

QRectF FupField::clearRect() const
{
    const QRectF b = bodyRect();
    return QRectF(b.right() - 8 - 14, b.top() + (b.height() - 14) / 2.0, 14, 14);
}

void FupField::layoutEdit()
{
    const QRectF b = bodyRect();
    qreal left = b.left() + (m_kind == Kind::Search ? 8 + 14 + 6 : 10);
    qreal right = b.right() - 10;
    if (m_kind == Kind::Search && !m_edit->text().isEmpty())
        right = clearRect().left() - 6;
    m_edit->setGeometry(QRect(qRound(left), qRound(b.top()), qMax(10, qRound(right - left)), qRound(b.height())));
}

void FupField::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutEdit();
}

void FupField::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::EnabledChange)
        update();
}

void FupField::focusInEvent(QFocusEvent *event)
{
    QWidget::focusInEvent(event);
    m_edit->setFocus(event->reason());
}

bool FupField::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_edit) {
        if (event->type() == QEvent::FocusIn) {
            m_focus->animateTo(1.0);
        } else if (event->type() == QEvent::FocusOut) {
            m_focus->animateTo(0.0);
        } else if (event->type() == QEvent::KeyPress && m_kind == Kind::Search) {
            QKeyEvent *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Escape && !m_edit->text().isEmpty()) {
                m_edit->clear();
                emit cleared();
                return true;
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void FupField::mousePressEvent(QMouseEvent *event)
{
    if (m_kind == Kind::Search && !m_edit->text().isEmpty() && clearRect().adjusted(-4, -4, 4, 4).contains(event->localPos())) {
        m_edit->clear();
        emit cleared();
        m_edit->setFocus(Qt::MouseFocusReason);
        event->accept();
        return;
    }
    m_edit->setFocus(Qt::MouseFocusReason);
    QWidget::mousePressEvent(event);
}

void FupField::mouseMoveEvent(QMouseEvent *event)
{
    const bool over = m_kind == Kind::Search && !m_edit->text().isEmpty()
        && clearRect().adjusted(-4, -4, 4, 4).contains(event->localPos());
    if (over != m_overClear) {
        m_overClear = over;
        setCursor(over ? Qt::ArrowCursor : Qt::IBeamCursor);
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void FupField::leaveEvent(QEvent *event)
{
    m_overClear = false;
    QWidget::leaveEvent(event);
    update();
}

void FupField::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    using T = FupTheme::Token;
    const QRectF body = bodyRect();
    const qreal f = m_focus->value();
    if (!isEnabled())
        p.setOpacity(FupTheme::kDisabledOpacity);

    QColor bg = FupTheme::mix(FupTheme::color(T::Fill), FupTheme::color(T::SecondaryBackground), qBound<qreal>(0, f, 1));
    p.setPen(Qt::NoPen);
    p.setBrush(bg);
    p.drawRoundedRect(body, 8, 8);
    // Hairline keeps the white focused field readable on a white window.
    QColor line = FupTheme::color(T::Separator);
    p.setPen(QPen(line, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), 7.5, 7.5);

    const qreal dpr = devicePixelRatioF();
    if (m_kind == Kind::Search) {
        const QPixmap lens = FupIcon::pixmap(QStringLiteral("search"), 14, FupTheme::color(T::SecondaryLabel), dpr);
        p.drawPixmap(QPointF(body.left() + 8, body.top() + (body.height() - 14) / 2.0), lens);
        if (!m_edit->text().isEmpty()) {
            const QPixmap x = FupIcon::pixmap(QStringLiteral("x-circle"), 14,
                                              m_overClear ? FupTheme::color(T::Label) : FupTheme::color(T::SecondaryLabel), dpr);
            p.drawPixmap(clearRect().topLeft(), x);
        }
    }
    p.setOpacity(1.0);
    if (f > 0.001 && isEnabled())
        FupTheme::paintFocusRing(&p, body, 8, f);
}

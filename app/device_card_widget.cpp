#include "device_card_widget.h"

#include "ui/fup_button.h"
#include "ui/fup_icon.h"
#include "ui/fup_label.h"
#include "ui/fup_shadow.h"
#include "ui/fup_theme.h"
#include "ui/spring_animation.h"

#include <QAbstractItemView>
#include <QEvent>
#include <QFocusEvent>
#include <QFontMetrics>
#include <QLinearGradient>
#include <QListWidget>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QRadialGradient>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <QtMath>

namespace {
constexpr qreal kRadius = 18;
constexpr int kSideMargin = 12;
constexpr int kVerticalMargin = 12;
constexpr qreal kPad = 14;
constexpr qreal kHoverScale = 0.015;
constexpr qreal kPressScale = 0.97;
constexpr qreal kZoom = 0.04;
constexpr qreal kParallax = 6.0;
const char *const kKeyFocusProperty = "fupKeyFocus";

/// Paints nothing for the item itself (the card draws everything) except the keyboard focus ring
/// around the current card.
class RowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        if (!(option.state & QStyle::State_HasFocus) || !option.widget
            || !option.widget->property(kKeyFocusProperty).toBool())
            return;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        FupTheme::paintFocusRing(painter, DeviceCardWidget::bodyRectFor(option.rect), kRadius);
        painter->restore();
    }
};

/// Tracks whether the last focus into the list came from the keyboard (Tab or arrows) and keeps the
/// ring in sync; a mouse press switches the ring off. Also forwards hover and press to the cards,
/// which do not receive the mouse themselves.
class ListWatcher : public QObject
{
public:
    explicit ListWatcher(QListWidget *list) : QObject(list), view(list)
    {
        list->installEventFilter(this);
        list->viewport()->installEventFilter(this);
        list->viewport()->setMouseTracking(true);
        connect(FupTheme::instance(), &FupTheme::themeChanged, list, [list]() { list->viewport()->update(); });
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::FocusIn: {
            const Qt::FocusReason reason = static_cast<QFocusEvent *>(event)->reason();
            if (reason == Qt::TabFocusReason || reason == Qt::BacktabFocusReason || reason == Qt::ShortcutFocusReason)
                setRing(true);
            break;
        }
        case QEvent::FocusOut:
            setRing(false);
            break;
        case QEvent::KeyPress:
            if (watched == view)
                setRing(true);
            break;
        case QEvent::MouseButtonPress:
            setRing(false);
            if (watched == view->viewport())
                track(static_cast<QMouseEvent *>(event)->pos(), true);
            break;
        case QEvent::MouseMove:
            if (watched == view->viewport())
                track(static_cast<QMouseEvent *>(event)->pos(), false);
            break;
        case QEvent::MouseButtonRelease:
            if (hovered)
                hovered->setPressed(false);
            if (watched == view->viewport()) {
                auto *mouse = static_cast<QMouseEvent *>(event);
                QListWidgetItem *item = mouse->button() == Qt::LeftButton ? view->itemAt(mouse->pos()) : nullptr;
                auto *card = item ? qobject_cast<DeviceCardWidget *>(view->itemWidget(item)) : nullptr;
                if (card && card->adbWifiRect().contains(card->mapFrom(view->viewport(), mouse->pos())))
                    card->requestAdbWifi();
            }
            break;
        case QEvent::Leave:
            if (watched == view->viewport())
                clearHover();
            break;
        case QEvent::Hide:
            if (watched == view->viewport())
                clearHover();
            break;
        default:
            break;
        }
        return false;
    }

private:
    void setRing(bool on)
    {
        if (view->property(kKeyFocusProperty).toBool() == on)
            return;
        view->setProperty(kKeyFocusProperty, on);
        view->viewport()->update();
    }

    void clearHover()
    {
        if (hovered) {
            hovered->setPressed(false);
            hovered->setHovered(false);
        }
        hovered.clear();
    }

    void track(const QPoint &pos, bool pressed)
    {
        QListWidgetItem *item = view->itemAt(pos);
        auto *card = item ? qobject_cast<DeviceCardWidget *>(view->itemWidget(item)) : nullptr;
        if (card != hovered.data()) {
            clearHover();
            hovered = card;
        }
        if (card) {
            card->setHovered(true, card->mapFrom(view->viewport(), pos));
            if (pressed)
                card->setPressed(true);
        }
    }

    QListWidget *view;
    QPointer<DeviceCardWidget> hovered;
};

QColor brandBase(const QColor &brand)
{
    // Unknown brand: graphite with a touch of the accent (the card never goes flat grey).
    if (!brand.isValid())
        return FupTheme::mix(QColor(0x3A, 0x3A, 0x3F), FupTheme::color(FupTheme::Token::Accent), 0.25);
    // Very light brands are darkened first so the white text keeps its contrast.
    if (brand.lightnessF() > 0.62)
        return FupTheme::mix(brand, Qt::black, 0.25);
    return brand;
}

QPixmap whiteLogo(const QPixmap &logo)
{
    if (logo.isNull())
        return logo;
    QPixmap out(logo.size());
    out.setDevicePixelRatio(logo.devicePixelRatio());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.drawPixmap(0, 0, logo);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(out.rect(), Qt::white);
    return out;
}

/// Dark pill with a glyph (optionally colored) and a caption text. Returns its width; draws only
/// when `p` is given. `x` is the left edge (or the right edge when `rightAligned`).
qreal chip(QPainter *p, qreal x, qreal y, const QString &glyph, const QColor &glyphColor, const QPixmap &logo,
           const QString &text, qreal maxWidth, bool rightAligned, qreal textAlpha = 1.0, qreal chipAlpha = 0.58)
{
    const qreal h = 24;
    const qreal gap = 5;
    const qreal padX = 9;
    QFont font = FupTheme::font(FupTheme::Role::Caption);
    const QFontMetricsF fm(font);
    const qreal iconSide = logo.isNull() ? 13 : 14;
    const bool hasIcon = !glyph.isEmpty() || !logo.isNull();
    qreal textWidth = text.isEmpty() ? 0 : fm.horizontalAdvance(text);
    qreal width = padX * 2 + (hasIcon ? iconSide : 0) + (hasIcon && !text.isEmpty() ? gap : 0) + textWidth;
    if (width > maxWidth) {
        textWidth = qMax<qreal>(0, textWidth - (width - maxWidth));
        width = maxWidth;
    }
    if (!p)
        return width;
    const qreal left = rightAligned ? x - width : x;
    const QRectF rect(left, y, width, h);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(0, 0, 0, qRound(255 * (FupTheme::highContrast() ? 1.0 : chipAlpha))));
    p->drawRoundedRect(rect, h / 2, h / 2);
    qreal cursor = left + padX;
    if (!logo.isNull()) {
        const qreal ratio = logo.devicePixelRatio();
        const QSizeF logical = QSizeF(logo.size()) / ratio;
        const qreal scale = qMin(iconSide / logical.height(), 40.0 / logical.width());
        const QSizeF drawn = logical * scale;
        p->drawPixmap(QRectF(cursor, y + (h - drawn.height()) / 2, drawn.width(), drawn.height()), logo,
                      QRectF(logo.rect()));
        cursor += drawn.width() + gap;
    } else if (!glyph.isEmpty()) {
        const QPixmap g = FupIcon::pixmap(glyph, int(iconSide), glyphColor, p->device()->devicePixelRatioF());
        p->drawPixmap(QPointF(cursor, y + (h - iconSide) / 2), g);
        cursor += iconSide + gap;
    }
    if (!text.isEmpty()) {
        p->setFont(font);
        p->setPen(FupTheme::withAlpha(Qt::white, textAlpha));
        const QString shown = fm.elidedText(text, Qt::ElideRight, textWidth + 0.5);
        p->drawText(QRectF(cursor, y, width - (cursor - left) - padX + 1, h), Qt::AlignVCenter | Qt::AlignLeft, shown);
    }
    return width;
}

void shadowText(QPainter *p, const QRectF &rect, int flags, const QString &text, const QColor &color)
{
    p->setPen(QColor(0, 0, 0, 90));
    p->drawText(rect.translated(0, 1), flags, text);
    p->setPen(color);
    p->drawText(rect, flags, text);
}
} // namespace

DeviceCardWidget::DeviceCardWidget(QWidget *parent) : QWidget(parent)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setFixedHeight(kHeight);

    selection = new SpringAnimation(this);
    hover = new SpringAnimation(this);
    press = new SpringAnimation(this, springs::Press);
    press->setValue(1.0);
    // Scales and the image zoom jump with reduced motion instead of fading.
    hover->setJumpWhenReduced(true);
    press->setJumpWhenReduced(true);
    connect(selection, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(hover, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(press, &SpringAnimation::valueChanged, this, qOverload<>(&QWidget::update));
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
}

QRectF DeviceCardWidget::bodyRectFor(const QRectF &itemRect)
{
    return itemRect.adjusted(kSideMargin, kVerticalMargin, -kSideMargin, -kVerticalMargin);
}

void DeviceCardWidget::installListStyle(QListWidget *list)
{
    if (list == nullptr || list->property("fupRowStyle").toBool())
        return;
    list->setProperty("fupRowStyle", true);
    list->setFrameShape(QFrame::NoFrame);
    list->setSpacing(0);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->viewport()->setAutoFillBackground(false);
    list->setAutoFillBackground(false);
    list->setItemDelegate(new RowDelegate(list));
    new ListWatcher(list);
}

QColor DeviceCardWidget::brandColor(const QString &brandId)
{
    static const QHash<QString, QColor> colors = {
        {QStringLiteral("samsung"), QColor(0x14, 0x28, 0xA0)}, {QStringLiteral("google"), QColor(0x42, 0x85, 0xF4)},
        {QStringLiteral("xiaomi"), QColor(0xFF, 0x69, 0x00)},  {QStringLiteral("oneplus"), QColor(0xEB, 0x00, 0x28)},
        {QStringLiteral("motorola"), QColor(0x2A, 0x5B, 0xD7)}, {QStringLiteral("sony"), QColor(0x2B, 0x2B, 0x30)},
        {QStringLiteral("huawei"), QColor(0xCF, 0x0A, 0x2C)},  {QStringLiteral("honor"), QColor(0x0F, 0x6C, 0xF5)},
        {QStringLiteral("oppo"), QColor(0x1D, 0x8F, 0x5A)},    {QStringLiteral("realme"), QColor(0xFF, 0xC9, 0x15)},
        {QStringLiteral("vivo"), QColor(0x41, 0x5F, 0xFF)},    {QStringLiteral("nothing"), QColor(0x4A, 0x1C, 0x20)},
        {QStringLiteral("asus"), QColor(0x00, 0x53, 0x9B)},    {QStringLiteral("nokia"), QColor(0x12, 0x41, 0x91)},
        {QStringLiteral("lenovo"), QColor(0xE2, 0x23, 0x1A)},  {QStringLiteral("zte"), QColor(0x00, 0x6C, 0xD9)},
        {QStringLiteral("tcl"), QColor(0xE6, 0x00, 0x12)},     {QStringLiteral("lg"), QColor(0xA5, 0x00, 0x34)},
    };
    return colors.value(brandId);
}

DeviceCardWidget::StateStyle DeviceCardWidget::stateStyle(const DeviceInfoSnapshot &snapshot)
{
    using Tone = FupBadge::Tone;
    if (!snapshot.connected)
        return {tr("Offline", "cc.conn.offline"), Tone::Neutral, QStringLiteral("cloud-off")};
    if (snapshot.pairingPending)
        return {tr("Pairing...", "cc.paired.pending"), Tone::Accent, QStringLiteral("refresh")};
    if (!snapshot.companionInstalled)
        return {tr("Not installed", "cc.app.missing"), Tone::Warning, QStringLiteral("alert")};
    if (snapshot.legacyApp)
        return {tr("Old app", "cc.paired.legacy"), Tone::Warning, QStringLiteral("alert")};
    if (snapshot.paired)
        return {tr("Paired", "cc.paired.yes"), Tone::Success, QStringLiteral("check-circle")};
    return {tr("Not paired", "cc.paired.no"), Tone::Warning, QStringLiteral("alert")};
}

QString DeviceCardWidget::connectionText(const DeviceInfoSnapshot &snapshot)
{
    if (!snapshot.connected)
        return tr("Offline", "cc.conn.offline");
    switch (snapshot.transport) {
    case DeviceInfoSnapshot::Transport::Usb: return tr("USB", "cc.conn.usb");
    case DeviceInfoSnapshot::Transport::Tcp: return tr("adb Wi-Fi", "cc.conn.adbwifi");
    case DeviceInfoSnapshot::Transport::Link: return tr("Wi-Fi (no adb)", "cc.conn.link");
    case DeviceInfoSnapshot::Transport::None: break;
    }
    return tr("Offline", "cc.conn.offline");
}

QString DeviceCardWidget::pairingText(const DeviceInfoSnapshot &snapshot)
{
    if (snapshot.pairingPending)
        return tr("Pairing...", "cc.paired.pending");
    if (snapshot.legacyApp)
        return tr("Old app", "cc.paired.legacy");
    return snapshot.paired ? tr("Paired", "cc.paired.yes") : tr("Not paired", "cc.paired.no");
}

QString DeviceCardWidget::appText(const DeviceInfoSnapshot &snapshot)
{
    if (!snapshot.connected)
        return tr("Unknown (offline)", "cc.app.unknown");
    if (!snapshot.companionInstalled)
        return tr("Not installed", "cc.app.missing");
    if (snapshot.companionVersion.isEmpty())
        return tr("Installed", "cc.app.installed.plain");
    return tr("Installed · version %1", "cc.app.installed").arg(snapshot.companionVersion);
}

QString DeviceCardWidget::lastSeenText(const DeviceInfoSnapshot &snapshot, const QDateTime &lastSeen)
{
    if (snapshot.connected)
        return tr("Now", "cc.seen.now");
    if (!lastSeen.isValid())
        return tr("Never", "cc.seen.never");
    const QLocale locale;
    if (lastSeen.date() == QDate::currentDate())
        return tr("Today at %1", "cc.seen.today").arg(locale.toString(lastSeen.time(), QLocale::ShortFormat));
    return tr("Last seen %1", "cc.seen.date").arg(locale.toString(lastSeen.date(), QLocale::ShortFormat));
}

QString DeviceCardWidget::compactLastSeenText(const DeviceInfoSnapshot &snapshot, const QDateTime &lastSeen)
{
    if (snapshot.connected)
        return tr("Now", "cc.seen.now");
    if (!lastSeen.isValid())
        return tr("Never", "cc.seen.never");
    const QLocale locale;
    if (lastSeen.date() == QDate::currentDate())
        return tr("Today %1", "cc.seen.today.short").arg(locale.toString(lastSeen.time(), QLocale::ShortFormat));
    // Same year: day and month only; older: the short date with its year.
    const QString day = lastSeen.date().year() == QDate::currentDate().year()
                            ? locale.toString(lastSeen.date(), QStringLiteral("d MMM"))
                            : locale.toString(lastSeen.date(), QLocale::ShortFormat);
    return tr("Seen %1", "cc.seen.short").arg(day);
}

QString DeviceCardWidget::accessibleSummary(const DeviceInfoSnapshot &snapshot, const QString &name,
                                            const QDateTime &lastSeen)
{
    return tr("%1, %2, %3, %4", "cc.card.name")
        .arg(name, connectionText(snapshot), pairingText(snapshot), lastSeenText(snapshot, lastSeen));
}

void DeviceCardWidget::setContent(const DeviceInfoSnapshot &snapshot, const QString &nameArg, const QPixmap &,
                                  const QDateTime &lastSeen)
{
    const bool wasOffline = offline;
    snap = snapshot;
    name = nameArg;
    seen = lastSeen;
    offline = !snapshot.connected;
    if (offline != wasOffline)
        rebuildGray();
    setToolTip(name);
    setAccessibleName(accessibleSummary(snapshot, name, lastSeen));
    update();
}

void DeviceCardWidget::setBackdrop(const QImage &image, const QColor &brandColorArg, const QPixmap &logoArg,
                                   const QString &brandNameArg)
{
    // Pre-scaled once: wallpapers are 800 px, the card is far smaller.
    wallpaper = image.isNull() ? QImage()
                               : image.scaled(QSize(int(qMax(image.width() / 2, 480)), int(qMax(image.height() / 2, 480))),
                                              Qt::KeepAspectRatio, Qt::SmoothTransformation);
    if (!image.isNull() && image.width() <= 480)
        wallpaper = image;
    brand = brandColorArg;
    logo = whiteLogo(logoArg);
    brandName = brandNameArg;
    rebuildGray();
    update();
}

void DeviceCardWidget::rebuildGray()
{
    wallpaperGray = QImage();
    if (offline && !wallpaper.isNull())
        wallpaperGray = wallpaper.convertToFormat(QImage::Format_Grayscale8);
}

void DeviceCardWidget::setSelected(bool value)
{
    if (selected == value)
        return;
    selected = value;
    if (isVisible())
        selection->animateTo(value ? 1.0 : 0.0);
    else
        selection->setValue(value ? 1.0 : 0.0);
    update();
}

void DeviceCardWidget::setHovered(bool value, const QPointF &pos)
{
    hoverPos = pos;
    const qreal target = value ? 1.0 : 0.0;
    if (hover->target() != target)
        hover->animateTo(target);
    else if (value && !FupTheme::reducedMotion())
        update(); // parallax follows the pointer
    if (!value && press->target() != 1.0)
        press->animateTo(1.0);
}

void DeviceCardWidget::setPressed(bool value)
{
    if (value) {
        // Same frame as the mouse press (no spring on the way down), spring on the way back.
        press->setValue(kPressScale);
        press->animateTo(kPressScale);
        update();
    } else if (press->value() != 1.0 || press->target() != 1.0) {
        press->animateTo(1.0);
    }
}

QRectF DeviceCardWidget::adbWifiRect() const
{
    if (!snap.connected || snap.transport != DeviceInfoSnapshot::Transport::Link)
        return QRectF();
    const QRectF slot = bodyRectFor(rect());
    const qreal width = chip(nullptr, 0, 0, QStringLiteral("link"), Qt::white, QPixmap(), QString(), 100, true);
    const qreal chipY = slot.bottom() - kPad + 2 - 24;
    return QRectF(slot.right() - kPad - width, chipY, width, 24);
}

void DeviceCardWidget::requestAdbWifi()
{
    const QString id = snap.id;
    QTimer::singleShot(0, this, [this, id]() { emit adbWifiRequested(id); });
}

void DeviceCardWidget::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange || event->type() == QEvent::PaletteChange)
        update();
}

void DeviceCardWidget::paintBackdrop(QPainter *p, const QRectF &body, const QImage &image, const QColor &brandColorArg,
                                     bool offlineState, qreal zoom, const QPointF &shift)
{
    const bool dark = FupTheme::isDark();
    p->save();
    if (!image.isNull()) {
        // "Cover" crop, centered in x with the focus at 42 % of the height, zoomed and shifted for
        // the hover parallax.
        const qreal scale = qMax(body.width() / image.width(), body.height() / image.height()) * zoom;
        const qreal srcW = body.width() / scale, srcH = body.height() / scale;
        qreal srcX = (image.width() - srcW) / 2.0 - shift.x() / scale;
        qreal srcY = (image.height() - srcH) * 0.42 - shift.y() / scale;
        srcX = qBound<qreal>(0, srcX, image.width() - srcW);
        srcY = qBound<qreal>(0, srcY, image.height() - srcH);
        p->setRenderHint(QPainter::SmoothPixmapTransform, true);
        p->drawImage(body, image, QRectF(srcX, srcY, srcW, srcH));
        // Film: removes the brightness of a very light wallpaper.
        p->fillRect(body, QColor(0, 0, 0, dark ? 36 : 20));
        if (offlineState)
            p->fillRect(body, QColor(0, 0, 0, 26));
    } else {
        QColor base = brandBase(brandColorArg);
        if (offlineState) {
            const int g = qGray(base.rgb());
            base = FupTheme::mix(QColor(g, g, g), Qt::white, 0.14);
        }
        const qreal dim = dark ? 0.10 : 0.0;
        QLinearGradient lin(body.topLeft(), body.bottomRight());
        // A little lighter than the doc's 15 % / 55 % ramp: the scrim below is weaker on a
        // gradient (its brightness is known), so the card keeps the brand color instead of
        // turning black.
        lin.setColorAt(0, FupTheme::mix(FupTheme::mix(base, Qt::white, 0.08), Qt::black, dim));
        lin.setColorAt(1, FupTheme::mix(FupTheme::mix(base, Qt::black, 0.38), Qt::black, dim));
        p->fillRect(body, lin);
        // Soft highlight: a radial wash at 25 % x, 20 % y.
        const qreal radius = qMax(body.width(), body.height()) * 0.70;
        QRadialGradient glow(body.left() + body.width() * 0.25, body.top() + body.height() * 0.20, radius);
        glow.setColorAt(0, QColor(255, 255, 255, offlineState ? 18 : 30));
        glow.setColorAt(1, QColor(255, 255, 255, 0));
        p->fillRect(body, glow);
    }
    // Scrim: clear down to 28 % of the height, 0.60 at 50 %, 0.72 at the bottom (0.80 in high
    // contrast, 0.68 offline): AA for the white text on the brightest wallpaper.
    // The doc's worst case is a pure white wallpaper; a brand gradient has a known brightness, so its
    // scrim is lighter (text on it measures above 4.5:1 for every catalog brand).
    const qreal known = image.isNull() ? 0.6 : 1.0;
    const qreal bottom = FupTheme::highContrast() ? 0.86 : (offlineState ? 0.80 : 0.74) * known;
    const qreal mid = FupTheme::highContrast() ? 0.80 : 0.60 * known;
    QLinearGradient scrim(body.topLeft(), body.bottomLeft());
    scrim.setColorAt(0, QColor(0, 0, 0, 0));
    scrim.setColorAt(0.28, QColor(0, 0, 0, 0));
    scrim.setColorAt(0.50, QColor(0, 0, 0, qRound(255 * mid)));
    scrim.setColorAt(1, QColor(0, 0, 0, qRound(255 * bottom)));
    p->fillRect(body, scrim);
    p->restore();
}

void DeviceCardWidget::paintEvent(QPaintEvent *)
{
    using T = FupTheme::Token;
    const bool reduced = FupTheme::reducedMotion();
    const qreal sel = qBound<qreal>(0.0, selection->value(), 1.0);
    const qreal hov = reduced ? qRound(hover->value()) : qBound<qreal>(0.0, hover->value(), 1.0);
    const qreal pressed = press->value();
    const bool dark = FupTheme::isDark();

    const QRectF slot = bodyRectFor(rect());
    // Scale around the center: hover grows 1.5 %, press shrinks to 0.97.
    const qreal scale = (1.0 + kHoverScale * hov) * pressed;
    QRectF body(0, 0, slot.width() * scale, slot.height() * scale);
    body.moveCenter(slot.center());

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    // Shadow: e1 at rest, e2 fades in on hover.
    FupShadow::paint(&p, body, kRadius, FupTheme::Elevation::E1);
    if (hov > 0.01) {
        p.setOpacity(hov);
        FupShadow::paint(&p, body, kRadius, FupTheme::Elevation::E2);
        p.setOpacity(1.0);
    }

    // Selection: accent ring a little outside the card plus a faint glow, faded with its spring.
    if (sel > 0.001) {
        const bool active = window()->isActiveWindow();
        const QColor ring = FupTheme::highContrast()
                                ? FupTheme::color(T::Label)
                                : (active ? FupTheme::color(T::Accent) : FupTheme::withAlpha(FupTheme::color(T::Label), 0.35));
        p.save();
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 3; ++i) {
            QColor glow = ring;
            glow.setAlphaF(0.07 * sel * (3 - i) / 3.0);
            p.setPen(QPen(glow, 1.5));
            p.drawRoundedRect(body.adjusted(-3.5 - i * 1.4, -3.5 - i * 1.4, 3.5 + i * 1.4, 3.5 + i * 1.4),
                              kRadius + 3.5 + i * 1.4, kRadius + 3.5 + i * 1.4);
        }
        QColor edge = ring;
        edge.setAlphaF(edge.alphaF() * sel);
        p.setPen(QPen(edge, FupTheme::highContrast() ? 3.0 : 2.5));
        p.drawRoundedRect(body.adjusted(-2.5, -2.5, 2.5, 2.5), kRadius + 2.5, kRadius + 2.5);
        p.restore();
    }

    // Backdrop, clipped to the rounded body.
    QPainterPath clip;
    clip.addRoundedRect(body, kRadius, kRadius);
    p.save();
    p.setClipPath(clip);
    const QImage &image = offline && !wallpaperGray.isNull() ? wallpaperGray : wallpaper;
    const qreal zoom = reduced ? 1.0 : 1.0 + kZoom * hov;
    QPointF shift;
    if (!reduced && hov > 0.01) {
        const QPointF d((hoverPos.x() - slot.center().x()) / (slot.width() / 2),
                        (hoverPos.y() - slot.center().y()) / (slot.height() / 2));
        shift = QPointF(qBound(-1.0, d.x(), 1.0) * -kParallax * hov, qBound(-1.0, d.y(), 1.0) * -kParallax * hov);
    }
    paintBackdrop(&p, body, image, brand, offline, zoom, shift);
    p.restore();

    // Hairline border: separator in light, white 10 % in dark.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(dark ? QColor(255, 255, 255, 26) : QColor(0, 0, 0, 36), FupTheme::highContrast() ? 2.0 : 1.0));
    p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), kRadius - 0.5, kRadius - 0.5);

    // ---- Content (laid out in the body, text scaled with it by the transform below).
    p.save();
    p.translate(body.center());
    p.scale(body.width() / slot.width(), body.height() / slot.height());
    p.translate(-slot.center());

    // Top row: brand chip (left) and connection chip (right).
    const qreal top = slot.top() + 12;
    const qreal innerLeft = slot.left() + kPad;
    const qreal innerRight = slot.right() - kPad;
    const qreal innerWidth = innerRight - innerLeft;
    qreal rightWidth = 0;
    if (snap.connected && snap.transport != DeviceInfoSnapshot::Transport::None) {
        const bool usb = snap.transport == DeviceInfoSnapshot::Transport::Usb;
        const QString chipText = usb ? tr("USB", "cc.conn.usb")
                                 : snap.transport == DeviceInfoSnapshot::Transport::Tcp ? tr("adb Wi-Fi", "cc.conn.adbwifi.short")
                                                                                        : tr("Wi-Fi", "cc.conn.wifi.short");
        rightWidth = chip(&p, innerRight, top, usb ? QStringLiteral("usb-cable") : QStringLiteral("wifi"), Qt::white,
                          QPixmap(), chipText, innerWidth * 0.5, true);
    }
    const QString brandText = brandName;
    chip(&p, innerLeft, top, logo.isNull() ? QStringLiteral("phone") : QString(), Qt::white, logo, brandText,
         innerWidth - rightWidth - 8, false);

    // Bottom block: name, id, status chip.
    const StateStyle style = stateStyle(snap);
    const qreal chipH = 24;
    const qreal chipY = slot.bottom() - kPad + 2 - chipH;
    QFont idFont = FupTheme::font(FupTheme::Role::Callout);
    const QFontMetricsF idMetrics(idFont);
    const qreal idH = qCeil(idMetrics.height());
    const qreal idY = chipY - 7 - idH;
    QFont nameFont = FupTheme::font(FupTheme::Role::Title);
    const QFontMetricsF nameMetrics(nameFont);
    const qreal nameH = qCeil(nameMetrics.height());
    const qreal nameY = idY - 1 - nameH;

    p.setFont(nameFont);
    const QColor titleColor = FupTheme::withAlpha(Qt::white, offline ? 0.9 : 1.0);
    shadowText(&p, QRectF(innerLeft, nameY, innerWidth, nameH), Qt::AlignLeft | Qt::AlignVCenter,
               nameMetrics.elidedText(name, Qt::ElideRight, innerWidth), titleColor);

    p.setFont(idFont);
    shadowText(&p, QRectF(innerLeft, idY, innerWidth, idH), Qt::AlignLeft | Qt::AlignVCenter,
               idMetrics.elidedText(snap.id, Qt::ElideMiddle, innerWidth), FupTheme::withAlpha(Qt::white, 0.85));

    QColor glyph = Qt::white;
    switch (style.tone) {
    case FupBadge::Tone::Success: glyph = FupTheme::color(T::Success); break;
    case FupBadge::Tone::Warning: glyph = FupTheme::color(T::Warning); break;
    case FupBadge::Tone::Danger: glyph = FupTheme::color(T::Danger); break;
    case FupBadge::Tone::Accent: glyph = FupTheme::color(T::Accent).lighter(135); break;
    case FupBadge::Tone::Neutral: break;
    }
    const QRectF linkRect = adbWifiRect();
    const qreal stateWidth = chip(&p, innerLeft, chipY, style.icon, glyph, QPixmap(), style.text,
                                  linkRect.isEmpty() ? innerWidth : innerWidth - linkRect.width() - 8, false);
    if (!linkRect.isEmpty())
        chip(&p, linkRect.right(), linkRect.top(), QStringLiteral("link"), Qt::white, QPixmap(), QString(), linkRect.width(),
             true, 1.0, 0.72);
    // Offline: the last connection, in white 70 %, next to the chip.
    if (offline) {
        const QString last = compactLastSeenText(snap, seen);
        const QFont captionFont = FupTheme::font(FupTheme::Role::Caption);
        p.setFont(captionFont);
        const QFontMetricsF cm(captionFont);
        const qreal room = innerWidth - stateWidth - 10;
        if (room > 24)
            shadowText(&p, QRectF(innerLeft + stateWidth + 10, chipY, room, chipH), Qt::AlignLeft | Qt::AlignVCenter,
                       cm.elidedText(last, Qt::ElideRight, room), FupTheme::withAlpha(Qt::white, 0.78));
    }
    p.restore();
}

// ---------------------------------------------------------------- DeviceSurface

DeviceSurface::DeviceSurface(FupTheme::Token tokenArg, QWidget *parent) : QWidget(parent), token(tokenArg)
{
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
}

void DeviceSurface::setEdges(Qt::Edges value)
{
    edges = value;
    update();
}

void DeviceSurface::setTransparent(bool value)
{
    if (transparentFill == value)
        return;
    transparentFill = value;
    update();
}

void DeviceSurface::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    if (!transparentFill) {
        p.fillRect(rect(), FupTheme::color(token));
    } else {
        // Light wash over the native material: if the effect view ever fails to draw, the
        // sidebar still has a body instead of showing the desktop through.
        QColor wash = FupTheme::color(token);
        wash.setAlphaF(0.40);
        p.fillRect(rect(), wash);
    }
    if (!edges)
        return;
    p.setPen(QPen(FupTheme::color(FupTheme::Token::Separator), 1.0));
    const qreal w = width(), h = height();
    if (edges & Qt::RightEdge)
        p.drawLine(QPointF(w - 0.5, 0), QPointF(w - 0.5, h));
    if (edges & Qt::LeftEdge)
        p.drawLine(QPointF(0.5, 0), QPointF(0.5, h));
    if (edges & Qt::BottomEdge)
        p.drawLine(QPointF(0, h - 0.5), QPointF(w, h - 0.5));
    if (edges & Qt::TopEdge)
        p.drawLine(QPointF(0, 0.5), QPointF(w, 0.5));
}

// ---------------------------------------------------------------- DeviceHeaderSurface

DeviceHeaderSurface::DeviceHeaderSurface(QWidget *parent) : QWidget(parent)
{
    connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
}

void DeviceHeaderSurface::setWash(const QColor &color)
{
    wash = color;
    update();
}

void DeviceHeaderSurface::paintEvent(QPaintEvent *)
{
    using T = FupTheme::Token;
    const int m = FupShadow::margin(FupTheme::Elevation::E1);
    const QRectF body = QRectF(rect()).adjusted(m, m / 2.0, -m, -m);
    constexpr qreal radius = 16;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    FupShadow::paint(&p, body, radius, FupTheme::Elevation::E1);
    QPainterPath clip;
    clip.addRoundedRect(body, radius, radius);
    p.save();
    p.setClipPath(clip);
    p.fillRect(body, FupTheme::color(T::SecondaryBackground));
    if (wash.isValid() && !FupTheme::highContrast()) {
        const qreal reach = qMax(body.width() * 0.55, 240.0);
        QRadialGradient g(body.left() + 40, body.top() + body.height() * 0.5, reach);
        g.setColorAt(0, FupTheme::withAlpha(wash, FupTheme::isDark() ? 0.26 : 0.18));
        g.setColorAt(1, FupTheme::withAlpha(wash, 0.0));
        p.fillRect(body, g);
    }
    p.restore();
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(FupTheme::color(T::Separator), FupTheme::highContrast() ? 2.0 : 1.0));
    p.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), radius - 0.5, radius - 0.5);
    FupShadow::paintRim(&p, body, radius);
}

// ---------------------------------------------------------------- DeviceEmptyState

namespace {
/// Glyph on a soft accent disc.
class EmptyDisc : public QWidget
{
public:
    EmptyDisc(const QString &glyphName, QWidget *parent) : QWidget(parent), glyph(glyphName)
    {
        setFixedSize(84, 84);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        connect(FupTheme::instance(), &FupTheme::themeChanged, this, qOverload<>(&QWidget::update));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const QColor accent = FupTheme::color(FupTheme::Token::Accent);
        QRadialGradient g(rect().center(), width() * 0.8);
        g.setColorAt(0, FupTheme::withAlpha(accent, FupTheme::isDark() ? 0.34 : 0.24));
        g.setColorAt(1, FupTheme::withAlpha(accent, FupTheme::isDark() ? 0.16 : 0.10));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(rect());
        const QPixmap pm = FupIcon::pixmap(glyph, 36, FupTheme::color(FupTheme::Token::AccentText), devicePixelRatioF());
        p.drawPixmap(QPointF(width() / 2.0 - 18, height() / 2.0 - 18), pm);
    }

private:
    QString glyph;
};
} // namespace

DeviceEmptyState::DeviceEmptyState(const QString &glyphName, const QString &title, const QString &body,
                                   const QString &actionText, QWidget *parent)
    : QWidget(parent)
{
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(20, 0, 20, 0);
    column->setSpacing(6);
    column->addStretch(2);
    column->addWidget(new EmptyDisc(glyphName, this), 0, Qt::AlignHCenter);
    column->addSpacing(8);
    if (!title.isEmpty()) {
        auto *titleLabel = new FupLabel(title, FupTheme::Role::Title, this);
        titleLabel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
        titleLabel->setWordWrap(true);
        column->addWidget(titleLabel);
    }
    bodyLabel = new FupLabel(body, FupTheme::Role::Body, this);
    bodyLabel->setToken(FupTheme::Token::SecondaryLabel);
    bodyLabel->setAlignment(Qt::AlignHCenter | Qt::AlignVCenter);
    bodyLabel->setWordWrap(true);
    column->addWidget(bodyLabel);
    if (!actionText.isEmpty()) {
        column->addSpacing(12);
        auto *button = new FupButton(actionText, FupButton::Variant::Primary, this);
        button->setSize(FupButton::Size::Large);
        button->setIconName(QStringLiteral("phone"));
        connect(button, &FupButton::clicked, this, &DeviceEmptyState::actionRequested);
        column->addWidget(button, 0, Qt::AlignHCenter);
    }
    column->addStretch(3);
}

void DeviceEmptyState::setBody(const QString &body)
{
    if (bodyLabel != nullptr)
        bodyLabel->setText(body);
}

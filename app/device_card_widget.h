#ifndef DEVICE_CARD_WIDGET_H
#define DEVICE_CARD_WIDGET_H

#include "ui/fup_badge.h"

#include <QColor>
#include <QDateTime>
#include <QImage>
#include <QPixmap>
#include <QPointF>
#include <QString>
#include <QWidget>

class FupButton;
class FupLabel;
class MacMaterial;
class QPainter;
class QListWidget;
class SpringAnimation;

/// State of one device as the Control center shows it. The center never talks to adb: the
/// integration builds these from Device / DevicesManager and pushes them in.
struct DeviceInfoSnapshot
{
    /// Usb: cable. Tcp: adb over Wi-Fi. Link: only the FUP Wi-Fi link, there is no adb.
    enum class Transport { None, Usb, Tcp, Link };

    QString id;                       ///< adb serial
    QString modelHint;                ///< model reported by adb, used when the user never renamed it
    bool connected = false;           ///< live and ready right now
    Transport transport = Transport::None;
    bool paired = false;
    bool pairingPending = false;      ///< pairing in progress
    bool legacyApp = false;           ///< phone app too old for pairing
    bool companionInstalled = false;  ///< only meaningful while connected
    QString companionVersion;
    QDateTime lastSeen;               ///< invalid: the center falls back to DeviceProfiles::lastSeen
    bool hasHomeLauncher = false;     ///< the per-device Home launcher exists
    bool launchersSupported = true;   ///< platform can write native launchers
};

/// One device of the list, drawn as a large card (docs/design_control_center.md, section 2): the
/// device wallpaper (or the brand gradient when there is none) with a scrim that keeps the white
/// text at AA contrast, a brand chip, the connection chip, the name, the id and a status chip
/// (glyph and text together, never color alone). The card paints its own selection ring, hover
/// (spring scale, zoom and parallax of the image) and press (scale 0.97), all of them reduced to a
/// jump or a fade with reduced motion, so the list must not paint any: call installListStyle() on
/// the QListWidget that hosts the cards. Purely visual (it ignores the mouse so the list keeps
/// selection and focus; the list watcher feeds hover and press into setHovered/setPressed).
class DeviceCardWidget : public QWidget
{
    Q_OBJECT
public:
    /// Height of the list item (body 148 plus room for the shadow and the focus ring).
    static constexpr int kHeight = 172;
    static constexpr int kIconSize = 48;

    /// Text, tone and glyph of the status badge of a device: Offline, Pairing..., Not installed,
    /// Old app, Paired or Not paired. Shared with the detail panel.
    struct StateStyle
    {
        QString text;
        FupBadge::Tone tone = FupBadge::Tone::Neutral;
        QString icon;
    };

    explicit DeviceCardWidget(QWidget *parent = nullptr);

    /// `icon` is not drawn any more (the backdrop and the brand chip replace it); the parameter
    /// stays so existing callers keep compiling. Offline devices are shown in grey.
    void setContent(const DeviceInfoSnapshot &snapshot, const QString &name, const QPixmap &icon,
                    const QDateTime &lastSeen);
    /// Backdrop of the card: `wallpaper` (may be null), the brand color used for the gradient
    /// fallback (invalid: neutral graphite), the brand logo (may be null) and the brand name for
    /// the chip (may be empty).
    void setBackdrop(const QImage &wallpaper, const QColor &brandColor, const QPixmap &logo,
                     const QString &brandName);
    /// The row draws its own highlight; `selected` animates it (a jump while hidden or with
    /// reduced motion).
    void setSelected(bool selected);
    /// Pointer feedback fed by the list watcher (the card itself never receives the mouse).
    /// `pos` is in card coordinates.
    void setHovered(bool hovered, const QPointF &pos = QPointF());
    void setPressed(bool pressed);

    /// Small "link adb" button of a phone that is only linked over FUP Wi-Fi (no adb). Rectangle in
    /// card coordinates (empty when the card does not show it); the list watcher hit-tests it.
    QRectF adbWifiRect() const;
    /// Emits adbWifiRequested for this card's device (after the event that triggered it returned).
    void requestAdbWifi();

signals:
    void adbWifiRequested(const QString &id);

public:
    /// Base color of a brand id of brand_catalog (aproximate, see the design doc); invalid for
    /// unknown brands.
    static QColor brandColor(const QString &brandId);

    static StateStyle stateStyle(const DeviceInfoSnapshot &snapshot);
    static QString connectionText(const DeviceInfoSnapshot &snapshot);
    static QString pairingText(const DeviceInfoSnapshot &snapshot);
    static QString appText(const DeviceInfoSnapshot &snapshot);
    static QString lastSeenText(const DeviceInfoSnapshot &snapshot, const QDateTime &lastSeen);
    /// Short form for the card footer, where the width is tight ("Seen 16 Dec", "Today 10:32").
    static QString compactLastSeenText(const DeviceInfoSnapshot &snapshot, const QDateTime &lastSeen);
    /// "Pixel 7, USB, Paired, connected now": the accessible name of the card.
    static QString accessibleSummary(const DeviceInfoSnapshot &snapshot, const QString &name, const QDateTime &lastSeen);

    /// Visual body of a card inside the item rectangle (the margin leaves room for the shadow, the
    /// selection ring and the hover growth).
    static QRectF bodyRectFor(const QRectF &itemRect);
    /// Paints the backdrop (wallpaper or gradient, film and scrim) of a card of the given size
    /// into `body` of `p`, already clipped by the caller. Also used by the detail header.
    static void paintBackdrop(QPainter *p, const QRectF &body, const QImage &wallpaper, const QColor &brandColor,
                              bool offline, qreal zoom = 1.0, const QPointF &shift = QPointF());
    /// Makes `list` host these cards: no style highlight, transparent viewport, no frame, hover and
    /// press forwarding, and the keyboard focus ring drawn around the current card (only after
    /// keyboard navigation). Idempotent.
    static void installListStyle(QListWidget *list);

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void rebuildGray();

    DeviceInfoSnapshot snap;
    QString name;
    QDateTime seen;
    QImage wallpaper;
    QImage wallpaperGray;
    QColor brand;
    QPixmap logo;
    QString brandName;
    SpringAnimation *selection;
    SpringAnimation *hover;
    SpringAnimation *press;
    QPointF hoverPos;
    bool offline = false;
    bool selected = false;
};

/// Flat area painted with a theme token, follows light/dark without palette plumbing. With
/// setTransparent(true) it paints nothing (a native material shows through) and only keeps the
/// optional hairline edges. The control center uses it for the sidebar (material or solid
/// fallback) and the detail pane.
class DeviceSurface : public QWidget
{
    Q_OBJECT
public:
    explicit DeviceSurface(FupTheme::Token token, QWidget *parent = nullptr);
    void setEdges(Qt::Edges edges);
    void setTransparent(bool transparent);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    FupTheme::Token token;
    Qt::Edges edges;
    bool transparentFill = false;
};

/// Raised banner of the detail pane: secondary background, hairline, shadow e1 and a soft wash of
/// the brand color in the top left corner. Children are laid out by the owner.
class DeviceHeaderSurface : public QWidget
{
    Q_OBJECT
public:
    explicit DeviceHeaderSurface(QWidget *parent = nullptr);
    /// Brand color of the wash (invalid: none).
    void setWash(const QColor &color);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QColor wash;
};

/// Empty state: glyph on a tinted disc, an optional title, a body and an optional primary action.
class DeviceEmptyState : public QWidget
{
    Q_OBJECT
public:
    DeviceEmptyState(const QString &glyph, const QString &title, const QString &body,
                     const QString &actionText, QWidget *parent = nullptr);

    /// Replaces the body text (e.g. when the list goes from empty to populated).
    void setBody(const QString &body);

signals:
    void actionRequested();

private:
    FupLabel *bodyLabel = nullptr;
};

#endif // DEVICE_CARD_WIDGET_H

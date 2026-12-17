#ifndef FUP_ICON_H
#define FUP_ICON_H

#include <QColor>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QString>

/// Monochrome template icons (SVG in the resource prefix :/fupui/icons/<name>.svg, 24 px grid,
/// 1.75 px stroke) tinted at run time. Never load a colored PNG for interface chrome.
namespace FupIcon {

/// Renders icon `name` at `size` logical px for `dpr` and tints it with `color`
/// (CompositionMode_SourceIn). Cached per (name, size, color, dpr). Unknown name gives a null pixmap.
QPixmap pixmap(const QString &name, int size, const QColor &color, qreal dpr = 1.0);

/// Same, as a QIcon with 1x/2x representations (for QAction/QToolButton).
QIcon icon(const QString &name, int size, const QColor &color);

/// True if the resource exists.
bool exists(const QString &name);

/// Pads `src` to a square (side = max(width, height), transparent background, image centered, no
/// stretching or cropping). `marginFraction` adds that fraction of the side as border on every
/// side (0.08 for launcher icons). Sources under 512 px are upscaled smoothly to 1024 when
/// `upscale` is true (before building .icns).
QImage padToSquare(const QImage &src, qreal marginFraction = 0.0, bool upscale = false);

}

#endif // FUP_ICON_H

#ifndef FUP_SHADOW_H
#define FUP_SHADOW_H

#include "fup_theme.h"

#include <QRectF>

class QPainter;

/// Drawn elevation shadows (no QGraphicsDropShadowEffect: slow and ugly on HiDPI). Each layer is a
/// blurred rounded rectangle rendered once into a nine-patch pixmap cached per (radius, blur,
/// alpha, devicePixelRatio) and stretched to any size.
namespace FupShadow {

/// Extra space around a widget body needed so the shadow of `level` is not clipped.
int margin(FupTheme::Elevation level);

/// Paints the shadow of `level` for a rounded rectangle `body` (logical coordinates of the
/// painter's device). In dark mode the alpha is raised and a 1 px light rim is added on top.
void paint(QPainter *p, const QRectF &body, qreal radius, FupTheme::Elevation level);

/// Dark mode only: 1 px light rim along the top edge (white 8 %), drawn AFTER the body fill so the
/// material "catches the light". No-op in light mode.
void paintRim(QPainter *p, const QRectF &body, qreal radius);

}

#endif // FUP_SHADOW_H

#ifndef MAC_MATERIAL_H
#define MAC_MATERIAL_H

#include "mac_effects.h"

#include <QMargins>
#include <QObject>
#include <QPointer>

class QWidget;

/// Binds a macOS NSVisualEffectView (vibrancy) to the area of a widget. It follows show / hide,
/// moves, resizes, palette changes (light / dark) and the system "Reduce transparency" switch.
/// On other platforms, or when the native view cannot be created, isActive() stays false and the
/// widget must paint its own solid surface.
///
/// Usage: create it as a child of `host` (it dies with it). The top-level window of `host` needs
/// Qt::WA_TranslucentBackground (set before its first show) for Blending::BehindWindow, and the
/// widget must leave the area transparent while isActive() is true.
class MacMaterial : public QObject
{
    Q_OBJECT
public:
    /// `inset` shrinks the covered area inside `host` (e.g. the transparent shadow margin).
    MacMaterial(QWidget *host, mac_effects::Material material,
                mac_effects::Blending blending = mac_effects::Blending::BehindWindow,
                int cornerRadius = 0, const QMargins &inset = QMargins());
    ~MacMaterial() override;

    /// True while a native material is visible behind the host's content.
    bool isActive() const { return m_active; }
    /// Re-reads the geometry; call after the host's layout changed without resize/move events.
    void sync();

signals:
    void activeChanged(bool active);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void ensure();
    void setActive(bool active);
    bool wanted() const;
    QRect region() const;
    void updateAppearance();
    void watchWindow();

    QPointer<QWidget> m_host;
    QPointer<QWidget> m_window;
    mac_effects::Material m_material;
    mac_effects::Blending m_blending;
    int m_radius;
    QMargins m_inset;
    int m_handle = -1;
    bool m_active = false;
};

#endif // MAC_MATERIAL_H

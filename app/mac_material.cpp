#include "mac_material.h"

#include <QEvent>
#include <QPointer>
#include <QTimer>
#include <QWidget>

MacMaterial::MacMaterial(QWidget *host, mac_effects::Material material,
                         mac_effects::Blending blending, int cornerRadius, const QMargins &inset)
    : QObject(host)
    , m_host(host)
    , m_material(material)
    , m_blending(blending)
    , m_radius(cornerRadius)
    , m_inset(inset)
{
    host->installEventFilter(this);
    watchWindow();
    QPointer<MacMaterial> self(this);
    mac_effects::observeAccessibility([self]() {
        if (self)
            self->sync();
    });
    if (host->isVisible())
        ensure();
}

MacMaterial::~MacMaterial()
{
    if (m_handle > 0)
        mac_effects::removeMaterial(m_handle);
}

void MacMaterial::watchWindow()
{
    QWidget *window = m_host ? m_host->window() : nullptr;
    if (window == m_window)
        return;
    if (m_window && m_window != m_host)
        m_window->removeEventFilter(this);
    m_window = window;
    if (m_window && m_window != m_host)
        m_window->installEventFilter(this);
}

bool MacMaterial::wanted() const
{
    return m_host && m_host->isVisible() && !mac_effects::reduceTransparency();
}

QRect MacMaterial::region() const
{
    if (!m_host)
        return QRect();
    const QPoint origin = m_host->mapTo(m_host->window(), QPoint(0, 0));
    return QRect(origin, m_host->size()).marginsRemoved(m_inset);
}

void MacMaterial::ensure()
{
    watchWindow();
    if (m_handle <= 0 && m_host && m_host->isVisible()) {
        m_handle = mac_effects::applyMaterial(m_host->window(), region(), m_material, m_blending,
                                              m_radius);
        updateAppearance();
    }
    sync();
}

void MacMaterial::sync()
{
    if (m_handle <= 0) {
        setActive(false);
        return;
    }
    const bool show = wanted();
    mac_effects::setMaterialVisible(m_handle, show);
    // Active only when the native view can really be drawn (attached, visible, non-empty, over a
    // translucent window); otherwise the host paints its fallback fill instead of staying
    // transparent. materialOnScreen() also re-attaches a view that lost its place.
    setActive(show && mac_effects::materialOnScreen(m_handle, region()));
}

void MacMaterial::setActive(bool active)
{
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged(active);
}

void MacMaterial::updateAppearance()
{
    if (m_handle <= 0 || !m_host)
        return;
    // FUP can run a theme different from the system one: derive the appearance from the palette
    // the widget actually paints with, so text and material always agree.
    const bool dark = m_host->palette().color(QPalette::Window).lightness() < 128;
    mac_effects::setMaterialAppearance(m_handle, dark ? 2 : 1);
}

bool MacMaterial::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Show:
    case QEvent::ParentChange:
        if (watched == m_host) {
            ensure();
            // The native window may finish attaching after the Show event: verify once it settled.
            QPointer<MacMaterial> self(this);
            QTimer::singleShot(0, this, [self]() { if (self) self->sync(); });
            QTimer::singleShot(250, this, [self]() { if (self) self->sync(); });
        }
        break;
    case QEvent::WindowActivate:
    case QEvent::WindowDeactivate:
    case QEvent::ScreenChangeInternal:
        if (watched == m_window)
            sync();
        break;
    case QEvent::Hide:
        if (watched == m_host)
            sync();
        break;
    case QEvent::Resize:
    case QEvent::Move:
        sync();
        break;
    case QEvent::PaletteChange:
    case QEvent::ThemeChange:
    case QEvent::ApplicationPaletteChange:
        if (watched == m_host)
            updateAppearance();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

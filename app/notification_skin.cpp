#include "notification_skin.h"

#include <QGuiApplication>

namespace notification_skin {

namespace {

QColor rgba(int r, int g, int b, int a = 255) { return QColor(r, g, b, a); }

QColor accentOf(const QPalette &palette)
{
    QColor c = palette.color(QPalette::Highlight);
    return c.isValid() ? c : QColor(0x0A, 0x84, 0xFF);
}

QColor readableOn(const QColor &background)
{
    return qGray(background.rgb()) > 150 ? QColor(0x11, 0x11, 0x11) : QColor(Qt::white);
}

/// Fills the accent entries from the palette: the same blue-ish system accent on every skin.
void withAccent(Colors &c, const QPalette &palette, bool dark)
{
    const QColor accent = accentOf(palette);
    c.primaryFill = accent;
    c.primaryHover = dark ? accent.lighter(112) : accent.darker(108);
    c.primaryText = readableOn(accent);
}

// ------------------------------------------------------------------------------------ colors

Colors ownColors(const QPalette &palette, bool dark)
{
    Colors c;
    c.fill = dark ? rgba(0x2B, 0x2D, 0x31) : rgba(0xFF, 0xFF, 0xFF);
    c.border = dark ? rgba(255, 255, 255, 36) : rgba(0, 0, 0, 30);
    c.title = dark ? rgba(0xF4, 0xF5, 0xF7) : rgba(0x14, 0x15, 0x17);
    c.text = dark ? rgba(0xD9, 0xDB, 0xDF) : rgba(0x2A, 0x2C, 0x30);
    c.secondary = dark ? rgba(0xA4, 0xA8, 0xB0) : rgba(0x62, 0x66, 0x6E);
    c.buttonFill = dark ? rgba(0x3A, 0x3D, 0x43) : rgba(0xF0, 0xF1, 0xF3);
    c.buttonHover = dark ? rgba(0x45, 0x48, 0x50) : rgba(0xE4, 0xE6, 0xEA);
    c.buttonPressed = dark ? rgba(0x31, 0x33, 0x38) : rgba(0xD8, 0xDB, 0xE0);
    c.buttonText = c.title;
    c.buttonBorder = Qt::transparent;
    c.closeHover = dark ? rgba(255, 255, 255, 30) : rgba(0, 0, 0, 22);
    c.inputFill = dark ? rgba(0x1E, 0x20, 0x23) : rgba(0xFF, 0xFF, 0xFF);
    c.inputBorder = dark ? rgba(255, 255, 255, 50) : rgba(0, 0, 0, 50);
    withAccent(c, palette, dark);
    return c;
}

Colors macColors(const QPalette &palette, bool dark)
{
    Colors c;
    // Translucent: the vibrancy shows through. Without it this fill is what is seen.
    c.fill = dark ? rgba(0x2A, 0x2A, 0x2C, 215) : rgba(0xF6, 0xF6, 0xF6, 225);
    c.border = dark ? rgba(255, 255, 255, 30) : rgba(0, 0, 0, 26);
    c.title = dark ? rgba(255, 255, 255, 235) : rgba(0, 0, 0, 220);
    c.text = dark ? rgba(255, 255, 255, 215) : rgba(0, 0, 0, 200);
    c.secondary = dark ? rgba(255, 255, 255, 135) : rgba(0, 0, 0, 120);
    c.buttonFill = dark ? rgba(255, 255, 255, 36) : rgba(0, 0, 0, 20);
    c.buttonHover = dark ? rgba(255, 255, 255, 54) : rgba(0, 0, 0, 32);
    c.buttonPressed = dark ? rgba(255, 255, 255, 28) : rgba(0, 0, 0, 44);
    c.buttonText = c.title;
    c.buttonBorder = Qt::transparent;
    c.closeHover = dark ? rgba(255, 255, 255, 40) : rgba(0, 0, 0, 28);
    c.inputFill = dark ? rgba(255, 255, 255, 22) : rgba(255, 255, 255, 170);
    c.inputBorder = dark ? rgba(255, 255, 255, 40) : rgba(0, 0, 0, 40);
    withAccent(c, palette, dark);
    return c;
}

Colors windowsColors(const QPalette &palette, bool dark)
{
    Colors c;
    c.fill = dark ? rgba(0x2C, 0x2C, 0x2C) : rgba(0xF7, 0xF7, 0xF7);
    c.border = dark ? rgba(255, 255, 255, 22) : rgba(0, 0, 0, 38);
    c.title = dark ? rgba(255, 255, 255) : rgba(0, 0, 0, 230);
    c.text = dark ? rgba(255, 255, 255, 235) : rgba(0, 0, 0, 205);
    c.secondary = dark ? rgba(255, 255, 255, 170) : rgba(0, 0, 0, 150);
    c.buttonFill = dark ? rgba(255, 255, 255, 18) : rgba(255, 255, 255);
    c.buttonHover = dark ? rgba(255, 255, 255, 30) : rgba(0xF3, 0xF3, 0xF3);
    c.buttonPressed = dark ? rgba(255, 255, 255, 12) : rgba(0xE8, 0xE8, 0xE8);
    c.buttonText = c.title;
    c.buttonBorder = dark ? rgba(255, 255, 255, 14) : rgba(0, 0, 0, 24);
    c.closeHover = dark ? rgba(255, 255, 255, 24) : rgba(0, 0, 0, 16);
    c.inputFill = dark ? rgba(255, 255, 255, 14) : rgba(255, 255, 255);
    c.inputBorder = dark ? rgba(255, 255, 255, 60) : rgba(0, 0, 0, 60);
    withAccent(c, palette, dark);
    return c;
}

Colors gnomeColors(const QPalette &palette, bool dark)
{
    Colors c;
    c.fill = dark ? rgba(0x30, 0x30, 0x30) : rgba(0xFA, 0xFA, 0xFA);
    c.border = dark ? rgba(255, 255, 255, 26) : rgba(0, 0, 0, 36);
    c.title = dark ? rgba(255, 255, 255) : rgba(0, 0, 0, 220);
    c.text = dark ? rgba(255, 255, 255, 235) : rgba(0, 0, 0, 205);
    c.secondary = dark ? rgba(255, 255, 255, 150) : rgba(0, 0, 0, 140);
    c.buttonFill = dark ? rgba(255, 255, 255, 24) : rgba(0, 0, 0, 14);
    c.buttonHover = dark ? rgba(255, 255, 255, 38) : rgba(0, 0, 0, 24);
    c.buttonPressed = dark ? rgba(255, 255, 255, 14) : rgba(0, 0, 0, 36);
    c.buttonText = c.title;
    c.buttonBorder = Qt::transparent;
    c.closeHover = dark ? rgba(255, 255, 255, 30) : rgba(0, 0, 0, 20);
    c.inputFill = dark ? rgba(255, 255, 255, 18) : rgba(255, 255, 255);
    c.inputBorder = dark ? rgba(255, 255, 255, 40) : rgba(0, 0, 0, 40);
    withAccent(c, palette, dark);
    return c;
}

Colors kdeColors(const QPalette &palette, bool dark)
{
    Colors c;
    c.fill = dark ? rgba(0x23, 0x26, 0x29) : rgba(0xFC, 0xFC, 0xFC);
    c.border = dark ? rgba(0x4D, 0x4D, 0x4D) : rgba(0xBC, 0xBE, 0xC0);
    c.title = dark ? rgba(0xEF, 0xF0, 0xF1) : rgba(0x23, 0x26, 0x29);
    c.text = c.title;
    c.secondary = dark ? rgba(0xA1, 0xA9, 0xB1) : rgba(0x6B, 0x6E, 0x71);
    c.buttonFill = dark ? rgba(0x31, 0x36, 0x3B) : rgba(0xEF, 0xF0, 0xF1);
    c.buttonHover = dark ? rgba(0x3B, 0x41, 0x47) : rgba(0xE4, 0xE5, 0xE7);
    c.buttonPressed = dark ? rgba(0x2A, 0x2E, 0x32) : rgba(0xD5, 0xD7, 0xD9);
    c.buttonText = c.title;
    c.buttonBorder = dark ? rgba(0x4D, 0x4D, 0x4D) : rgba(0xBC, 0xBE, 0xC0);
    c.closeHover = dark ? rgba(255, 255, 255, 26) : rgba(0, 0, 0, 20);
    c.inputFill = dark ? rgba(0x1B, 0x1E, 0x20) : rgba(255, 255, 255);
    c.inputBorder = dark ? rgba(0x4D, 0x4D, 0x4D) : rgba(0xBC, 0xBE, 0xC0);
    withAccent(c, palette, dark);
    return c;
}

Colors androidColors(const QPalette &palette, bool dark)
{
    Colors c;
    // Material 3 surface container.
    c.fill = dark ? rgba(0x2B, 0x29, 0x30) : rgba(0xF3, 0xED, 0xF7);
    c.border = Qt::transparent;
    c.title = dark ? rgba(0xE6, 0xE0, 0xE9) : rgba(0x1D, 0x1B, 0x20);
    c.text = dark ? rgba(0xCA, 0xC4, 0xD0) : rgba(0x49, 0x45, 0x4F);
    c.secondary = dark ? rgba(0xCA, 0xC4, 0xD0) : rgba(0x49, 0x45, 0x4F);
    withAccent(c, palette, dark);
    c.buttonFill = Qt::transparent;
    c.buttonHover = dark ? rgba(0xD0, 0xBC, 0xFF, 30) : rgba(0x67, 0x50, 0xA4, 26);
    c.buttonPressed = dark ? rgba(0xD0, 0xBC, 0xFF, 50) : rgba(0x67, 0x50, 0xA4, 44);
    c.buttonText = dark ? rgba(0xD0, 0xBC, 0xFF) : rgba(0x67, 0x50, 0xA4);
    c.buttonBorder = Qt::transparent;
    c.closeHover = dark ? rgba(255, 255, 255, 26) : rgba(0, 0, 0, 20);
    c.inputFill = dark ? rgba(0x21, 0x1F, 0x26) : rgba(0xFF, 0xFF, 0xFF);
    c.inputBorder = dark ? rgba(0x93, 0x8F, 0x99) : rgba(0x79, 0x74, 0x7E);
    c.primaryFill = c.buttonText;
    c.primaryText = dark ? rgba(0x38, 0x1E, 0x72) : rgba(0xFF, 0xFF, 0xFF);
    c.primaryHover = c.primaryFill.lighter(110);
    return c;
}

// ------------------------------------------------------------------------------------ skins

QList<Skin> build()
{
    QList<Skin> list;

    {   // Own look: the FUP card, cleaner and with a clear hierarchy.
        Skin s;
        s.id = QStringLiteral("own");
        s.showAppHeader = false;
        s.name = QT_TR_NOOP("FUP");
        s.layout = Layout::IconLeft;
        s.width = 384;
        s.radius = 14;
        s.padding = 14;
        s.spacing = 6;
        s.shadow = 14;
        s.iconSize = 44;
        s.iconRadius = 11;
        s.buttonHeight = 30;
        s.buttonRadius = 8;
        s.titlePx = 14;
        s.textPx = 13;
        s.smallPx = 11;
        s.buttonPx = 13;
        s.primaryAccent = true;
        s.colors = ownColors;
        list.append(s);
    }
    {   // macOS Notification Center banner.
        Skin s;
        s.id = QStringLiteral("mac");
        s.showAppHeader = false;
        s.name = QT_TR_NOOP("macOS");
        s.layout = Layout::IconLeft;
        s.width = 344;
        s.radius = 16;
        s.padding = 12;
        s.spacing = 5;
        s.shadow = 0;                 // the system draws the shadow
        s.iconSize = 38;
        s.iconRadius = 9;
        s.buttonHeight = 27;
        s.buttonRadius = 7;
        s.titlePx = 13;
        s.textPx = 13;
        s.smallPx = 12;
        s.buttonPx = 12;
        s.buttonsStretch = true;
        s.closeOnHover = true;
        s.material = true;
        s.corner = popup_style::Corner::TopRight;
        s.colors = macColors;
        list.append(s);
    }
    {   // Windows 11 toast.
        Skin s;
        s.id = QStringLiteral("windows");
        s.name = QT_TR_NOOP("Windows");
        s.layout = Layout::HeaderTop;
        s.width = 364;
        s.radius = 8;
        s.padding = 14;
        s.spacing = 8;
        s.shadow = 12;
        s.iconSize = 16;
        s.iconRadius = 3;
        s.buttonHeight = 32;
        s.buttonRadius = 4;
        s.titlePx = 14;
        s.textPx = 14;
        s.smallPx = 12;
        s.buttonPx = 13;
        s.showTime = false;
        s.buttonsStretch = true;
        s.primaryAccent = true;
        s.corner = popup_style::Corner::BottomRight;
        s.colors = windowsColors;
        list.append(s);
    }
    {   // GNOME Shell banner.
        Skin s;
        s.id = QStringLiteral("linux");
        s.showAppHeader = false;
        s.name = QT_TR_NOOP("Linux (GNOME)");
        s.layout = Layout::IconLeft;
        s.width = 420;
        s.radius = 16;
        s.padding = 14;
        s.spacing = 6;
        s.shadow = 14;
        s.iconSize = 48;
        s.iconRadius = 10;
        s.buttonHeight = 34;
        s.buttonRadius = 10;
        s.titlePx = 14;
        s.textPx = 14;
        s.smallPx = 12;
        s.buttonPx = 14;
        s.showTime = false;
        s.buttonsStretch = true;
        s.closeOnHover = true;
        s.corner = popup_style::Corner::TopCenter;
        s.colors = gnomeColors;
        list.append(s);
    }
    {   // KDE Plasma notification.
        Skin s;
        s.id = QStringLiteral("kde");
        s.name = QT_TR_NOOP("Linux (KDE Plasma)");
        s.layout = Layout::IconLeft;
        s.width = 392;
        s.radius = 6;
        s.padding = 10;
        s.spacing = 5;
        s.shadow = 12;
        s.iconSize = 48;
        s.iconRadius = 4;
        s.buttonHeight = 28;
        s.buttonRadius = 4;
        s.titlePx = 13;
        s.textPx = 13;
        s.smallPx = 11;
        s.buttonPx = 13;
        s.showSubtitle = false;
        s.corner = popup_style::Corner::BottomRight;
        s.colors = kdeColors;
        list.append(s);
    }
    {   // Android heads-up (Material 3), like the notification on the phone.
        Skin s;
        s.id = QStringLiteral("android");
        s.name = QT_TR_NOOP("Android");
        s.layout = Layout::HeaderTop;
        s.width = 392;
        s.radius = 24;
        s.padding = 16;
        s.spacing = 6;
        s.shadow = 14;
        s.iconSize = 20;
        s.iconRadius = -1;
        s.buttonHeight = 36;
        s.buttonRadius = 18;
        s.titlePx = 14;
        s.textPx = 14;
        s.smallPx = 12;
        s.buttonPx = 14;
        s.buttonsFlat = true;
        s.corner = popup_style::Corner::TopCenter;
        s.colors = androidColors;
        list.append(s);
    }
    return list;
}

} // namespace

Colors Skin::resolve(const QPalette &palette) const
{
    return colors(palette, popup_style::isDark(palette));
}

const QList<Skin> &all()
{
    static const QList<Skin> list = build();
    return list;
}

const Skin &byId(const QString &id)
{
    for (const Skin &s : all()) {
        if (s.id == id)
            return s;
    }
    return all().first();
}

QString hostId()
{
#if defined(Q_OS_MAC)
    return QStringLiteral("mac");
#elif defined(Q_OS_WIN)
    return QStringLiteral("windows");
#else
    return QStringLiteral("linux");
#endif
}

QString resolveId(const QString &setting)
{
    for (const Skin &s : all()) {
        if (s.id == setting)
            return setting;
    }
    return hostId();
}

const Skin &forSetting(const QString &setting)
{
    return byId(resolveId(setting));
}

} // namespace notification_skin

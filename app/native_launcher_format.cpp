#include "native_launcher_format.h"

#include <QList>
#include <QPair>
#include <QStringList>
#include <QUrl>

namespace NativeLauncherFormat {

namespace {

bool isControl(QChar c)
{
    const ushort u = c.unicode();
    return u < 0x20 || u == 0x7f || (u >= 0x80 && u <= 0x9f);
}

// Characters that are never useful in a one-line label.
bool isBlockedInLabel(QChar c)
{
    return isControl(c) || c.category() == QChar::Other_Format
           || c.category() == QChar::Separator_Line || c.category() == QChar::Separator_Paragraph
           || c.category() == QChar::Other_Surrogate || c.category() == QChar::Other_NotAssigned;
}

// Lines of the [Desktop Entry] group as key/value pairs (first '=' splits).
QList<QPair<QByteArray, QByteArray>> desktopEntryGroup(const QByteArray &content)
{
    QList<QPair<QByteArray, QByteArray>> out;
    bool inGroup = false;
    for (QByteArray line : content.split('\n')) {
        if (line.endsWith('\r'))
            line.chop(1);
        if (line.startsWith('[')) {
            inGroup = (line == "[Desktop Entry]");
            continue;
        }
        if (!inGroup || line.isEmpty() || line.startsWith('#'))
            continue;
        const int eq = line.indexOf('=');
        if (eq <= 0)
            continue;
        out.append({line.left(eq).trimmed(), line.mid(eq + 1)});
    }
    return out;
}

} // namespace

bool hasControlChars(const QString &text)
{
    for (const QChar c : text) {
        if (isControl(c))
            return true;
    }
    return false;
}

QString sanitizeDisplayName(const QString &label, int maxLen)
{
    QString out;
    out.reserve(label.size());
    for (const QChar c : label)
        out.append(isBlockedInLabel(c) ? QLatin1Char(' ') : c);
    out = out.simplified();
    if (out.size() > maxLen) {
        out = out.left(maxLen);
        // Do not leave half a surrogate pair at the cut.
        if (!out.isEmpty() && out.at(out.size() - 1).isHighSurrogate())
            out.chop(1);
        out = out.trimmed();
    }
    return out;
}

QString sanitizeIdComponent(const QString &text, int maxLen)
{
    QString out;
    out.reserve(text.size());
    for (const QChar c : text) {
        const ushort u = c.unicode();
        const bool ok = (u >= '0' && u <= '9') || (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z')
                        || u == '.' || u == '_' || u == '-';
        out.append(ok ? c : QLatin1Char('_'));
    }
    return out.left(maxLen);
}

// ---- Linux ----------------------------------------------------------------------------

QString desktopEscapeString(const QString &text)
{
    QString out;
    out.reserve(text.size() + 8);
    for (const QChar c : text) {
        if (c == QLatin1Char('\\'))
            out.append(QStringLiteral("\\\\"));
        else if (c == QLatin1Char('\n'))
            out.append(QStringLiteral("\\n"));
        else if (c == QLatin1Char('\r'))
            out.append(QStringLiteral("\\r"));
        else if (c == QLatin1Char('\t'))
            out.append(QStringLiteral("\\t"));
        else if (isControl(c))
            continue;
        else
            out.append(c);
    }
    return out;
}

QString desktopUnescapeString(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c != QLatin1Char('\\') || i + 1 >= text.size()) {
            out.append(c);
            continue;
        }
        const QChar n = text.at(++i);
        switch (n.unicode()) {
        case 's': out.append(QLatin1Char(' ')); break;
        case 'n': out.append(QLatin1Char('\n')); break;
        case 't': out.append(QLatin1Char('\t')); break;
        case 'r': out.append(QLatin1Char('\r')); break;
        case '\\': out.append(QLatin1Char('\\')); break;
        default: out.append(c); out.append(n); break;
        }
    }
    return out;
}

QString desktopExecArgument(const QString &arg)
{
    QString quoted;
    quoted.reserve(arg.size() + 8);
    quoted.append(QLatin1Char('"'));
    for (const QChar c : arg) {
        if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$')
            || c == QLatin1Char('\\'))
            quoted.append(QLatin1Char('\\'));
        // A literal percent must be written as "%%" (otherwise it starts a field code).
        if (c == QLatin1Char('%'))
            quoted.append(QLatin1Char('%'));
        quoted.append(c);
    }
    quoted.append(QLatin1Char('"'));
    return desktopEscapeString(quoted);
}

QByteArray buildDesktopEntry(const DesktopEntry &entry)
{
    QString name = sanitizeDisplayName(entry.name);
    if (name.isEmpty())
        name = entry.pkgId;
    QString text;
    text += QStringLiteral("[Desktop Entry]\n");
    text += QStringLiteral("Type=Application\n");
    text += QStringLiteral("Version=1.0\n");
    text += QStringLiteral("Name=") + desktopEscapeString(name) + QLatin1Char('\n');
    text += QStringLiteral("Exec=") + desktopExecArgument(entry.exePath) + QLatin1Char(' ')
            + desktopExecArgument(entry.url) + QLatin1Char('\n');
    if (!entry.iconPath.isEmpty())
        text += QStringLiteral("Icon=") + desktopEscapeString(entry.iconPath) + QLatin1Char('\n');
    text += QStringLiteral("Terminal=false\n");
    text += QStringLiteral("Categories=Utility;\n");
    text += QStringLiteral("StartupNotify=false\n");
    text += QStringLiteral("X-FUP-Device=") + desktopEscapeString(entry.deviceId) + QLatin1Char('\n');
    text += QStringLiteral("X-FUP-Package=") + desktopEscapeString(entry.pkgId) + QLatin1Char('\n');
    return text.toUtf8();
}

QByteArray buildUrlHandlerEntry(const QString &exePath)
{
    QString text;
    text += QStringLiteral("[Desktop Entry]\n");
    text += QStringLiteral("Type=Application\n");
    text += QStringLiteral("Version=1.0\n");
    text += QStringLiteral("Name=FUP URL handler\n");
    text += QStringLiteral("Exec=") + desktopExecArgument(exePath) + QStringLiteral(" %u\n");
    text += QStringLiteral("Terminal=false\n");
    text += QStringLiteral("NoDisplay=true\n");
    text += QStringLiteral("StartupNotify=false\n");
    text += QStringLiteral("MimeType=x-scheme-handler/fup;\n");
    text += QStringLiteral("X-FUP-UrlHandler=true\n");
    return text.toUtf8();
}

bool parseDesktopMarker(const QByteArray &content, QString *deviceId, QString *pkgId)
{
    QString device, pkg;
    for (const auto &kv : desktopEntryGroup(content)) {
        if (kv.first == "X-FUP-Device")
            device = desktopUnescapeString(QString::fromUtf8(kv.second));
        else if (kv.first == "X-FUP-Package")
            pkg = desktopUnescapeString(QString::fromUtf8(kv.second));
    }
    if (device.isEmpty() || pkg.isEmpty())
        return false;
    *deviceId = device;
    *pkgId = pkg;
    return true;
}

bool isUrlHandlerEntry(const QByteArray &content)
{
    for (const auto &kv : desktopEntryGroup(content)) {
        if (kv.first == "X-FUP-UrlHandler" && kv.second.trimmed() == "true")
            return true;
    }
    return false;
}

// ---- Windows --------------------------------------------------------------------------

QByteArray buildPngIco(const QByteArray &png, QString *error)
{
    static const char sig[8] = {char(0x89), 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    auto fail = [error](const char *why) {
        if (error)
            *error = QString::fromLatin1(why);
        return QByteArray();
    };
    // signature(8) + IHDR length(4) + "IHDR"(4) + width(4) + height(4)
    if (png.size() < 24 || png.left(8) != QByteArray(sig, 8))
        return fail("not a PNG");
    if (png.mid(12, 4) != "IHDR")
        return fail("PNG without IHDR");
    auto be32 = [&png](int off) -> quint32 {
        const uchar *p = reinterpret_cast<const uchar *>(png.constData()) + off;
        return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
    };
    const quint32 w = be32(16);
    const quint32 h = be32(20);
    if (w < 1 || h < 1 || w > 256 || h > 256)
        return fail("PNG size outside 1..256");
    if (quint64(png.size()) > 0x7fffffffULL - 22)
        return fail("PNG too large");

    QByteArray ico;
    ico.reserve(22 + png.size());
    auto le16 = [&ico](quint16 v) { ico.append(char(v & 0xff)); ico.append(char(v >> 8)); };
    auto le32 = [&ico](quint32 v) {
        for (int i = 0; i < 4; ++i)
            ico.append(char((v >> (8 * i)) & 0xff));
    };
    // ICONDIR
    le16(0);   // reserved
    le16(1);   // type: icon
    le16(1);   // image count
    // ICONDIRENTRY (16 bytes); 256 is stored as 0
    ico.append(char(w == 256 ? 0 : w));
    ico.append(char(h == 256 ? 0 : h));
    ico.append(char(0));  // colour count (0 = more than 256)
    ico.append(char(0));  // reserved
    le16(1);              // colour planes
    le16(32);             // bits per pixel
    le32(quint32(png.size()));
    le32(22);             // data offset = 6 + 16
    ico.append(png);
    return ico;
}

QString windowsQuoteArg(const QString &arg)
{
    // CommandLineToArgvW rules: backslashes only matter in front of a quote.
    QString out;
    out.reserve(arg.size() + 2);
    out.append(QLatin1Char('"'));
    int backslashes = 0;
    for (const QChar c : arg) {
        if (c == QLatin1Char('\\')) {
            ++backslashes;
            continue;
        }
        if (c == QLatin1Char('"')) {
            out.append(QString(backslashes * 2 + 1, QLatin1Char('\\')));
            out.append(QLatin1Char('"'));
        } else {
            out.append(QString(backslashes, QLatin1Char('\\')));
            out.append(c);
        }
        backslashes = 0;
    }
    out.append(QString(backslashes * 2, QLatin1Char('\\')));
    out.append(QLatin1Char('"'));
    return out;
}

QString windowsUrlHandlerCommand(const QString &exePath)
{
    return windowsQuoteArg(exePath) + QStringLiteral(" \"%1\"");
}

QString windowsUrlHandlerExe(const QString &command)
{
    static const QString tail = QStringLiteral(" \"%1\"");
    if (!command.startsWith(QLatin1Char('"')) || !command.endsWith(tail))
        return QString();
    const QString quotedExe = command.left(command.size() - tail.size());
    if (quotedExe.size() < 3 || !quotedExe.endsWith(QLatin1Char('"')))
        return QString();
    return quotedExe.mid(1, quotedExe.size() - 2);
}

QString lnkMarker(const QString &deviceId, const QString &pkgId)
{
    return QStringLiteral("FUP:") + QString::fromLatin1(QUrl::toPercentEncoding(deviceId))
           + QLatin1Char(':') + QString::fromLatin1(QUrl::toPercentEncoding(pkgId));
}

bool parseLnkMarker(const QString &description, QString *deviceId, QString *pkgId)
{
    const QStringList parts = description.split(QLatin1Char(':'));
    if (parts.size() != 3 || parts.at(0) != QLatin1String("FUP"))
        return false;
    const QString device = QUrl::fromPercentEncoding(parts.at(1).toLatin1());
    const QString pkg = QUrl::fromPercentEncoding(parts.at(2).toLatin1());
    if (device.isEmpty() || pkg.isEmpty())
        return false;
    *deviceId = device;
    *pkgId = pkg;
    return true;
}

} // namespace NativeLauncherFormat

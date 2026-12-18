#include "brand_catalog.h"

#include <QFileInfo>
#include <QStringList>

namespace brand_catalog {
namespace {

struct Entry {
    const char *id;
    const char *name;
    const char *domain;
    const char *tokens; ///< comma-separated lowercase tokens matched against the device strings
};

const Entry kBrands[] = {
    {"samsung", "Samsung", "samsung.com", "samsung,sm-"},
    {"xiaomi", "Xiaomi", "xiaomi.com", "xiaomi,redmi,poco,mi ,mi-"},
    {"motorola", "Motorola", "motorola.com", "motorola,moto"},
    {"google", "Google", "google.com", "google,pixel"},
    {"oneplus", "OnePlus", "oneplus.com", "oneplus"},
    {"oppo", "OPPO", "oppo.com", "oppo"},
    {"realme", "realme", "realme.com", "realme"},
    {"vivo", "vivo", "vivo.com", "vivo"},
    {"honor", "HONOR", "honor.com", "honor"},
    {"huawei", "Huawei", "huawei.com", "huawei"},
    {"nothing", "Nothing", "nothing.tech", "nothing"},
    {"sony", "Sony", "sony.com", "sony"},
    {"nokia", "Nokia", "nokia.com", "nokia"},
    {"asus", "ASUS", "asus.com", "asus,rog phone,zenfone"},
    {"lenovo", "Lenovo", "lenovo.com", "lenovo"},
    {"zte", "ZTE", "zte.com", "zte,nubia"},
    {"tcl", "TCL", "tcl.com", "tcl"},
    {"lg", "LG", "lg.com", "lg-"},
};

} // namespace

Brand identify(const QString &manufacturer, const QString &brand, const QString &model,
               const QString &marketName)
{
    const QString haystack = (QStringList{manufacturer, brand, model, marketName}.join(QLatin1Char(' ')))
                                 .toLower();
    for (const Entry &entry : kBrands) {
        const QStringList tokens = QString::fromLatin1(entry.tokens).split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString &token : tokens) {
            if (haystack.contains(token.toLower())) {
                Brand b;
                b.id = QString::fromLatin1(entry.id);
                b.name = QString::fromLatin1(entry.name);
                b.domain = QString::fromLatin1(entry.domain);
                return b;
            }
        }
    }
    return Brand();
}

QString logoUrl(const QString &domain)
{
    const QString clean = domain.trimmed().toLower();
    if (clean.isEmpty() || !clean.contains(QLatin1Char('.')) || clean.contains(QLatin1Char('/')))
        return QString();
    return QStringLiteral("https://logoapi.sh/icon/") + clean + QStringLiteral(".svg");
}

} // namespace brand_catalog

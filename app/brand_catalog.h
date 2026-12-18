#ifndef BRAND_CATALOG_H
#define BRAND_CATALOG_H

#include <QString>

/// Identifies the phone brand from the strings the device reports (manufacturer, brand, model,
/// marketing name) and maps it to the domain logoapi.sh uses for its icon endpoint.
namespace brand_catalog {

struct Brand {
    QString id;
    QString name;
    QString domain;

    bool isValid() const { return !domain.isEmpty(); }
};

/// Best match for a device, or an invalid Brand when nothing is recognized.
Brand identify(const QString &manufacturer, const QString &brand, const QString &model,
               const QString &marketName);

/// URL of the SVG logo at logoapi.sh for a brand domain (empty if domain is empty).
QString logoUrl(const QString &domain);

} // namespace brand_catalog

#endif // BRAND_CATALOG_H

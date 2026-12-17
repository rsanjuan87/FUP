#ifndef APPADDER_H
#define APPADDER_H

#include <QByteArray>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QString>

#include "models/launcherinfo.h"
#include "Defs.h"
#include "config.h"

/// Holds the launcher list pushed by the Android app and its cached icons for one device.
/// The LauncherInfo objects are owned by this object: a pointer received through a signal
/// is valid until the next processStrJson() call or until the AppAdder is destroyed.
class AppAdder : public QObject
{
    Q_OBJECT
    Config *config;
    QString id;
public:
    AppAdder(Config *config, QString deviceId, QString jsonFilePath, QObject* parent);
    ~AppAdder() override;

    QString filePath;
    QSet<LauncherInfo*> launchers;

    void processStrJson(QString str);

    /// Stores the icon of a package. Returns false when the file could not be written.
    /// An icon whose bytes are already stored is not rewritten and counts as success.
    bool saveIcon(const QString pkgId, const QByteArray body);

    /// True when the stored icon of the package has exactly these bytes.
    bool checkIcon(const QString pkgId, const QByteArray &body);

    static QMap<QString, QString> toJson(const QString& jsonString);

    static QList<QMap<QString, QString>> convertirJsonAListaDeMapas(const QString &jsonString);

signals:
    void addLauncher(LauncherInfo*);
    void launchersClearred();
    void launchersSet(QSet<LauncherInfo*>);

    void deviceDiconected();

private:
    void clearLaunchers();
};

#endif // APPADDER_H

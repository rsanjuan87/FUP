#include "AppAdder.h"

#include <QFile>
#include <QSaveFile>

AppAdder::AppAdder(Config *config, QString deviceId, QString jsonFilePath, QObject* parent)
    : QObject(parent)
{
    this->config = config;
    this->id = deviceId;
    this->filePath = jsonFilePath;
}

AppAdder::~AppAdder()
{
    clearLaunchers();
}

void AppAdder::clearLaunchers()
{
    qDeleteAll(launchers);
    launchers.clear();
}

void AppAdder::processStrJson(QString str){
    // Listeners drop their widgets on launchersClearred, so the old objects are freed after it.
    const QSet<LauncherInfo*> old = launchers;
    launchers.clear();
    emit launchersClearred();
    qDeleteAll(old);

    const QList<QMap<QString, QString>> map = convertirJsonAListaDeMapas(str);
    for (const QMap<QString, QString> &it : map) {
        const QString packageName = it.value("LAUNCHER_PKG");
        // FUP's companion app is a service/helper; it must never appear in the desktop app grid.
        if (packageName == Defs::KEY_PACKAGE_ID)
            continue;
        LauncherInfo* info = new LauncherInfo(packageName, it["LAUNCHER_ACTY"],
                                              it["LAUNCHER_LABEL"]);
        launchers.insert(info);
        emit addLauncher(info);
    }
    emit launchersSet(launchers);
}

bool AppAdder::checkIcon(const QString pkgId, const QByteArray &body){
    if (body.isEmpty() || !Defs::isSafePathComponent(pkgId))
        return false;
    QFile file(Defs::localIconsPath(id) + "/" + pkgId);
    if (!file.exists() || file.size() != body.size() || !file.open(QIODevice::ReadOnly))
        return false;
    return file.readAll() == body;
}

bool AppAdder::saveIcon(const QString pkgId, const QByteArray body){
    if (!Defs::isSafePathComponent(pkgId))
        return false;
    if (checkIcon(pkgId, body))
        return true;

    const QString localFolderIconPath = Defs::localIconsPath(id);
    Defs::ensurePrivateDir(localFolderIconPath);
    QSaveFile file(localFolderIconPath + "/" + pkgId);
    if (!file.open(QIODevice::WriteOnly)
            || file.write(body) != body.size()
            || !file.commit()) {
        qWarning() << "could not save icon" << file.fileName() << file.errorString();
        return false;
    }

    for(LauncherInfo* i : qAsConst(launchers)){
        if(i->pkgId == pkgId){
            emit addLauncher(i);
            break;
        }
    }
    return true;
}

QMap<QString, QString> AppAdder::toJson(const QString &jsonString)
{
    QMap<QString, QString> mapa;
    QJsonDocument jsonDoc = QJsonDocument::fromJson(jsonString.toUtf8());

    if (!jsonDoc.isObject())
        return mapa;

    QJsonObject jsonObject = jsonDoc.object();
    QJsonObject::iterator it;
    for (it = jsonObject.begin(); it != jsonObject.end(); ++it) {
        QString clave = it.key();
        QJsonValue valor = it.value();
        mapa.insert(clave, valor.toString());
    }

    return mapa;
}

QList<QMap<QString, QString> > AppAdder::convertirJsonAListaDeMapas(const QString &jsonString) {
    QList<QMap<QString, QString>> listaDeMapas;

    QJsonDocument doc = QJsonDocument::fromJson(jsonString.toUtf8());
    if (!doc.isArray()) {
        qDebug() << "JSON no es un array";
        qDebug() << jsonString;
        return listaDeMapas;
    }

    QJsonArray jsonArray = doc.array();
    for(const QJsonValue &jsonValue : jsonArray) {
        QMap<QString, QString> mapa;
        if (!jsonValue.isObject()) continue;
        QJsonObject jsonObject = jsonValue.toObject();
        QJsonObject::iterator it;
        for (it = jsonObject.begin(); it != jsonObject.end(); ++it) {
            QString clave = it.key();
            QJsonValue valor = it.value();
            mapa.insert(clave, valor.toString());
        }
        listaDeMapas.append(mapa);
    }

    return listaDeMapas;
}

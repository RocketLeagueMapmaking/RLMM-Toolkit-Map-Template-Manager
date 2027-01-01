#include "MapTemplates.hpp"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>

namespace {

QJsonObject readList() {
    QFile file(MapTemplates::listPath());
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

}

QString MapTemplates::folder() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/MapTemplateManager";
}

QString MapTemplates::listPath() {
    return folder() + "/repository.json";
}

QString MapTemplates::mapPath(const QString& name) {
    return folder() + "/maps/" + name + ".umap";
}

QString MapTemplates::imagePath(const QString& name) {
    return folder() + "/images/" + name + ".png";
}

QList<MapTemplate> MapTemplates::load() {
    QList<MapTemplate> maps;
    for (const QJsonValue& value : readList().value("maps").toArray()) {
        const QJsonObject entry = value.toObject();
        MapTemplate map;
        map.name = entry.value("name").toString();
        map.title = entry.value("title").toString();
        map.description = entry.value("description").toString();
        map.isRecommended = entry.value("recommended").toBool();
        map.image = QImage(imagePath(map.name));
        map.url = QUrl(entry.value("url").toString());
        map.hash = entry.value("hash").toString().toLatin1();
        map.size = entry.value("size").toInteger();
        maps.append(map);
    }
    std::sort(maps.begin(), maps.end(), [](const MapTemplate& a, const MapTemplate& b) {
        return a.isRecommended != b.isRecommended ? a.isRecommended : a.title.compare(b.title, Qt::CaseInsensitive) < 0;
        });
    return maps;
}

QString MapTemplates::commit() {
    return readList().value("commit").toString();
}

bool MapTemplates::isValidName(const QString& name) {
    static const QRegularExpression pattern("^[A-Za-z0-9_-]+$");
    return pattern.match(name).hasMatch();
}

QString MapTemplates::titleFrom(const QString& name) {
    QString title = name;
    if (title.startsWith("Template_", Qt::CaseInsensitive)) {
        title.remove(0, QString("Template_").size());
    }
    title = title.replace('_', ' ').simplified();
    return title.isEmpty() ? name : title;
}

QByteArray MapTemplates::gitHash(const QByteArray& content) {
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData("blob " + QByteArray::number(content.size()) + '\0');
    hash.addData(content);
    return hash.result().toHex();
}

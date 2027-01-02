#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>
#include <QUrl>

// A map that UDK can show in its New Level window.
struct MapTemplate {
    QString name;           // Of the file without its extension, which is also its name in UDK
    QString title;          // What the New Level window shows
    QString description;
    QString author;
    QString version;
    bool isRecommended = false;
    QImage image;           // Can be null

    // Only for maps in the repository
    QUrl url;
    QByteArray hash;        // See MapTemplates::gitHash()
    qint64 size = 0;

    bool isInRepository() const { return !hash.isEmpty(); }
};

// The maps in the repository, as TemplateRepository has last seen it. Most of them are not downloaded.
namespace MapTemplates {

// In the toolkit's folder for local data, because it deletes the plugin's own folder when it updates the plugin
QString folder();

// What the repository has, written by TemplateRepository
QString listPath();

// The downloaded copy of a map, which does not have to exist, and its image
QString mapPath(const QString& name);
QString imagePath(const QString& name);

// In the order of the repository's templates.json
QList<MapTemplate> load();

// The commit of the list. Empty if there is no list, or if another version of the plugin has saved it differently
QString commit();

// Number of the list's format, to be raised with each change of it
constexpr int LIST_FORMAT = 2;

// Whether UDK accepts it as the name of an object, which spaces, for example, prevent
bool isValidName(const QString& name);

// For maps without a title: "Snow Day" for Template_Snow_Day
QString titleFrom(const QString& name);

// How Git identifies the content of a file. GitHub lists these, so they also show whether a download is complete
QByteArray gitHash(const QByteArray& content);

}

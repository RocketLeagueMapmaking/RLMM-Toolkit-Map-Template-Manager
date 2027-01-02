#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QMap>
#include <QString>

#include <optional>

// The files that tell UDK which maps its New Level window shows:
//
//   Engine/Content/MapTemplateIndex.upk                    a TemplateMapMetadata object for each map, named like its
//                                                          file, which refers to a texture with its image
//   Engine/Localization/INT/EditorMapTemplates.int         the titles
//   UDKGame/Localization/INT/EditorMapTemplates.int        also the titles. UDK's documentation has them here for maps
//                                                          that users add
namespace TemplateIndex {

struct Entry {
    QString name;
    QImage image;    // Can be null
};

// Nothing if it is not an uncompressed package of UDK
std::optional<QList<Entry>> readPackage(const QByteArray& content);

// A package like those that UDK saves. Without entries, the New Level window only has the blank map
QByteArray writePackage(QList<Entry> entries);

// The titles by name, in lower case
QMap<QString, QString> readTitles(const QByteArray& content);

QByteArray writeTitles(const QMap<QString, QString>& titles);

}

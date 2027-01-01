#pragma once

#include <QByteArray>
#include <QDir>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

#include "MapTemplates.hpp"

// A UDK installation: the folder that has Binaries, Development, Engine and UDKGame in it.
//
// Its map templates are in Engine\Content\Maps\Templates. That folder can have more maps than the New Level window shows,
// because TemplateIndex decides about that. UDK's own maps always stay in the folder: UDK opens one of them when it starts.
//
// The plugin's own files are in Development\MapTemplateManager: backups, and a record of what it has installed.
class UdkFolder {
public:
    enum class MapState {
        NotInstalled,
        Installed,
        Different    // UDK has another version of the map, or it was edited there
    };

    explicit UdkFolder(const QString& path);

    // Why it cannot be used, or an empty string
    QString problem() const;

    // Whether the map comes with UDK
    static bool isDefault(const QString& name);

    // The folder with the map templates
    QString mapsPath() const;

    // The maps in this folder, with the titles and images that UDK has for them, or had before
    QList<MapTemplate> maps() const;

    // The names of the maps in the New Level window
    QStringList shownMaps() const;

    // Only for maps of the repository. Whether the New Level window shows a map is not considered
    MapState state(const MapTemplate& map) const;

    // These decide what the New Level window shows, and return what went wrong, or an empty string. Maps of the
    // repository have to be downloaded, and the others have to be in the folder. Maps that an earlier call has
    // installed are deleted if they are not needed anymore, unless they were edited.
    //
    // Files that are not from the plugin are copied to a new folder before they change, which backupPath() returns
    // afterwards. It is empty if there was nothing to copy.
    QString install(const QList<MapTemplate>& maps);
    QString restoreDefault();
    QString backupPath() const { return mBackup; }

private:
    // Content of the two files of TemplateIndex
    struct Index {
        QByteArray package;
        QByteArray titles;
    };

    QString mapPath(const QString& name) const;
    Index readIndex(const QString& root) const;
    QStringList backups() const;
    Index findDefaultIndex() const;

    QString replace(const QList<MapTemplate>& maps, const Index& index);
    QString removeUnused(const QList<MapTemplate>& maps);
    bool isOwn(const QString& path) const;
    void record(const QString& path, const QByteArray& hash);
    QByteArray recordedHash(const QString& path) const;
    bool saveRecord() const;
    bool backUp(const QString& path);

    QDir mDir;
    QString mBackup;
    QJsonObject mRecord;    // By path in UDK: the hash, size and date of files that the plugin has installed
};

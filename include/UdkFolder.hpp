#pragma once

#include <QByteArray>
#include <QDir>
#include <QJsonObject>
#include <QList>
#include <QMap>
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
        Outdated,    // The plugin has installed another version
        Different    // The map is not from the plugin, or it was edited since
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

    // Empty if the map is not from the plugin
    QString installedVersion(const QString& name) const;

    // Installs or updates the maps, and generates the files of TemplateIndex, so that the New Level window shows
    // exactly these maps. Returns what went wrong, or an empty string. Maps of the repository have to be downloaded,
    // and the others have to be in the folder. Maps that an earlier call has installed are deleted if they are not
    // needed anymore, unless they were edited or come with UDK.
    //
    // Files that are not from the plugin are copied to a new folder before they change, which backupPath() returns
    // afterwards. It is empty if there was nothing to copy.
    QString install(const QList<MapTemplate>& maps);
    QString backupPath() const { return mBackup; }

private:
    // What the files of TemplateIndex have
    struct Index {
        QByteArray package;
        QMap<QString, QString> titles;    // By name, in lower case
    };

    QString mapPath(const QString& name) const;
    Index readIndex(const QString& root) const;
    QStringList backups() const;

    QString removeUnused(const QList<MapTemplate>& maps);
    bool isOwn(const QString& path) const;
    void record(const QString& path, const QByteArray& hash, const QString& version);
    QByteArray recordedHash(const QString& path) const;
    bool saveRecord() const;
    bool backUp(const QString& path);

    QDir mDir;
    QString mBackup;
    QJsonObject mRecord;    // By path in UDK: the hash, version, size and date of files that the plugin has installed
};

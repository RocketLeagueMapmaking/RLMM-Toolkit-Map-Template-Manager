#include "UdkFolder.hpp"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QMap>
#include <QSaveFile>

#include <algorithm>

#include "TemplateIndex.hpp"

namespace {

const char* const CONTENT = "Engine/Content";
const char* const GAME = "UDKGame";
const char* const MAPS = "Engine/Content/Maps/Templates";
const char* const PACKAGE = "Engine/Content/MapTemplateIndex.upk";
const char* const TITLES = "Engine/Localization/INT/EditorMapTemplates.int";            // For UDK's own maps
const char* const GAME_TITLES = "UDKGame/Localization/INT/EditorMapTemplates.int";    // For those that users add
const char* const BACKUPS = "Development/MapTemplateManager/Backup";
const char* const RECORD = "Development/MapTemplateManager/installed.json";
const char* const INSTALLER_BACKUP = "Development/UdkInstallerBackup";    // Of the UDK Installer plugin

// The maps that come with UDK, by name in lower case
const QMap<QString, QString> DEFAULT_TITLES = {
    { "template_afternoon", "Afternoon Lighting" },
    { "template_midday", "Midday Lighting" },
    { "template_morning", "Morning Lighting" },
    { "template_night", "Night Lighting" },
};

QByteArray readFile(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

bool writeFile(const QString& path, const QByteArray& content) {
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(content) == content.size() && file.commit();
}

QString couldNot(const QString& what, const QString& path) {
    return QString("Could not %1 %2").arg(what, QDir::toNativeSeparators(path));
}

}

UdkFolder::UdkFolder(const QString& path) :
    mDir(path),
    mRecord(QJsonDocument::fromJson(readFile(mDir.filePath(RECORD))).object())
{
}

QString UdkFolder::problem() const {
    if (mDir.path().isEmpty() || mDir.path() == "." || !mDir.exists()) {
        return "Select the UDK installation folder";
    }
    for (const char* const path : { CONTENT, GAME }) {
        if (!mDir.exists(path)) {
            return "Invalid UDK folder. Not found: " + QDir::toNativeSeparators(path);
        }
    }
    return {};
}

bool UdkFolder::isDefault(const QString& name) {
    return DEFAULT_TITLES.contains(name.toLower());
}

QString UdkFolder::mapsPath() const {
    return mDir.filePath(MAPS);
}

QString UdkFolder::mapPath(const QString& name) const {
    return QString(MAPS) + "/" + name + ".umap";
}

// ---------- what UDK has ----------

// The root is a folder with the same structure as UDK: UDK itself, or a backup.
UdkFolder::Index UdkFolder::readIndex(const QString& root) const {
    const QDir folder(root);
    Index index{ readFile(folder.filePath(PACKAGE)), TemplateIndex::readTitles(readFile(folder.filePath(GAME_TITLES))) };
    index.titles.insert(TemplateIndex::readTitles(readFile(folder.filePath(TITLES))));
    return index;
}

// The latest one first.
QStringList UdkFolder::backups() const {
    QStringList folders;
    for (const QFileInfo& folder : QDir(mDir.filePath(BACKUPS)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        folders.append(folder.filePath());
    }
    folders.append(mDir.filePath(INSTALLER_BACKUP));
    return folders;
}

QList<MapTemplate> UdkFolder::maps() const {
    QList<MapTemplate> maps;
    for (const QFileInfo& file : QDir(mapsPath()).entryInfoList({ "*.umap" }, QDir::Files, QDir::Name | QDir::IgnoreCase)) {
        if (MapTemplates::isValidName(file.completeBaseName())) {
            MapTemplate map;
            map.name = file.completeBaseName();
            maps.append(map);
        }
    }

    // UDK forgets the titles and images of maps that the New Level window does not show. But the backups have them
    for (const QString& root : QStringList{ mDir.path() } + backups()) {
        const bool isComplete = std::all_of(maps.begin(), maps.end(), [](const MapTemplate& map) {
            return !map.title.isEmpty() && !map.image.isNull();
            });
        if (isComplete) {
            break;
        }
        const Index index = readIndex(root);
        const auto entries = TemplateIndex::readPackage(index.package).value_or(QList<TemplateIndex::Entry>());
        for (MapTemplate& map : maps) {
            if (map.title.isEmpty()) {
                map.title = index.titles.value(map.name.toLower());
            }
            for (const TemplateIndex::Entry& entry : entries) {
                if (map.image.isNull() && entry.name.compare(map.name, Qt::CaseInsensitive) == 0) {
                    map.image = entry.image;
                }
            }
        }
    }
    for (MapTemplate& map : maps) {
        if (map.title.isEmpty()) {
            map.title = DEFAULT_TITLES.value(map.name.toLower(), MapTemplates::titleFrom(map.name));
        }
    }
    return maps;
}

QStringList UdkFolder::shownMaps() const {
    QStringList names;
    for (const TemplateIndex::Entry& entry : TemplateIndex::readPackage(readIndex(mDir.path()).package).value_or(QList<TemplateIndex::Entry>())) {
        names.append(entry.name);
    }
    return names;
}

UdkFolder::MapState UdkFolder::state(const MapTemplate& map) const {
    const QString path = mapPath(map.name);
    const QFileInfo file(mDir.filePath(path));
    if (!file.exists()) {
        return MapState::NotInstalled;
    }
    // Maps can be large, so only read them if there is no other way to tell
    const QByteArray hash = isOwn(path) ? recordedHash(path)
        : file.size() == map.size ? MapTemplates::gitHash(readFile(file.filePath())) : QByteArray();
    return hash == map.hash ? MapState::Installed : isOwn(path) ? MapState::Outdated : MapState::Different;
}

QString UdkFolder::installedVersion(const QString& name) const {
    const QString path = mapPath(name);
    return isOwn(path) ? mRecord.value(path).toObject().value("version").toString() : QString();
}

// ---------- installing ----------

QString UdkFolder::install(const QList<MapTemplate>& maps) {
    mBackup.clear();

    QList<TemplateIndex::Entry> entries;
    QMap<QString, QString> titles;
    for (const MapTemplate& map : maps) {
        entries.append({ map.name, map.image });
        titles.insert(map.name, map.title);
    }
    const QByteArray titlesFile = TemplateIndex::writeTitles(titles);
    const std::pair<const char*, QByteArray> generated[] = {
        { PACKAGE, TemplateIndex::writePackage(entries) }, { TITLES, titlesFile }, { GAME_TITLES, titlesFile },
    };

    // Find out first whether everything can work, so that UDK is not left with half of the changes
    QMap<QString, QByteArray> files;       // By path in UDK
    QMap<QString, QString> versions;
    for (const MapTemplate& map : maps) {
        const QString path = mapPath(map.name);
        versions.insert(path, map.version);
        if (!map.isInRepository()) {
            if (!mDir.exists(path)) {
                return "Not found: " + QDir::toNativeSeparators(mDir.filePath(path));
            }
        }
        else if (state(map) != MapState::Installed) {
            files.insert(path, readFile(MapTemplates::mapPath(map.name)));
            if (MapTemplates::gitHash(files.value(path)) != map.hash) {
                return couldNot("read", MapTemplates::mapPath(map.name));
            }
        }
        else {
            record(path, map.hash, map.version);    // It may be from elsewhere, or only the version has changed
        }
    }
    if (QFile package(mDir.filePath(PACKAGE)); package.exists() && !package.open(QIODevice::ReadWrite)) {
        return couldNot("write", package.fileName()) + ". Verify that UDK is closed and that the file is not read-only";
    }

    // Maps before the list, because the New Level window must not show a map that does not exist
    QString error;
    for (auto file = files.begin(); file != files.end() && error.isEmpty(); ++file) {
        const QString path = mDir.filePath(file.key());
        if (!isOwn(file.key()) && !backUp(file.key())) {
            error = couldNot("copy", path);
        }
        else if (!writeFile(path, *file)) {
            error = couldNot("write", path) + ". Verify that UDK is closed";
        }
        else {
            record(file.key(), MapTemplates::gitHash(*file), versions.value(file.key()));
        }
    }
    for (const auto& [name, content] : generated) {
        if (!error.isEmpty()) {
            break;
        }
        const QString path = mDir.filePath(name);
        if (readFile(path) == content) {
            continue;
        }
        if (!isOwn(name) && !backUp(name)) {
            error = couldNot("copy", path);
        }
        else if (!writeFile(path, content)) {
            error = couldNot("write", path) + ". Verify that UDK is closed";
        }
        else {
            record(name, MapTemplates::gitHash(content), {});
        }
    }
    if (error.isEmpty()) {
        error = removeUnused(maps);
    }
    if (!saveRecord() && error.isEmpty()) {
        error = couldNot("write", mDir.filePath(RECORD));
    }
    return error;
}

QString UdkFolder::removeUnused(const QList<MapTemplate>& maps) {
    for (const QString& path : mRecord.keys()) {
        const bool isUsed = !path.startsWith(MAPS) || isDefault(QFileInfo(path).completeBaseName()) || std::any_of(maps.begin(), maps.end(), [this, &path](const MapTemplate& map) {
            return path.compare(mapPath(map.name), Qt::CaseInsensitive) == 0;
            });
        if (isUsed) {
            continue;
        }
        // Edited maps belong to the user from now on
        if (isOwn(path) && !QFile::remove(mDir.filePath(path))) {
            return couldNot("delete", mDir.filePath(path)) + ". Verify that UDK is closed";
        }
        mRecord.remove(path);
    }
    return {};
}

// ---------- record and backup ----------

// Whether the plugin has installed the file, and nobody has changed it since.
bool UdkFolder::isOwn(const QString& path) const {
    const QFileInfo file(mDir.filePath(path));
    const QJsonObject entry = mRecord.value(path).toObject();
    return file.exists() && !entry.isEmpty() && entry.value("size").toInteger() == file.size()
        && entry.value("modified").toInteger() == file.lastModified().toMSecsSinceEpoch();
}

void UdkFolder::record(const QString& path, const QByteArray& hash, const QString& version) {
    const QFileInfo file(mDir.filePath(path));
    mRecord.insert(path, QJsonObject{
        { "hash", QString::fromLatin1(hash) },
        { "version", version },
        { "size", file.size() },
        { "modified", file.lastModified().toMSecsSinceEpoch() },
        });
}

QByteArray UdkFolder::recordedHash(const QString& path) const {
    return mRecord.value(path).toObject().value("hash").toString().toLatin1();
}

bool UdkFolder::saveRecord() const {
    return writeFile(mDir.filePath(RECORD), QJsonDocument(mRecord).toJson());
}

// The backup has the same folders as UDK. Does nothing if there is no such file.
bool UdkFolder::backUp(const QString& path) {
    const QString source = mDir.filePath(path);
    if (!QFile::exists(source)) {
        return true;
    }
    if (mBackup.isEmpty()) {
        const QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm.ss");
        mBackup = mDir.filePath(QString(BACKUPS) + "/" + name);
        for (int i = 2; QFile::exists(mBackup); ++i) {
            mBackup = mDir.filePath(QString("%1/%2 (%3)").arg(BACKUPS, name).arg(i));
        }
    }
    const QString copy = QDir(mBackup).filePath(path);
    return QDir().mkpath(QFileInfo(copy).path()) && QFile::copy(source, copy);
}

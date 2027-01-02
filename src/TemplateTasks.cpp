#include "TemplateTasks.hpp"

#include <QDir>
#include <QLoggingCategory>
#include <QStringList>

#include <algorithm>

#include "PluginManifest.hpp"
#include "UdkFolder.hpp"

namespace {

// What is logged with this is in the toolkit's log (File > View Log)
Q_LOGGING_CATEGORY(pluginLog, PluginManifest::ID)

QString titlesOf(const QList<MapTemplate>& maps) {
    QStringList titles;
    for (const MapTemplate& map : maps) {
        titles.append(map.title);
    }
    return titles.join(", ");
}

}

QString templateSetName(TemplateSet set) {
    switch (set) {
    case TemplateSet::None:
        return "None";
    case TemplateSet::UdkDefault:
        return "UDK Default";
    case TemplateSet::Recommended:
        return "Recommended";
    case TemplateSet::Custom:
        return "Custom";
    }
    return {};
}

TemplateTasks::TemplateTasks(QObject* parent) :
    QObject(parent)
{
    connect(&mRepository, &TemplateRepository::updated, this, &TemplateTasks::onListUpdated);
    connect(&mRepository, &TemplateRepository::downloadProgressed, this, [this](int percent) {
        emit progressed(percent, "Downloading maps...");
        });
    connect(&mRepository, &TemplateRepository::downloaded, this, &TemplateTasks::onDownloaded);
}

QList<MapTemplate> TemplateTasks::availableMaps(const QString& udk) {
    QList<MapTemplate> maps = MapTemplates::load();
    const UdkFolder folder(udk);
    if (!folder.problem().isEmpty()) {
        return maps;
    }
    for (const MapTemplate& map : folder.maps()) {
        const bool isListed = std::any_of(maps.cbegin(), maps.cend(), [&map](const MapTemplate& other) {
            return other.name.compare(map.name, Qt::CaseInsensitive) == 0;
            });
        if (!isListed) {
            maps.append(map);
        }
    }
    return maps;
}

bool TemplateTasks::isInSet(const MapTemplate& map, TemplateSet set) {
    return set == TemplateSet::UdkDefault ? UdkFolder::isDefault(map.name) : set == TemplateSet::Recommended && map.isRecommended;
}

// ---------- installing ----------

void TemplateTasks::install(const QString& udk, const QList<MapTemplate>& maps) {
    mUdk = udk;
    mStage = Stage::Downloading;
    emit started();
    download(maps);
}

void TemplateTasks::installSet(const QString& udk, TemplateSet set) {
    mUdk = udk;
    mSet = set;
    mStage = Stage::UpdatingList;
    emit started();
    emit progressed(0, "Checking for new maps...");
    mRepository.update();    // Does nothing if the tab is already doing that, which ends in the same way
}

void TemplateTasks::cancel() {
    if (mStage == Stage::UpdatingList) {
        finish(false, "Canceled");    // The update itself goes on
    }
    else if (mStage == Stage::Downloading) {
        mRepository.cancelDownload();
    }
}

void TemplateTasks::onListUpdated(const QString& error) {
    emit listUpdated(error);
    if (mStage != Stage::UpdatingList) {
        return;
    }
    QList<MapTemplate> maps = availableMaps(mUdk);
    maps.removeIf([this](const MapTemplate& map) { return !isInSet(map, mSet); });
    if (!maps.isEmpty()) {
        mStage = Stage::Downloading;
        download(maps);
    }
    else if (!error.isEmpty()) {
        finish(false, "Could not update the list of maps: " + error);
    }
    else {
        finish(false, mSet == TemplateSet::UdkDefault ? "UDK's own maps were not found in the UDK folder"
            : "The repository does not have any recommended maps yet");
    }
}

void TemplateTasks::download(const QList<MapTemplate>& maps) {
    mMaps = maps;
    QList<MapTemplate> needed = maps;
    needed.removeIf([](const MapTemplate& map) { return !map.isInRepository(); });
    emit progressed(0, "Downloading maps...");
    mRepository.download(needed);
}

void TemplateTasks::onDownloaded(const QString& downloadError) {
    if (!downloadError.isEmpty()) {
        finish(false, downloadError);
        return;
    }
    UdkFolder udk(mUdk);
    const QString error = udk.install(mMaps);
    if (!udk.backupPath().isEmpty()) {
        qCInfo(pluginLog).noquote() << "Backup:" << QDir::toNativeSeparators(udk.backupPath());
    }
    finish(error.isEmpty(), error.isEmpty() ? "Installed: " + (mMaps.isEmpty() ? QString("None") : titlesOf(mMaps)) : error);
}

void TemplateTasks::finish(bool succeeded, const QString& result) {
    if (succeeded) {
        qCInfo(pluginLog).noquote() << result;
    }
    else {
        qCWarning(pluginLog).noquote() << result;
    }
    mStage = Stage::Idle;
    mMaps.clear();
    emit finished(succeeded, result);
}

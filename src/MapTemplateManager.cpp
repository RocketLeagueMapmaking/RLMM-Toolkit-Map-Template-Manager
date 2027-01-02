#include "MapTemplateManager.hpp"

#include "MapTemplateManagerWidget.hpp"
#include "PluginManifest.hpp"
#include "TemplateTasks.hpp"
#include "UdkFolder.hpp"

namespace {

const TemplateSet SETS[] = { TemplateSet::UdkDefault, TemplateSet::Recommended };    // For other plugins

}

MapTemplateManager::MapTemplateManager() = default;
MapTemplateManager::~MapTemplateManager() = default;

// Edit PluginManifest.hpp instead of this
QVariantMap MapTemplateManager::manifest() const {
    return {
        { "id", PluginManifest::ID },
        { "title", PluginManifest::TITLE },
        { "author", PluginManifest::AUTHOR },
        { "version", PluginManifest::VERSION },
        { "description", PluginManifest::DESCRIPTION },
        { "website", PluginManifest::WEBSITE },
        { "toolkitVersionMin", PluginManifest::TOOLKIT_VERSION_MIN },
        { "icon", PluginManifest::ICON },
    };
}

QWidget* MapTemplateManager::start() {
    mTasks = std::make_unique<TemplateTasks>();
    mWidget = std::make_unique<MapTemplateManagerWidget>(*mTasks);

    // After those of the widget, so that it is up to date if another plugin starts the next task right away
    connect(mTasks.get(), &TemplateTasks::progressed, this, [this](int percent, const QString& activity) {
        if (mIsRunning) {
            emit taskProgress(percent, activity);
        }
        });
    connect(mTasks.get(), &TemplateTasks::finished, this, &MapTemplateManager::finishTask);
    return mWidget.get();
}

void MapTemplateManager::tabOpened() {
    mWidget->refresh();
    mWidget->updateRepositoryOnce();
}

void MapTemplateManager::stop() {
    mWidget.reset();
    mTasks.reset();    // Does not report the end
    finishTask(false, "Map Templates was closed");
}

// ---------- for other plugins ----------

QStringList MapTemplateManager::templateSetNames() const {
    QStringList names;
    for (const TemplateSet set : SETS) {
        names.append(templateSetName(set));
    }
    return names;
}

QString MapTemplateManager::installTemplates(const QString& udk, const QString& templateSet) {
    if (!mTasks) {
        return "Map Templates is not running";
    }
    if (mTasks->isInstalling()) {
        return "Map Templates is already installing maps";
    }
    const QString problem = UdkFolder(udk).problem();
    if (!problem.isEmpty()) {
        return problem;
    }
    for (const TemplateSet set : SETS) {
        if (templateSetName(set) == templateSet) {
            mIsRunning = true;
            mTasks->installSet(udk, set);
            return {};
        }
    }
    return "Unknown set of map templates: " + templateSet;
}

void MapTemplateManager::cancelTask() {
    if (mIsRunning) {
        mTasks->cancel();
    }
}

void MapTemplateManager::finishTask(bool succeeded, const QString& result) {
    if (!mIsRunning) {
        return;    // The tab's
    }
    mIsRunning = false;
    emit taskFinished(succeeded, result);
}

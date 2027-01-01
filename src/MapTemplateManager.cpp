#include "MapTemplateManager.hpp"

#include "MapTemplateManagerWidget.hpp"
#include "PluginManifest.hpp"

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
    mWidget = std::make_unique<MapTemplateManagerWidget>();
    return mWidget.get();
}

void MapTemplateManager::tabOpened() {
    mWidget->refresh();
    mWidget->updateRepositoryOnce();
}

void MapTemplateManager::stop() {
    mWidget.reset();
}

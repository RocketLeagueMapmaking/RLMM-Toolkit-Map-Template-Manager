#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

#include "RLMMInterface.hpp"

class MapTemplateManagerWidget;
class TemplateTasks;

// What RLMM Toolkit loads. RLMMInterface.hpp explains when it calls what.
//
// Other plugins can use everything that is Q_INVOKABLE and the signals, on the UI thread. They only know this as a
// QObject, and find these by name. So do not rename them, and do not change their parameters.
class MapTemplateManager : public QObject, public RLMMInterface {
    Q_OBJECT
    Q_PLUGIN_METADATA(IID RLMMInterface_iid)
    Q_INTERFACES(RLMMInterface)

public:
    MapTemplateManager();
    ~MapTemplateManager();

    QVariantMap manifest() const override;
    QWidget* start() override;
    void tabOpened() override;
    void stop() override;

    // What installTemplates() can install, such as Recommended. Without None and Custom
    Q_INVOKABLE QStringList templateSetNames() const;

    // All maps that can be installed: those of the repository, and then the others that UDK has. The folder can be empty or
    // invalid. Each map has a name, which identifies it, a title, a description, and the names of its sets
    Q_INVOKABLE QVariantList availableTemplates(const QString& udk) const;

    // Checks the repository for new maps, unless that has already worked since the start of the toolkit. In the background,
    // templatesChanged() follows if it works
    Q_INVOKABLE void updateTemplates();

    // Downloads the current maps of a set, and installs them in UDK, which has to be closed. The New Level window then shows
    // exactly these. Backs up files that are not from this plugin without asking.
    //
    // Runs in the background, one at a time, including what the tab installs. Returns why it cannot start, or an empty string.
    // In that case, taskFinished() follows.
    Q_INVOKABLE QString installTemplates(const QString& udk, const QString& templateSet);

    // The same for single maps, by their names
    Q_INVOKABLE QString installCustomTemplates(const QString& udk, const QStringList& names);

    // taskFinished() still follows. Does not cancel what the tab has started.
    Q_INVOKABLE void cancelTask();

signals:
    // The repository was checked, so availableTemplates() can have other maps
    void templatesChanged();

    // Only for tasks of other plugins, not for the tab
    void taskProgress(int percent, const QString& activity);
    void taskFinished(bool succeeded, const QString& result);

private:
    QString startTask(const QString& udk, const std::function<void()>& start);
    void finishTask(bool succeeded, const QString& result);

    // These only exist between start() and stop(). The widget uses the tasks.
    std::unique_ptr<TemplateTasks> mTasks;
    std::unique_ptr<MapTemplateManagerWidget> mWidget;

    bool mIsRunning = false;    // The task of another plugin
};

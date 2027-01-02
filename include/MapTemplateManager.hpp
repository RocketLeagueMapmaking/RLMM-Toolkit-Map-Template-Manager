#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantMap>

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

    // What installTemplates() can install, such as Recommended. Without None, and without Custom, which is only for the tab
    Q_INVOKABLE QStringList templateSetNames() const;

    // Downloads the current maps of a set, and installs them in UDK, which has to be closed. The New Level window then shows
    // exactly these. Backs up files that are not from this plugin without asking.
    //
    // Runs in the background, one at a time, including what the tab installs. Returns why it cannot start, or an empty string.
    // In that case, taskFinished() follows.
    Q_INVOKABLE QString installTemplates(const QString& udk, const QString& templateSet);

    // taskFinished() still follows. Does not cancel what the tab has started.
    Q_INVOKABLE void cancelTask();

signals:
    // Only for tasks of other plugins, not for the tab
    void taskProgress(int percent, const QString& activity);
    void taskFinished(bool succeeded, const QString& result);

private:
    void finishTask(bool succeeded, const QString& result);

    // These only exist between start() and stop(). The widget uses the tasks.
    std::unique_ptr<TemplateTasks> mTasks;
    std::unique_ptr<MapTemplateManagerWidget> mWidget;

    bool mIsRunning = false;    // The task of another plugin
};

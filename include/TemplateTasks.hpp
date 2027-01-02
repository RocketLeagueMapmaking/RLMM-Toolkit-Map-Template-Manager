#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include "MapTemplates.hpp"
#include "TemplateRepository.hpp"

// Which maps to install. The numbers are saved in the settings of the tab
enum class TemplateSet {
    None,           // UDK always has the blank map
    UdkDefault,     // Those that come with UDK
    Recommended,    // Those that are recommended in the repository
    Custom          // Those that the user has checked in the tab
};

QString templateSetName(TemplateSet set);

// Downloads and installs map templates. The tab and other plugins share it, so that only one of them installs at a time.
class TemplateTasks : public QObject {
    Q_OBJECT
public:
    explicit TemplateTasks(QObject* parent = nullptr);

    // All maps that can be installed: those of the repository, and then the others that UDK has. The folder can be invalid
    static QList<MapTemplate> availableMaps(const QString& udk);

    // Without Custom, which only the tab knows
    static bool isInSet(const MapTemplate& map, TemplateSet set);

    // Looks for new maps in the repository. listUpdated() follows
    void updateList() { mRepository.update(); }
    bool isUpdatingList() const { return mRepository.isUpdating(); }

    // finished() follows, maybe before this returns. UDK has to be valid, and nothing else may be installing
    void install(const QString& udk, const QList<MapTemplate>& maps);

    // These update the list first. Without an internet connection, they use the last one. Maps that are not available anymore are
    // skipped, unless there is no other
    void installSet(const QString& udk, TemplateSet set);
    void installCustom(const QString& udk, const QStringList& names);

    bool isInstalling() const { return mStage != Stage::Idle; }
    void cancel();

signals:
    // With what went wrong, or an empty string
    void listUpdated(const QString& error);

    void started();
    void progressed(int percent, const QString& activity);
    void finished(bool succeeded, const QString& result);

private:
    enum class Stage { Idle, UpdatingList, Downloading };

    void updateAndInstall(const QString& udk, TemplateSet set, const QStringList& names);
    void onListUpdated(const QString& error);
    void download(const QList<MapTemplate>& maps);
    void onDownloaded(const QString& error);
    void finish(bool succeeded, const QString& result);

    TemplateRepository mRepository;
    Stage mStage = Stage::Idle;
    QString mUdk;
    TemplateSet mSet = TemplateSet::None;    // What updateAndInstall() installs
    QStringList mNames;                      // For Custom
    QList<MapTemplate> mMaps;
};

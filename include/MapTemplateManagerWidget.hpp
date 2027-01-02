#pragma once

#include <QComboBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QProgressBar>
#include <QPushButton>
#include <QStringList>
#include <QTreeWidget>
#include <QWidget>

#include "MapTemplates.hpp"
#include "TemplateTasks.hpp"

// The content of the plugin's tab
class MapTemplateManagerWidget : public QWidget {
    Q_OBJECT
public:
    explicit MapTemplateManagerWidget(TemplateTasks& tasks, QWidget* parent = nullptr);

    // Looks for what has changed outside of the plugin. Called every time that the tab is opened
    void refresh();

    // Looks for new maps in the repository, but only until it has worked. After that, users can click Refresh
    void updateRepositoryOnce();

private:
    QGroupBox* createUdkBox();
    QGroupBox* createTemplatesBox();

    void setUdkFolder(const QString& folder);
    void updateUdkFolder();

    void updateRepository();
    void onListUpdated(const QString& error);

    TemplateSet selection() const;
    void onSelectionChanged();
    bool isSelected(const MapTemplate& map) const;
    QList<MapTemplate> selectedMaps() const;
    void updateMaps();
    void updateChecks();
    void onItemChanged(QTreeWidgetItem* item);

    void onInstallFinished(bool succeeded, const QString& result);

    void updateState();

    TemplateTasks& mTasks;    // Other plugins can also install maps with it

    // UDK
    QString mSharedUdk;    // The toolkit's folder when it was last read or written
    QLineEdit mUdkEdit;
    QPushButton mUdkButton;
    QLabel mUdkStatus;
    QString mUdkProblem;

    // Map templates
    QComboBox mSelectionBox;
    QLabel mSelectionLabel;
    QStringList mCustom;            // Names of the checked maps, also of those that are not in the list at the moment
    QList<MapTemplate> mMaps;       // In the order of the list
    QTreeWidget mMapList;
    QPushButton mInstallButton;
    QProgressBar mProgress;         // Only visible while maps are installed, like the button behind it
    QString mActivity;              // For the status, also only then
    QPushButton mCancelButton;
    QPushButton mRefreshButton;
    QPushButton mFolderButton;
    QPushButton mWebsiteButton;
    QLabel mMapStatus;
    QString mInstallProblem;

    bool mWasRepositoryUpdated = false;
    QString mRepositoryProblem;
};

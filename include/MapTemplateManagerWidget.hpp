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
#include "TemplateRepository.hpp"

// The content of the plugin's tab
class MapTemplateManagerWidget : public QWidget {
    Q_OBJECT
public:
    explicit MapTemplateManagerWidget(QWidget* parent = nullptr);

    // Looks for what has changed outside of the plugin. Called every time that the tab is opened
    void refresh();

    // Looks for new maps in the repository, but only once. After that, users can click Refresh
    void updateRepositoryOnce();

private:
    // Which maps to install. The numbers are saved in the settings
    enum class Selection {
        None,           // UDK always has the blank map
        UdkDefault,     // Those that come with UDK
        Recommended,    // Those that are recommended in the repository
        Custom          // Those that the user has checked
    };

    QGroupBox* createUdkBox();
    QGroupBox* createTemplatesBox();

    void setUdkFolder(const QString& folder);
    void updateUdkFolder();

    void updateRepository();
    void onRepositoryUpdated(const QString& error);

    Selection selection() const;
    void onSelectionChanged();
    bool isSelected(const MapTemplate& map) const;
    QList<MapTemplate> selectedMaps() const;
    void updateMaps();
    void updateChecks();
    void onItemChanged(QTreeWidgetItem* item);

    void onInstallClicked();
    void onDownloaded(const QString& error);

    void updateState();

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
    QProgressBar mProgress;         // Only visible while maps are downloaded, like the button behind it
    QPushButton mCancelButton;
    QPushButton mRefreshButton;
    QPushButton mFolderButton;
    QPushButton mWebsiteButton;
    QLabel mMapStatus;
    QString mInstallProblem;
    QList<MapTemplate> mInstalling;
    bool mIsInstalling = false;

    TemplateRepository mRepository;
    bool mWasRepositoryUpdated = false;
    QString mRepositoryProblem;
};

#pragma once

#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPushButton>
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
    QGroupBox* createUdkBox();
    QGroupBox* createTemplatesBox();

    void setUdkFolder(const QString& folder);
    void updateUdkFolder();

    void updateRepository();
    void onRepositoryUpdated(const QString& error);
    void updateMaps();

    void updateState();

    // UDK
    QString mSharedUdk;    // The toolkit's folder when it was last read or written
    QLineEdit mUdkEdit;
    QPushButton mUdkButton;
    QLabel mUdkStatus;
    QString mUdkProblem;

    // Map templates
    QList<MapTemplate> mMaps;    // In the order of the list
    QTreeWidget mMapList;
    QPushButton mRefreshButton;
    QPushButton mWebsiteButton;
    QLabel mMapStatus;
    TemplateRepository mRepository;
    bool mWasRepositoryUpdated = false;
    QString mRepositoryProblem;
};

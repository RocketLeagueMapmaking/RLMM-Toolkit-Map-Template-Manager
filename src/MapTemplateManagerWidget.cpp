#include "MapTemplateManagerWidget.hpp"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QPixmap>
#include <QStringList>
#include <QVBoxLayout>

#include "icons.hpp"
#include "ToolkitPaths.hpp"
#include "UdkFolder.hpp"

namespace {

enum Column { TitleColumn, DescriptionColumn };

const int ICON_SIZE = 48;

}

MapTemplateManagerWidget::MapTemplateManagerWidget(QWidget* parent) :
    QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(createUdkBox());
    layout->addWidget(createTemplatesBox(), 1);

    connect(&mRepository, &TemplateRepository::updated, this, &MapTemplateManagerWidget::onRepositoryUpdated);

    refresh();
}

void MapTemplateManagerWidget::refresh() {
    updateUdkFolder();
    mUdkProblem = UdkFolder(mUdkEdit.text()).problem();
    mUdkStatus.setText(mUdkProblem);
    mUdkStatus.setVisible(!mUdkProblem.isEmpty());
    updateMaps();
    updateState();
}

// ---------- UDK ----------

QGroupBox* MapTemplateManagerWidget::createUdkBox() {
    mUdkEdit.setPlaceholderText("UDK installation folder, e.g. C:\\UDK\\Custom");
    mUdkButton.setText("Browse...");
    connect(&mUdkEdit, &QLineEdit::editingFinished, this, [this]() {
        setUdkFolder(mUdkEdit.text());
        });
    connect(&mUdkButton, &QPushButton::clicked, this, [this]() {
        const QString folder = QFileDialog::getExistingDirectory(this, "Select UDK Folder", mUdkEdit.text());
        if (!folder.isEmpty()) {
            setUdkFolder(QDir::toNativeSeparators(folder));
        }
        });

    auto* icon = new IconLabel("file/folder");
    icon->setToolTip("Folder");
    auto* row = new QHBoxLayout();
    row->addWidget(icon);
    row->addWidget(&mUdkEdit, 1);
    row->addWidget(&mUdkButton);

    mUdkStatus.setWordWrap(true);
    auto* box = new QGroupBox("UDK");
    auto* layout = new QVBoxLayout(box);
    layout->addLayout(row);
    layout->addWidget(&mUdkStatus);
    return box;
}

void MapTemplateManagerWidget::setUdkFolder(const QString& folder) {
    mUdkEdit.setText(folder);
    // The toolkit and other plugins only get folders that work
    if (folder.isEmpty() || UdkFolder(folder).problem().isEmpty()) {
        ToolkitPaths::write(ToolkitPaths::UDK, folder);
        mSharedUdk = ToolkitPaths::read(ToolkitPaths::UDK);
    }
    refresh();
}

// Shows the toolkit's folder if it was changed on the Home tab or by another plugin.
void MapTemplateManagerWidget::updateUdkFolder() {
    const QString folder = ToolkitPaths::read(ToolkitPaths::UDK);
    if (folder != mSharedUdk) {
        mSharedUdk = folder;
        mUdkEdit.setText(QDir::toNativeSeparators(folder));
    }
}

// ---------- map templates ----------

void MapTemplateManagerWidget::updateRepositoryOnce() {
    if (!mWasRepositoryUpdated) {
        updateRepository();
    }
}

void MapTemplateManagerWidget::updateRepository() {
    mWasRepositoryUpdated = true;
    mRepository.update();
    updateState();
}

void MapTemplateManagerWidget::onRepositoryUpdated(const QString& error) {
    mRepositoryProblem = error;
    refresh();
}

QGroupBox* MapTemplateManagerWidget::createTemplatesBox() {
    mMapList.setHeaderLabels({ "Map", "Description" });
    mMapList.setRootIsDecorated(false);
    mMapList.setIconSize({ ICON_SIZE, ICON_SIZE });
    mMapList.header()->setStretchLastSection(false);
    mMapList.header()->setSectionResizeMode(TitleColumn, QHeaderView::ResizeToContents);
    mMapList.header()->setSectionResizeMode(DescriptionColumn, QHeaderView::Stretch);

    mRefreshButton.setText("Refresh");
    mRefreshButton.setIcon(toolkitIcon("action/refresh"));
    mRefreshButton.setToolTip("Check " + TemplateRepository::WEBSITE.toString() + " for new and updated maps");
    connect(&mRefreshButton, &QPushButton::clicked, this, &MapTemplateManagerWidget::updateRepository);
    mWebsiteButton.setText("Open Repository");
    mWebsiteButton.setIcon(toolkitIcon("action/external-link"));
    mWebsiteButton.setToolTip(TemplateRepository::WEBSITE.toString());
    connect(&mWebsiteButton, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(TemplateRepository::WEBSITE);
        });

    auto* buttons = new QHBoxLayout();
    buttons->addStretch();
    buttons->addWidget(&mRefreshButton);
    buttons->addWidget(&mWebsiteButton);

    mMapStatus.setWordWrap(true);
    auto* box = new QGroupBox("Map Templates");
    auto* layout = new QVBoxLayout(box);
    layout->addWidget(&mMapList, 1);
    layout->addLayout(buttons);
    layout->addWidget(&mMapStatus);
    return box;
}

void MapTemplateManagerWidget::updateMaps() {
    mMapList.clear();
    mMaps = MapTemplates::load();
    for (const MapTemplate& map : mMaps) {
        auto* item = new QTreeWidgetItem({ map.title, map.description });
        item->setToolTip(TitleColumn, map.name);
        item->setToolTip(DescriptionColumn, map.description);
        if (!map.image.isNull()) {
            item->setIcon(TitleColumn, QPixmap::fromImage(map.image));
        }
        mMapList.addTopLevelItem(item);
    }
}

// ---------- state ----------

// Enables what can be used, and says what is missing.
void MapTemplateManagerWidget::updateState() {
    mRefreshButton.setEnabled(!mRepository.isUpdating());

    QStringList status;
    if (mRepository.isUpdating()) {
        status.append("Checking for new maps...");
    }
    else if (!mRepositoryProblem.isEmpty()) {
        status.append("Could not update the list of maps: " + mRepositoryProblem);
    }
    else if (mMaps.isEmpty() && mWasRepositoryUpdated) {
        status.append("The repository does not have any maps yet");
    }
    mMapStatus.setText(status.join("\n"));
    mMapStatus.setVisible(!status.isEmpty());
}

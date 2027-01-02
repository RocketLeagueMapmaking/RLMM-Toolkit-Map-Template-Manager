#include "MapTemplateManagerWidget.hpp"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLoggingCategory>
#include <QPixmap>
#include <QSettings>
#include <QSignalBlocker>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <initializer_list>

#include "icons.hpp"
#include "PluginManifest.hpp"
#include "ToolkitPaths.hpp"
#include "UdkFolder.hpp"

namespace {

// What is logged with this is in the toolkit's log (File > View Log)
Q_LOGGING_CATEGORY(pluginLog, PluginManifest::ID)

enum Column { TitleColumn, DescriptionColumn, AuthorColumn, VersionColumn, StateColumn };

const int ICON_SIZE = 48;

// Of the settings
const char* const SELECTION = "selection";
const char* const CUSTOM = "custom";

// Not next to the DLL, because the toolkit deletes that folder when it updates the plugin.
QSettings settings() {
    return QSettings("RLMM", PluginManifest::ID);
}

// Maps that are only in the UDK folder have no description
QString descriptionOf(const MapTemplate& map) {
    return map.isInRepository() ? map.description : UdkFolder::isDefault(map.name) ? "Comes with UDK" : "In your UDK folder";
}

QString titlesOf(const QList<MapTemplate>& maps) {
    QStringList titles;
    for (const MapTemplate& map : maps) {
        titles.append(map.title);
    }
    return titles.join(", ");
}

}

MapTemplateManagerWidget::MapTemplateManagerWidget(QWidget* parent) :
    QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(createUdkBox());
    layout->addWidget(createTemplatesBox(), 1);

    connect(&mRepository, &TemplateRepository::updated, this, &MapTemplateManagerWidget::onRepositoryUpdated);
    connect(&mRepository, &TemplateRepository::downloadProgressed, &mProgress, &QProgressBar::setValue);
    connect(&mRepository, &TemplateRepository::downloaded, this, &MapTemplateManagerWidget::onDownloaded);

    refresh();
}

void MapTemplateManagerWidget::refresh() {
    if (mIsInstalling) {
        return;
    }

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
    mInstallResult.clear();
    refresh();
}

// Shows the toolkit's folder if it was changed on the Home tab or by another plugin.
void MapTemplateManagerWidget::updateUdkFolder() {
    const QString folder = ToolkitPaths::read(ToolkitPaths::UDK);
    if (folder != mSharedUdk) {
        mSharedUdk = folder;
        mUdkEdit.setText(QDir::toNativeSeparators(folder));
        mInstallResult.clear();
    }
}

// ---------- repository ----------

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

// ---------- map templates ----------

QGroupBox* MapTemplateManagerWidget::createTemplatesBox() {
    mSelectionBox.addItem("None", int(Selection::None));
    mSelectionBox.addItem("UDK Default", int(Selection::UdkDefault));
    mSelectionBox.addItem("Recommended", int(Selection::Recommended));
    mSelectionBox.addItem("Custom", int(Selection::Custom));
    const int saved = mSelectionBox.findData(settings().value(SELECTION, int(Selection::Recommended)).toInt());
    mSelectionBox.setCurrentIndex(std::max(saved, 0));
    mCustom = settings().value(CUSTOM).toStringList();
    connect(&mSelectionBox, &QComboBox::currentIndexChanged, this, &MapTemplateManagerWidget::onSelectionChanged);

    auto* row = new QHBoxLayout();
    row->addWidget(&mSelectionBox);
    row->addWidget(&mSelectionLabel, 1);

    mMapList.setHeaderLabels({ "Map", "Description", "Author", "Version", "Status" });
    mMapList.setRootIsDecorated(false);
    mMapList.setIconSize({ ICON_SIZE, ICON_SIZE });
    mMapList.header()->setStretchLastSection(false);
    mMapList.header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    mMapList.header()->setSectionResizeMode(DescriptionColumn, QHeaderView::Stretch);
    connect(&mMapList, &QTreeWidget::itemChanged, this, &MapTemplateManagerWidget::onItemChanged);

    mInstallButton.setText("Install");
    mInstallButton.setIcon(toolkitIcon("action/download"));
    mInstallButton.setToolTip("Install or update the checked maps, and show exactly these in UDK's New Level window. UDK must be closed");
    mInstallButton.setDefault(true);
    connect(&mInstallButton, &QPushButton::clicked, this, &MapTemplateManagerWidget::onInstallClicked);
    mCancelButton.setText("Cancel");
    connect(&mCancelButton, &QPushButton::clicked, &mRepository, &TemplateRepository::cancelDownload);
    mRefreshButton.setText("Refresh");
    mRefreshButton.setIcon(toolkitIcon("action/refresh"));
    mRefreshButton.setToolTip("Check the repository for new and updated maps");
    connect(&mRefreshButton, &QPushButton::clicked, this, &MapTemplateManagerWidget::updateRepository);
    mFolderButton.setText("Open Folder");
    mFolderButton.setIcon(toolkitIcon("file/folder-open"));
    mFolderButton.setToolTip("Open the folder of UDK that has the map templates");
    connect(&mFolderButton, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(UdkFolder(mUdkEdit.text()).mapsPath()));
        });
    mWebsiteButton.setText("Open Repository");
    mWebsiteButton.setIcon(toolkitIcon("action/external-link"));
    mWebsiteButton.setToolTip(TemplateRepository::WEBSITE.toString());
    connect(&mWebsiteButton, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(TemplateRepository::WEBSITE);
        });

    auto* buttons = new QHBoxLayout();
    buttons->addWidget(&mInstallButton);
    buttons->addWidget(&mProgress, 1);
    buttons->addWidget(&mCancelButton);
    buttons->addStretch();
    buttons->addWidget(&mRefreshButton);
    buttons->addWidget(&mFolderButton);
    buttons->addWidget(&mWebsiteButton);

    mMapStatus.setWordWrap(true);
    auto* box = new QGroupBox("Map Templates");
    auto* layout = new QVBoxLayout(box);
    layout->addLayout(row);
    layout->addWidget(&mMapList, 1);
    layout->addLayout(buttons);
    layout->addWidget(&mMapStatus);
    return box;
}

MapTemplateManagerWidget::Selection MapTemplateManagerWidget::selection() const {
    return Selection(mSelectionBox.currentData().toInt());
}

void MapTemplateManagerWidget::onSelectionChanged() {
    settings().setValue(SELECTION, int(selection()));
    // Start with what UDK has
    if (selection() == Selection::Custom && !settings().contains(CUSTOM) && mUdkProblem.isEmpty()) {
        mCustom = UdkFolder(mUdkEdit.text()).shownMaps();
    }
    mInstallResult.clear();
    updateChecks();
    updateState();
}

bool MapTemplateManagerWidget::isSelected(const MapTemplate& map) const {
    switch (selection()) {
    case Selection::None:
        break;
    case Selection::UdkDefault:
        return UdkFolder::isDefault(map.name);
    case Selection::Recommended:
        return map.isRecommended;
    case Selection::Custom:
        return mCustom.contains(map.name, Qt::CaseInsensitive);
    }
    return false;
}

QList<MapTemplate> MapTemplateManagerWidget::selectedMaps() const {
    QList<MapTemplate> maps = mMaps;
    maps.removeIf([this](const MapTemplate& map) { return !isSelected(map); });
    return maps;
}

// Lists the maps of the repository, and then the others that UDK has.
void MapTemplateManagerWidget::updateMaps() {
    const UdkFolder udk(mUdkEdit.text());
    const bool isUdkValid = mUdkProblem.isEmpty();
    mMaps = MapTemplates::load();
    if (isUdkValid) {
        for (const MapTemplate& map : udk.maps()) {
            const bool isListed = std::any_of(mMaps.begin(), mMaps.end(), [&map](const MapTemplate& other) {
                return other.name.compare(map.name, Qt::CaseInsensitive) == 0;
                });
            if (!isListed) {
                mMaps.append(map);
            }
        }
    }

    const QStringList shown = isUdkValid ? udk.shownMaps() : QStringList();
    const QSignalBlocker blocker(mMapList);
    mMapList.clear();
    for (const MapTemplate& map : mMaps) {
        auto* item = new QTreeWidgetItem({ map.title, descriptionOf(map), map.author, map.version });
        item->setToolTip(TitleColumn, map.name);
        item->setToolTip(DescriptionColumn, descriptionOf(map));
        item->setIcon(TitleColumn, map.image.isNull() ? toolkitIcon("navigation/map") : QIcon(QPixmap::fromImage(map.image)));
        if (isUdkValid) {
            const bool isShown = shown.contains(map.name, Qt::CaseInsensitive);
            item->setText(StateColumn, isShown ? "Installed" : "Not installed");
            const UdkFolder::MapState state = isShown && map.isInRepository() ? udk.state(map) : UdkFolder::MapState::Installed;
            if (state == UdkFolder::MapState::Outdated) {
                item->setText(StateColumn, "Update available");
                item->setToolTip(StateColumn, "UDK has version " + udk.installedVersion(map.name) + ". Install updates it");
            }
            else if (state != UdkFolder::MapState::Installed) {
                item->setText(StateColumn, "Different version");
                item->setToolTip(StateColumn, "UDK's copy of this map is not from the repository, or it was edited. Install replaces it");
            }
        }
        mMapList.addTopLevelItem(item);
    }
    updateChecks();
}

void MapTemplateManagerWidget::updateChecks() {
    const QSignalBlocker blocker(mMapList);
    for (int i = 0; i < mMapList.topLevelItemCount(); ++i) {
        QTreeWidgetItem* item = mMapList.topLevelItem(i);
        item->setCheckState(TitleColumn, isSelected(mMaps[i]) ? Qt::Checked : Qt::Unchecked);
        item->setFlags(item->flags().setFlag(Qt::ItemIsUserCheckable, selection() == Selection::Custom));
    }
}

void MapTemplateManagerWidget::onItemChanged(QTreeWidgetItem* item) {
    const QString& name = mMaps[mMapList.indexOfTopLevelItem(item)].name;
    mCustom.removeIf([&name](const QString& other) { return other.compare(name, Qt::CaseInsensitive) == 0; });
    if (item->checkState(TitleColumn) == Qt::Checked) {
        mCustom.append(name);
    }
    settings().setValue(CUSTOM, mCustom);
    updateState();
}

// ---------- installing ----------

void MapTemplateManagerWidget::onInstallClicked() {
    mIsInstalling = true;
    mInstalling = selectedMaps();
    mProgress.setValue(0);
    updateState();

    QList<MapTemplate> needed = mInstalling;
    needed.removeIf([](const MapTemplate& map) { return !map.isInRepository(); });
    mRepository.download(needed);
}

void MapTemplateManagerWidget::onDownloaded(const QString& downloadError) {
    QString error = downloadError;
    QString backup;
    if (error.isEmpty()) {
        UdkFolder udk(mUdkEdit.text());
        error = udk.install(mInstalling);
        backup = udk.backupPath();
    }
    mInstallResult = !error.isEmpty() ? error
        : mInstalling.isEmpty() ? "UDK's New Level window only shows the blank map now" : "Installed: " + titlesOf(mInstalling);
    if (!backup.isEmpty()) {
        mInstallResult += "\nBackup: " + QDir::toNativeSeparators(backup);
    }
    if (error.isEmpty()) {
        qCInfo(pluginLog).noquote() << mInstallResult;
    }
    else {
        qCWarning(pluginLog).noquote() << mInstallResult;
    }
    mIsInstalling = false;
    mInstalling.clear();
    refresh();
}

// ---------- state ----------

// Enables what can be used, and says what is missing.
void MapTemplateManagerWidget::updateState() {
    for (QWidget* widget : std::initializer_list<QWidget*>{ &mUdkEdit, &mUdkButton, &mSelectionBox, &mMapList }) {
        widget->setEnabled(!mIsInstalling);
    }
    mProgress.setVisible(mIsInstalling);
    mCancelButton.setVisible(mIsInstalling);

    const bool isUdkValid = mUdkProblem.isEmpty();
    const bool isIdle = !mIsInstalling && !mRepository.isUpdating();
    const QList<MapTemplate> selected = selectedMaps();
    QString problem;
    switch (selection()) {
    case Selection::None:
        mSelectionLabel.setText("Only the blank map, which UDK always has");
        break;
    case Selection::UdkDefault:
        mSelectionLabel.setText("The lighting setups that come with UDK");
        problem = isUdkValid && selected.isEmpty() ? "UDK's own maps were not found in the UDK folder" : "";
        break;
    case Selection::Recommended:
        mSelectionLabel.setText("The recommended maps of the repository");
        problem = selected.isEmpty() && !mRepository.isUpdating() ? "The repository does not have any recommended maps yet" : "";
        break;
    case Selection::Custom:
        mSelectionLabel.setText("The maps that are checked in the list");
        break;
    }
    const bool canBeEmpty = selection() == Selection::None || selection() == Selection::Custom;
    mInstallButton.setEnabled(isUdkValid && isIdle && (canBeEmpty || !selected.isEmpty()));
    mRefreshButton.setEnabled(isIdle);
    mFolderButton.setEnabled(isUdkValid && QDir(UdkFolder(mUdkEdit.text()).mapsPath()).exists());

    QStringList status;
    if (mIsInstalling) {
        status.append("Downloading maps...");
    }
    else {
        for (const QString& line : { mInstallResult, problem }) {
            if (!line.isEmpty()) {
                status.append(line);
            }
        }
        if (mRepository.isUpdating()) {
            status.append("Checking for new maps...");
        }
        else if (!mRepositoryProblem.isEmpty()) {
            status.append("Could not update the list of maps: " + mRepositoryProblem);
        }
    }
    mMapStatus.setText(status.join("\n"));
    mMapStatus.setVisible(!status.isEmpty());
}

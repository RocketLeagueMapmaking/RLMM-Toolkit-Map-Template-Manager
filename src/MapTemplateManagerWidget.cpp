#include "MapTemplateManagerWidget.hpp"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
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

}

MapTemplateManagerWidget::MapTemplateManagerWidget(TemplateTasks& tasks, QWidget* parent) :
    QWidget(parent),
    mTasks(tasks)
{
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(createUdkBox());
    layout->addWidget(createTemplatesBox(), 1);

    connect(&mTasks, &TemplateTasks::listUpdated, this, &MapTemplateManagerWidget::onListUpdated);
    connect(&mTasks, &TemplateTasks::started, this, &MapTemplateManagerWidget::updateState);
    connect(&mTasks, &TemplateTasks::progressed, this, [this](int percent, const QString& activity) {
        mProgress.setValue(percent);
        if (activity != mActivity) {
            mActivity = activity;
            updateState();
        }
        });
    connect(&mTasks, &TemplateTasks::finished, this, &MapTemplateManagerWidget::onInstallFinished);

    refresh();
}

void MapTemplateManagerWidget::refresh() {
    if (mTasks.isInstalling()) {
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
    mInstallProblem.clear();
    refresh();
}

// Shows the toolkit's folder if it was changed on the Home tab or by another plugin.
void MapTemplateManagerWidget::updateUdkFolder() {
    const QString folder = ToolkitPaths::read(ToolkitPaths::UDK);
    if (folder != mSharedUdk) {
        mSharedUdk = folder;
        mUdkEdit.setText(QDir::toNativeSeparators(folder));
        mInstallProblem.clear();
    }
}

// ---------- repository ----------

void MapTemplateManagerWidget::updateRepositoryOnce() {
    if (!mTasks.isUpdatingList() && (!mWasRepositoryUpdated || !mRepositoryProblem.isEmpty())) {
        updateRepository();
    }
}

void MapTemplateManagerWidget::updateRepository() {
    mWasRepositoryUpdated = true;
    mTasks.updateList();
    updateState();
}

// Another plugin can also have started it.
void MapTemplateManagerWidget::onListUpdated(const QString& error) {
    mWasRepositoryUpdated = mWasRepositoryUpdated || error.isEmpty();
    mRepositoryProblem = error;
    refresh();
}

// ---------- map templates ----------

QGroupBox* MapTemplateManagerWidget::createTemplatesBox() {
    for (const TemplateSet set : { TemplateSet::None, TemplateSet::UdkDefault, TemplateSet::Recommended, TemplateSet::Custom }) {
        mSelectionBox.addItem(templateSetName(set), int(set));
    }
    const int saved = mSelectionBox.findData(settings().value(SELECTION, int(TemplateSet::Recommended)).toInt());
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
    connect(&mInstallButton, &QPushButton::clicked, this, [this]() { mTasks.install(mUdkEdit.text(), selectedMaps()); });
    mCancelButton.setText("Cancel");
    connect(&mCancelButton, &QPushButton::clicked, &mTasks, &TemplateTasks::cancel);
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

TemplateSet MapTemplateManagerWidget::selection() const {
    return TemplateSet(mSelectionBox.currentData().toInt());
}

void MapTemplateManagerWidget::onSelectionChanged() {
    settings().setValue(SELECTION, int(selection()));
    // Start with what UDK has
    if (selection() == TemplateSet::Custom && !settings().contains(CUSTOM) && mUdkProblem.isEmpty()) {
        mCustom = UdkFolder(mUdkEdit.text()).shownMaps();
    }
    mInstallProblem.clear();
    updateChecks();
    updateState();
}

bool MapTemplateManagerWidget::isSelected(const MapTemplate& map) const {
    return selection() == TemplateSet::Custom ? mCustom.contains(map.name, Qt::CaseInsensitive) : TemplateTasks::isInSet(map, selection());
}

QList<MapTemplate> MapTemplateManagerWidget::selectedMaps() const {
    QList<MapTemplate> maps = mMaps;
    maps.removeIf([this](const MapTemplate& map) { return !isSelected(map); });
    return maps;
}

void MapTemplateManagerWidget::updateMaps() {
    const UdkFolder udk(mUdkEdit.text());
    const bool isUdkValid = mUdkProblem.isEmpty();
    mMaps = TemplateTasks::availableMaps(mUdkEdit.text());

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
        item->setFlags(item->flags().setFlag(Qt::ItemIsUserCheckable, selection() == TemplateSet::Custom));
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

// The list shows what was installed, so only the log has the details
void MapTemplateManagerWidget::onInstallFinished(bool succeeded, const QString& result) {
    mInstallProblem = succeeded ? QString() : result;
    refresh();
}

// ---------- state ----------

// Enables what can be used, and says what is missing.
void MapTemplateManagerWidget::updateState() {
    const bool isInstalling = mTasks.isInstalling();
    for (QWidget* widget : std::initializer_list<QWidget*>{ &mUdkEdit, &mUdkButton, &mSelectionBox, &mMapList }) {
        widget->setEnabled(!isInstalling);
    }
    mProgress.setVisible(isInstalling);
    mCancelButton.setVisible(isInstalling);

    const bool isUdkValid = mUdkProblem.isEmpty();
    const bool isIdle = !isInstalling && !mTasks.isUpdatingList();
    const QList<MapTemplate> selected = selectedMaps();
    QString problem;
    switch (selection()) {
    case TemplateSet::None:
        mSelectionLabel.setText("Only the blank map, which UDK always has");
        break;
    case TemplateSet::UdkDefault:
        mSelectionLabel.setText("The lighting setups that come with UDK");
        problem = isUdkValid && selected.isEmpty() ? "UDK's own maps were not found in the UDK folder" : "";
        break;
    case TemplateSet::Recommended:
        mSelectionLabel.setText("The recommended maps of the repository");
        problem = selected.isEmpty() && !mTasks.isUpdatingList() ? "The repository does not have any recommended maps yet" : "";
        break;
    case TemplateSet::Custom:
        mSelectionLabel.setText("The maps that are checked in the list");
        break;
    }
    const bool canBeEmpty = selection() == TemplateSet::None || selection() == TemplateSet::Custom;
    mInstallButton.setEnabled(isUdkValid && isIdle && (canBeEmpty || !selected.isEmpty()));
    mRefreshButton.setEnabled(isIdle);
    mFolderButton.setEnabled(isUdkValid && QDir(UdkFolder(mUdkEdit.text()).mapsPath()).exists());

    QStringList status;
    if (isInstalling) {
        status.append(mActivity);
    }
    else {
        for (const QString& line : { mInstallProblem, problem }) {
            if (!line.isEmpty()) {
                status.append(line);
            }
        }
        if (mTasks.isUpdatingList()) {
            status.append("Checking for new maps...");
        }
        else if (!mRepositoryProblem.isEmpty()) {
            status.append("Could not update the list of maps: " + mRepositoryProblem);
        }
    }
    mMapStatus.setText(status.join("\n"));
    mMapStatus.setVisible(!status.isEmpty());
}

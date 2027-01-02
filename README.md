# Map Template Manager

A plugin for [RLMM Toolkit](https://github.com/RocketLeagueMapmaking/RLMM-Toolkit) that manages the map templates in UDK's
**File > New Level** window.

## Usage

1. Select the UDK installation folder, which contains `Binaries`, `Engine` and `UDKGame`. It is the **UDK File Path** on the
   toolkit's Home tab, so changing one also changes the other.
2. Close UDK, and select which map templates it should have:

   | Option | New Level window |
   |---|---|
   | **None** | Only the blank map, which UDK always has |
   | **UDK Default** | The Afternoon, Midday, Morning and Night Lighting maps that come with UDK |
   | **Recommended** | The recommended maps of the repository |
   | **Custom** | The maps that you check in the list. They can be from the repository, from UDK, or your own |

3. Click **Install**. The New Level window then shows exactly the checked maps. Only maps that are not on your computer yet are
   downloaded.

| Status | Meaning |
|---|---|
| Not installed | The New Level window does not show the map |
| Installed | The New Level window shows the map, and it is the current version |
| Update available | The repository has a newer version than the one that the plugin has installed. **Install** updates it |
| Different version | UDK's copy is not from the repository, such as a map that came with UDK, or it was edited. **Install** replaces it |

Maps that you have added to `Engine\Content\Maps\Templates` yourself are also in the list, as **In your UDK folder**.

### Changes to UDK

Each **Install** generates these files again:

| File | Content |
|---|---|
| `Engine\Content\MapTemplateIndex.upk` | The names and images of the maps |
| `Engine\Localization\INT\EditorMapTemplates.int` | Their titles |
| `UDKGame\Localization\INT\EditorMapTemplates.int` | The same as the other one |

- Maps of the repository are copied to `Engine\Content\Maps\Templates`, as `.umap` files. They are deleted when they are not
  selected anymore, unless you have edited them.
- The maps that come with UDK always stay in this folder, also if the New Level window does not show them, because UDK opens
  `Template_MidDay.umap` when it starts. Your own maps stay there as well.
- `Engine\Content\MapTemplates.upk` is not changed. It comes with UDK, and has the sky and the floor of UDK's own maps.
- Before the plugin replaces files that are not its own, it copies them to a new folder in
  `Development\MapTemplateManager\Backup`. The toolkit's log says which one.

### Adding maps

The available maps are in the [UDK-Map-Templates](https://github.com/RocketLeagueMapmaking/UDK-Map-Templates) repository. The
plugin checks it for changes when the tab is first opened, and when **Refresh** is clicked, so it does not need a new release.

`templates.json`, in the main folder of the repository, has an entry for each row of the plugin's list, in the same order:

```json
{
    "templates": [
        {
            "file": "Template_Soccar.udk",
            "thumbnail": "thumbnails/Template_Soccar.png",
            "title": "Soccar",
            "description": "A plain standard arena with goals, boost pads, spawns and collision",
            "author": "Rocket League Mapmaking",
            "version": "1.0.0",
            "recommended": true
        }
    ]
}
```

| Entry | Meaning |
|---|---|
| `file` | The map, a `.udk` or `.umap` file. Its name can only have letters, digits, `_` and `-`, and is also its name in UDK, so do not change it later |
| `thumbnail` | A `.png` file. It is cut to a square of 256 x 256 pixels for UDK |
| `title` | Its name in the plugin and in UDK's New Level window |
| `description`, `author` | Only for the plugin |
| `version` | To be raised when the map changes. The plugin notices any change of the file, and shows this number for it |
| `recommended` | Whether the **Recommended** option installs it |

The paths of both files start at the main folder of the repository. Maps without an entry are not in the list. If an entry has a
mistake, the toolkit's log says what it is.

Do not use Git LFS for the maps. GitHub accepts files of up to 100 MB without it.

## Code

- `src/MapTemplateManagerWidget.cpp`: the tab.
- `src/TemplateTasks.cpp`: installs the map templates, for the tab and for other plugins.
- `src/TemplateRepository.cpp`: reads `templates.json`, and downloads from GitHub.
- `src/MapTemplates.cpp`: the maps in the repository, as of the last download.
- `src/TemplateIndex.cpp`: reads and writes UDK's list of map templates, `MapTemplateIndex.upk` and `EditorMapTemplates.int`.
- `src/Dxt1.cpp`: compresses the images in it.
- `src/UdkFolder.cpp`: checks the UDK installation, and installs the map templates.
- `include/ToolkitPaths.hpp`: the folders that all plugins share with the toolkit.
- `include/PluginManifest.hpp`: the plugin's name, author and other metadata. The version is set by the build from the
  release tag.
- `src/MapTemplateManager.cpp`: the plugin interface loaded by the toolkit.

`RLMMInterface.hpp` must not be modified. It must match the version in RLMM Toolkit.

## Use from other plugins

Other plugins can install map templates, without including or linking anything. They find this plugin by its ID
`MapTemplateManager` with the toolkit's `findPlugin`, and its methods and signals by name:

```cpp
connect(mapTemplates, SIGNAL(taskProgress(int, QString)), this, SLOT(onProgress(int, QString)));
connect(mapTemplates, SIGNAL(taskFinished(bool, QString)), this, SLOT(onFinished(bool, QString)));

QString error;
const bool isSupported = QMetaObject::invokeMethod(mapTemplates, "installTemplates", Q_RETURN_ARG(QString, error),
    Q_ARG(QString, udk), Q_ARG(QString, "Recommended"));
```

| Method | Purpose |
|---|---|
| `QStringList templateSetNames()` | What can be installed: **UDK Default** and **Recommended** |
| `QVariantList availableTemplates(udk)` | All maps in the repository and in UDK. Each one is a `QVariantMap` with a `name`, `title` and `description`, and a list of `sets` that it belongs to |
| `void updateTemplates()` | Checks the repository for new maps, unless that has already worked. The signal `templatesChanged()` follows if it works |
| `QString installTemplates(udk, templateSet)` | Checks the repository for changes, downloads the maps that are missing, and installs them with backups, but without a prompt. Without an internet connection, this uses what is already downloaded. UDK must be closed |
| `QString installCustomTemplates(udk, names)` | The same for single maps, by their `name` |
| `void cancelTask()` | Cancels the download |

The returned text is empty if the task has started. Otherwise, it contains the reason and can be displayed. `taskFinished`
always follows a start, and its text says which maps were installed, or what went wrong. Only one task can run at a time,
including those of the tab, which shows the progress of both.

## Build

With Docker in Windows containers mode, in PowerShell:

```powershell
# Once, or when the Dockerfile changes (downloads several GB)
docker build -t rlmm-plugin-build -m 4g docker

# Every build
docker run --rm -m 4g -v "${PWD}:C:\src" rlmm-plugin-build
```

Copy the DLL from `dist` to a `plugins` folder next to `RLMMToolkit.exe`, and start the toolkit.

Without Docker, you need CMake 4.2, Visual Studio 2026's C++ tools and Qt. Set `CMAKE_PREFIX_PATH`
to your Qt folder, such as `C:\Qt\6.10.2\msvc2022_64`, and run:

```powershell
cmake -B build
cmake --build build --config Release
cmake --install build --config Release --prefix dist
```

Qt refuses to load a plugin that was built with a newer minor version than the toolkit, which uses
6.10. It also refuses a debug plugin in a release toolkit.

## Release

Push a tag such as `1.0.0`. GitHub Actions builds the plugin and attaches a zip to a new release.
In the toolkit, the Plugins tab can then add the plugin by the address of its GitHub repository.

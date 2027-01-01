# Map Template Manager

A plugin for [RLMM Toolkit](https://github.com/RocketLeagueMapmaking/RLMM-Toolkit) that manages the map templates in UDK's
**File > New Level** window.

## Usage

1. Select the UDK installation folder, which contains `Binaries`, `Engine` and `UDKGame`. It is the **UDK File Path** on the
   toolkit's Home tab, so changing one also changes the other.

### Adding maps

The available maps are in the [UDK-Map-Templates](https://github.com/RocketLeagueMapmaking/UDK-Map-Templates) repository. The
plugin checks it for changes when the tab is first opened, and when **Refresh** is clicked, so it does not need a new release.

- Push a `.umap` file, in any folder. Its name can only have letters, digits, `_` and `-`.
- Optional: a `.png` file with the same name in the same folder, such as `Template_Soccar.png`. It is the picture of the map.
- Optional: the entry of the map in `templates.json`, in the main folder of the repository:

  ```json
  {
      "Template_Soccar": {
          "title": "Soccar",
          "description": "A standard arena with goals, boost and spawns",
          "recommended": true
      }
  }
  ```

  Without a title, the plugin takes it from the name of the file. Without `recommended`, the map is not recommended.

Do not use Git LFS for the maps. GitHub accepts files of up to 100 MB without it.

## Code

- `src/MapTemplateManagerWidget.cpp`: the tab.
- `src/TemplateRepository.cpp`: downloads from GitHub.
- `src/MapTemplates.cpp`: the maps in the repository, as of the last download.
- `src/TemplateIndex.cpp`: reads and writes UDK's list of map templates, `MapTemplateIndex.upk` and `EditorMapTemplates.int`.
- `src/Dxt1.cpp`: compresses the images in it.
- `src/UdkFolder.cpp`: checks the UDK installation.
- `include/ToolkitPaths.hpp`: the folders that all plugins share with the toolkit.
- `include/PluginManifest.hpp`: the plugin's name, author and other metadata. The version is set by the build from the
  release tag.
- `src/MapTemplateManager.cpp`: the plugin interface loaded by the toolkit.

`RLMMInterface.hpp` must not be modified. It must match the version in RLMM Toolkit.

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

cmake_minimum_required(VERSION 3.21)
project(terminaali VERSION 0.17.1 LANGUAGES CXX)

# Without a build type there's no optimization at all, and output is drawn several times slower
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Release, RelWithDebInfo or Debug" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick Network)
find_package(Qt6 6.4 QUIET COMPONENTS DBus) # for desktop notifications; optional
# For the drop-down quick terminal as a proper panel on Wayland; optional
find_package(LayerShellQt CONFIG QUIET)
find_package(PkgConfig REQUIRED)
find_package(ZLIB REQUIRED) # compressed kitty graphics
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm>=0.3)
qt_standard_project_setup()

qt_add_executable(terminaali
    src/main.cpp
    src/ptyprocess.h src/ptyprocess.cpp
    src/terminalview.h src/terminalview.cpp src/terminalview_images.cpp src/terminalview_reflow.cpp src/terminalview_programs.cpp src/terminalview_paste.cpp
    src/packedline.h src/packedline.cpp
    src/opener.h src/opener.cpp
    src/keyencoder.h src/keyencoder.cpp
    src/shortcuts.h src/shortcuts.cpp
    src/graphics.h src/graphics.cpp
    src/filepicker.h src/filepicker.cpp
    src/notifier.h src/notifier.cpp
    src/colorscheme.h src/colorscheme.cpp
    src/config.h src/config.cpp
    src/instance.h src/instance.cpp
    src/quickpanel.h src/quickpanel.cpp
)
target_include_directories(terminaali PRIVATE src)

set_source_files_properties(qml/Theme.qml qml/Prefs.qml qml/Layouts.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(terminaali
    URI Terminaali
    VERSION 1.0
    QML_FILES
        qml/App.qml
        qml/Main.qml
        qml/Theme.qml
        qml/Cookie.qml qml/ProgressLine.qml
        qml/ContextMenu.qml
        qml/MenuEntry.qml
        qml/TabMenu.qml
        qml/TabStrip.qml
        qml/Session.qml
        qml/SearchBar.qml
        qml/ShortcutsPage.qml qml/HistoryPanel.qml qml/StickyCommand.qml
        qml/ConfirmDialog.qml
        qml/CommandPalette.qml qml/Layouts.qml qml/LayoutDialog.qml qml/PathDialog.qml qml/LazyPopup.qml
        qml/Prefs.qml
        qml/Switch.qml
        qml/Segmented.qml
        qml/ValueSlider.qml
        qml/SettingsPage.qml
)

# The app icon, built in for the window icon (also installed to the icon theme below)
qt_add_resources(terminaali "terminaali_icon" PREFIX "/" FILES data/terminaali.svg)
# Shell integration scripts, written out at start-up (see main.cpp)
qt_add_resources(terminaali "terminaali_shell" PREFIX "/" FILES
    data/shell-integration/terminaali.fish
    data/shell-integration/terminaali.bash
    data/shell-integration/terminaali.zsh)
target_compile_definitions(terminaali PRIVATE PROJECT_VERSION_STRING="${PROJECT_VERSION}")

# For systems that keep the parts of Qt in separate places, such as NixOS (see nix/package.nix).
# Setting QT_PLUGIN_PATH and the like instead would reach every program run in the terminal.
set(TERMINAALI_QT_PLUGINS "" CACHE STRING "More folders to load Qt plugins from, with : between them")
set(TERMINAALI_QML_MODULES "" CACHE STRING "More folders to load QML modules from, with : between them")
target_compile_definitions(terminaali PRIVATE TERMINAALI_QT_PLUGINS="${TERMINAALI_QT_PLUGINS}"
                                              TERMINAALI_QML_MODULES="${TERMINAALI_QML_MODULES}")

if(LayerShellQt_FOUND)
    target_link_libraries(terminaali PRIVATE LayerShellQt::Interface)
    # As 0xMMmmpp, so the code can use what each layer-shell-qt version added
    math(EXPR _lsq_version "(${LayerShellQt_VERSION_MAJOR} << 16) | (${LayerShellQt_VERSION_MINOR} << 8)" OUTPUT_FORMAT HEXADECIMAL)
    target_compile_definitions(terminaali PRIVATE TERMINAALI_HAVE_LAYERSHELL
                                                  TERMINAALI_LAYERSHELL_VERSION=${_lsq_version})
    message(STATUS "layer-shell-qt ${LayerShellQt_VERSION}: the quick terminal is a drop-down panel on Wayland")
else()
    message(STATUS "layer-shell-qt not found: the quick terminal is an ordinary window")
endif()
if(Qt6DBus_FOUND)
    target_link_libraries(terminaali PRIVATE Qt6::DBus)
    target_compile_definitions(terminaali PRIVATE TERMINAALI_HAVE_DBUS)
else()
    message(STATUS "Qt6 DBus not found: building without desktop notifications")
endif()
target_link_libraries(terminaali PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network PkgConfig::VTERM ZLIB::ZLIB util)

include(GNUInstallDirs)
install(TARGETS terminaali RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES terminaali.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/terminaali.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

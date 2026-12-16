cmake_minimum_required(VERSION 3.21)
project(terminaali VERSION 0.9.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Gui Qml Quick Network)
find_package(Qt6 6.4 QUIET COMPONENTS DBus) # for desktop notifications; optional
find_package(PkgConfig REQUIRED)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm>=0.3)
qt_standard_project_setup()

qt_add_executable(terminaali
    src/main.cpp
    src/ptyprocess.h src/ptyprocess.cpp
    src/terminalview.h src/terminalview.cpp
    src/notifier.h src/notifier.cpp
    src/colorscheme.h src/colorscheme.cpp
    src/config.h src/config.cpp
    src/instance.h src/instance.cpp
)
target_include_directories(terminaali PRIVATE src)

set_source_files_properties(qml/Theme.qml qml/Prefs.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(terminaali
    URI Terminaali
    VERSION 1.0
    QML_FILES
        qml/App.qml
        qml/Main.qml
        qml/Theme.qml
        qml/Cookie.qml
        qml/ContextMenu.qml
        qml/MenuEntry.qml
        qml/TabMenu.qml
        qml/TabStrip.qml
        qml/Session.qml
        qml/SearchBar.qml
        qml/ConfirmDialog.qml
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

if(Qt6DBus_FOUND)
    target_link_libraries(terminaali PRIVATE Qt6::DBus)
    target_compile_definitions(terminaali PRIVATE TERMINAALI_HAVE_DBUS)
else()
    message(STATUS "Qt6 DBus not found: building without desktop notifications")
endif()
target_link_libraries(terminaali PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network PkgConfig::VTERM util)

include(GNUInstallDirs)
install(TARGETS terminaali RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES terminaali.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/terminaali.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)

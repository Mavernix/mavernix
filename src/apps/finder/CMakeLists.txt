cmake_minimum_required(VERSION 3.16)
project(mavernix-finder VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)
if(QT_VERSION_MAJOR EQUAL 5 AND Qt5Widgets_VERSION VERSION_LESS 5.15)
    message(FATAL_ERROR "Qt 5.15 or newer is required")
endif()

add_executable(mavernix-finder
    src/main.cpp
    src/Theme.cpp
    src/Glyphs.cpp
    src/FileUtil.cpp
    src/Models.cpp
    src/FileOps.cpp
    src/Views.cpp
    src/Chrome.cpp
    src/Sidebar.cpp
    src/Dialogs.cpp
    src/FinderWindow.cpp
    src/Panels.cpp
    src/FilePanel.cpp
    src/CopyProgress.cpp
    src/DesktopMenu.cpp
    src/Volumes.cpp
    src/SmartFolders.cpp
    src/AlbumArt.cpp
    src/Alert.cpp
    src/Convert.cpp
)
target_compile_definitions(mavernix-finder PRIVATE
    MAVERNIX_FINDER_VERSION="${PROJECT_VERSION}"
    QT_NO_CAST_FROM_ASCII
    QT_DISABLE_DEPRECATED_BEFORE=0x050F00)
target_link_libraries(mavernix-finder PRIVATE Qt${QT_VERSION_MAJOR}::Widgets)

find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS DBus)
if(TARGET Qt${QT_VERSION_MAJOR}::DBus)
    target_sources(mavernix-finder PRIVATE src/DBusService.cpp src/DBusMenuExporter.cpp src/FileChooserPortal.cpp)
    target_compile_definitions(mavernix-finder PRIVATE HAVE_DBUS)
    target_link_libraries(mavernix-finder PRIVATE Qt${QT_VERSION_MAJOR}::DBus)
endif()
if(QT_VERSION_MAJOR EQUAL 6)
    find_package(Qt6 QUIET COMPONENTS Multimedia)
endif()
if(TARGET Qt6::Multimedia)
    target_sources(mavernix-finder PRIVATE src/MediaPreview.cpp)
    target_compile_definitions(mavernix-finder PRIVATE HAVE_MULTIMEDIA)
    target_link_libraries(mavernix-finder PRIVATE Qt6::Multimedia)
else()
    message(STATUS "Playing in previews off: install qt6-multimedia-dev to turn it on")
endif()

find_package(Qt${QT_VERSION_MAJOR} QUIET COMPONENTS GuiPrivate)
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
endif()
find_program(WAYLAND_SCANNER wayland-scanner)
if(TARGET Qt${QT_VERSION_MAJOR}::DBus AND TARGET Qt${QT_VERSION_MAJOR}::GuiPrivate AND WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER)
    set(APPMENU_XML ${CMAKE_CURRENT_SOURCE_DIR}/protocols/appmenu.xml)
    set(APPMENU_H ${CMAKE_CURRENT_BINARY_DIR}/wayland-appmenu-client-protocol.h)
    set(APPMENU_C ${CMAKE_CURRENT_BINARY_DIR}/wayland-appmenu-protocol.c)
    add_custom_command(OUTPUT ${APPMENU_H} COMMAND ${WAYLAND_SCANNER} client-header ${APPMENU_XML} ${APPMENU_H} DEPENDS ${APPMENU_XML})
    add_custom_command(OUTPUT ${APPMENU_C} COMMAND ${WAYLAND_SCANNER} private-code ${APPMENU_XML} ${APPMENU_C} DEPENDS ${APPMENU_XML})
    enable_language(C)
    target_sources(mavernix-finder PRIVATE src/WaylandAppMenu.cpp ${APPMENU_H} ${APPMENU_C})
    target_include_directories(mavernix-finder PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_definitions(mavernix-finder PRIVATE HAVE_WAYLAND_APPMENU)
    target_link_libraries(mavernix-finder PRIVATE Qt${QT_VERSION_MAJOR}::GuiPrivate PkgConfig::WAYLAND_CLIENT)
else()
    message(STATUS "Wayland top-bar menus off: install qt6-base-private-dev, libwayland-dev and libwayland-bin to turn them on")
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mavernix-finder PRIVATE -Wall -Wextra)
endif()

include(GNUInstallDirs)
install(TARGETS mavernix-finder RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/mavernix-finder.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/mavernix-startup-disk.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
if(TARGET Qt${QT_VERSION_MAJOR}::DBus)
    configure_file(data/org.freedesktop.impl.portal.desktop.mavernix.service.in
                   ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.mavernix.service @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.freedesktop.impl.portal.desktop.mavernix.service
            DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
    configure_file(data/org.mavernix.Finder.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.mavernix.Finder.service @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.mavernix.Finder.service DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services)
    install(FILES data/mavernix.portal DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal/portals)
    install(PROGRAMS data/use-finder-panels.py DESTINATION ${CMAKE_INSTALL_BINDIR} RENAME mavernix-use-finder-panels)
endif()
install(CODE "execute_process(COMMAND update-desktop-database \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/applications\" ERROR_QUIET)")

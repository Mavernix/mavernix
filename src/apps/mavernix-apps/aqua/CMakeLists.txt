add_library(mavernix-aqua STATIC
    src/AquaTheme.cpp
    src/AquaPaint.cpp
    src/AquaStyle.cpp
    src/AquaWindow.cpp
    src/AquaWidgets.cpp
    src/AquaApp.cpp
    src/AquaPopUp.cpp
    src/AquaArt.cpp
    src/AquaFileDialog.cpp
)
target_include_directories(mavernix-aqua PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(mavernix-aqua PUBLIC Qt6::Widgets Qt6::Network)
target_compile_definitions(mavernix-aqua PRIVATE QT_NO_CAST_FROM_ASCII)
if(TARGET Qt6::DBus)
    target_sources(mavernix-aqua PRIVATE src/DBusMenuExporter.cpp)
    target_compile_definitions(mavernix-aqua PUBLIC HAVE_DBUS)
    target_link_libraries(mavernix-aqua PUBLIC Qt6::DBus)
endif()
if(PkgConfig_FOUND)
    pkg_check_modules(WAYLAND_CLIENT QUIET IMPORTED_TARGET wayland-client)
endif()
find_program(WAYLAND_SCANNER wayland-scanner)
if(TARGET Qt6::DBus AND TARGET Qt6::GuiPrivate AND WAYLAND_CLIENT_FOUND AND WAYLAND_SCANNER)
    set(APPMENU_XML ${CMAKE_CURRENT_SOURCE_DIR}/protocols/appmenu.xml)
    set(APPMENU_H ${CMAKE_CURRENT_BINARY_DIR}/wayland-appmenu-client-protocol.h)
    set(APPMENU_C ${CMAKE_CURRENT_BINARY_DIR}/wayland-appmenu-protocol.c)
    add_custom_command(OUTPUT ${APPMENU_H} COMMAND ${WAYLAND_SCANNER} client-header ${APPMENU_XML} ${APPMENU_H} DEPENDS ${APPMENU_XML})
    add_custom_command(OUTPUT ${APPMENU_C} COMMAND ${WAYLAND_SCANNER} private-code ${APPMENU_XML} ${APPMENU_C} DEPENDS ${APPMENU_XML})
    enable_language(C)
    set(TOPLEVEL_XML ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml)
    set(TOPLEVEL_H ${CMAKE_CURRENT_BINARY_DIR}/wayland-wlr-foreign-toplevel-client-protocol.h)
    set(TOPLEVEL_C ${CMAKE_CURRENT_BINARY_DIR}/wayland-wlr-foreign-toplevel-protocol.c)
    add_custom_command(OUTPUT ${TOPLEVEL_H} COMMAND ${WAYLAND_SCANNER} client-header ${TOPLEVEL_XML} ${TOPLEVEL_H} DEPENDS ${TOPLEVEL_XML})
    add_custom_command(OUTPUT ${TOPLEVEL_C} COMMAND ${WAYLAND_SCANNER} private-code ${TOPLEVEL_XML} ${TOPLEVEL_C} DEPENDS ${TOPLEVEL_XML})
    target_sources(mavernix-aqua PRIVATE src/WaylandAppMenu.cpp ${APPMENU_H} ${APPMENU_C}
                   src/WaylandToplevels.cpp ${TOPLEVEL_H} ${TOPLEVEL_C})
    target_include_directories(mavernix-aqua PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_definitions(mavernix-aqua PUBLIC HAVE_WAYLAND_APPMENU)
    target_link_libraries(mavernix-aqua PUBLIC Qt6::GuiPrivate PkgConfig::WAYLAND_CLIENT)
else()
    message(STATUS "Wayland top-bar menus off: install qt6-base-private-dev, libwayland-dev and libwayland-bin")
endif()
set_target_properties(mavernix-aqua PROPERTIES POSITION_INDEPENDENT_CODE ON)

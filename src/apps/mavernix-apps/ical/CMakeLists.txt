find_package(Qt6 REQUIRED COMPONENTS PrintSupport Network)
add_executable(mavernix-ical
    src/main.cpp
    src/Store.cpp
    src/Icon.cpp
    src/Views.cpp
    src/ICal.cpp)
mavernix_app(mavernix-ical)
target_link_libraries(mavernix-ical PRIVATE Qt6::PrintSupport Qt6::Network)
if(TARGET Qt6::DBus)
    target_link_libraries(mavernix-ical PRIVATE Qt6::DBus)
    target_compile_definitions(mavernix-ical PRIVATE HAVE_DBUS)
endif()
install(FILES data/mavernix-ical.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/mavernix-apps)
install(FILES data/mavernix-ical-helper.desktop DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart)
configure_file(data/mavernix-ical-icon.service.in mavernix-ical-icon.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/mavernix-ical-icon.service data/mavernix-ical-icon.timer
        DESTINATION ${CMAKE_INSTALL_PREFIX}/lib/systemd/user)

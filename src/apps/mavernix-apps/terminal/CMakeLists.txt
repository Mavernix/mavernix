find_package(PkgConfig REQUIRED)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm)
find_package(Qt6 REQUIRED COMPONENTS PrintSupport)

add_executable(mavernix-terminal
    src/main.cpp
    src/Profiles.cpp
    src/TermView.cpp
    src/TermWindow.cpp
    src/Prefs.cpp)
target_link_libraries(mavernix-terminal PRIVATE PkgConfig::VTERM Qt6::PrintSupport util)
mavernix_app(mavernix-terminal)
install(FILES data/mavernix-terminal.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

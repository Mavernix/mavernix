pkg_check_modules(POPPLER REQUIRED IMPORTED_TARGET poppler-qt6)
find_package(Qt6 REQUIRED COMPONENTS PrintSupport Concurrent)
add_executable(mavernix-preview
    src/main.cpp
    src/Converter.cpp
    src/PageView.cpp
    src/PreviewWindow.cpp)
mavernix_app(mavernix-preview)
target_link_libraries(mavernix-preview PRIVATE PkgConfig::POPPLER Qt6::PrintSupport Qt6::Concurrent)
install(FILES data/mavernix-preview.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

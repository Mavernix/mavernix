add_executable(mavernix-app-styles src/main.cpp)
mavernix_app(mavernix-app-styles)
install(FILES data/mavernix-app-styles.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

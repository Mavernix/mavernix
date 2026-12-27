find_package(Qt6 REQUIRED COMPONENTS Multimedia Network)
add_executable(mavernix-itunes
    src/main.cpp
    src/Library.cpp
    src/Player.cpp
    src/Mpris.cpp
    src/Cider.cpp
    src/Lyrics.cpp
    src/Display.cpp
    src/Views.cpp
    src/StorePage.cpp
    src/DeviceSync.cpp
    src/ITunes.cpp)
mavernix_app(mavernix-itunes)
target_link_libraries(mavernix-itunes PRIVATE Qt6::Multimedia Qt6::Network)
if(PkgConfig_FOUND)
    pkg_check_modules(TAGLIB QUIET IMPORTED_TARGET taglib)
    pkg_check_modules(IMOBILEDEVICE QUIET IMPORTED_TARGET libimobiledevice-1.0 libplist-2.0)
    pkg_check_modules(LIBGPOD QUIET IMPORTED_TARGET libgpod-1.0 glib-2.0)
    pkg_check_modules(SQLITE3 QUIET IMPORTED_TARGET sqlite3)
endif()
if(TAGLIB_FOUND)
    target_link_libraries(mavernix-itunes PRIVATE PkgConfig::TAGLIB)
    target_compile_definitions(mavernix-itunes PRIVATE HAVE_TAGLIB)
else()
    message(STATUS "iTunes: TagLib not found; songs are named from their files (install libtag1-dev)")
endif()
if(IMOBILEDEVICE_FOUND)
    target_link_libraries(mavernix-itunes PRIVATE PkgConfig::IMOBILEDEVICE)
    target_compile_definitions(mavernix-itunes PRIVATE HAVE_LIBIMOBILEDEVICE)
else()
    message(STATUS "iTunes: libimobiledevice not found; iOS device syncing disabled")
endif()
if(LIBGPOD_FOUND)
    target_link_libraries(mavernix-itunes PRIVATE PkgConfig::LIBGPOD)
    target_compile_definitions(mavernix-itunes PRIVATE HAVE_LIBGPOD)
else()
    message(STATUS "iTunes: libgpod not found; classic iPod syncing disabled")
endif()
if(SQLITE3_FOUND)
    target_link_libraries(mavernix-itunes PRIVATE PkgConfig::SQLITE3)
    target_compile_definitions(mavernix-itunes PRIVATE HAVE_SQLITE3)
else()
    message(STATUS "iTunes: sqlite3 not found; native iTunes Library.itlp syncing disabled")
endif()
install(FILES data/mavernix-itunes.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

add_executable(mavernix-quicktime
    src/main.cpp
    src/Controller.cpp
    src/Engine.cpp
    src/MpvEngine.cpp
    src/PlayerWindow.cpp)
mavernix_app(mavernix-quicktime)
target_include_directories(mavernix-quicktime PRIVATE third_party)
find_package(Qt6 QUIET COMPONENTS OpenGLWidgets Multimedia)
if(TARGET Qt6::OpenGLWidgets)
    target_sources(mavernix-quicktime PRIVATE src/MpvGl.cpp)
    target_compile_definitions(mavernix-quicktime PRIVATE HAVE_MPV_GL)
    target_link_libraries(mavernix-quicktime PRIVATE Qt6::OpenGLWidgets)
endif()
if(TARGET Qt6::Multimedia)
    target_sources(mavernix-quicktime PRIVATE src/QtEngine.cpp)
    target_compile_definitions(mavernix-quicktime PRIVATE HAVE_QT_MULTIMEDIA)
    target_link_libraries(mavernix-quicktime PRIVATE Qt6::Multimedia)
endif()
install(FILES data/mavernix-quicktime.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

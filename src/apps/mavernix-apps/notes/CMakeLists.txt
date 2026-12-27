find_package(Qt6 REQUIRED COMPONENTS PrintSupport)
add_executable(mavernix-notes
    src/main.cpp
    src/NotesApp.cpp
    ../mail/src/Store.cpp)
target_include_directories(mavernix-notes PRIVATE ../mail/src)
mavernix_app(mavernix-notes)
target_link_libraries(mavernix-notes PRIVATE Qt6::PrintSupport)
install(FILES data/mavernix-notes.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

find_package(Qt6 REQUIRED COMPONENTS PrintSupport)
find_package(Qt6 QUIET COMPONENTS CorePrivate)

add_executable(mavernix-textedit
    src/main.cpp
    src/TextEdit.cpp
    src/Panels.cpp
    src/Ruler.cpp
    src/Formats.cpp)
target_link_libraries(mavernix-textedit PRIVATE Qt6::PrintSupport)
if(TARGET Qt6::GuiPrivate)
    target_link_libraries(mavernix-textedit PRIVATE Qt6::GuiPrivate)
    if(TARGET Qt6::CorePrivate)
        target_link_libraries(mavernix-textedit PRIVATE Qt6::CorePrivate)
    endif()
    target_compile_definitions(mavernix-textedit PRIVATE HAVE_QZIP)
endif()
mavernix_app(mavernix-textedit)
install(FILES data/mavernix-textedit.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

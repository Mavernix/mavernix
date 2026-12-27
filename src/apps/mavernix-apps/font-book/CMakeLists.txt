find_package(Qt6 REQUIRED COMPONENTS PrintSupport)
add_executable(mavernix-font-book
    src/main.cpp
    src/FontStore.cpp
    src/FontBook.cpp)
mavernix_app(mavernix-font-book)
target_link_libraries(mavernix-font-book PRIVATE Qt6::PrintSupport)
if(TARGET Qt6::DBus)
    target_link_libraries(mavernix-font-book PRIVATE Qt6::DBus)
    target_compile_definitions(mavernix-font-book PRIVATE HAVE_DBUS)
endif()
install(FILES data/mavernix-font-book.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

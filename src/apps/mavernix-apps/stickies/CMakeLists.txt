find_package(Qt6 REQUIRED COMPONENTS PrintSupport)
add_executable(mavernix-stickies
    src/main.cpp
    src/Stickies.cpp)
mavernix_app(mavernix-stickies)
target_link_libraries(mavernix-stickies PRIVATE Qt6::PrintSupport)
install(FILES data/mavernix-stickies.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

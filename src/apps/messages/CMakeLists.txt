cmake_minimum_required(VERSION 3.16)
project(mavernix-messages VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Widgets Network WebSockets)

add_executable(mavernix-messages
    src/main.cpp
    src/Store.cpp
    src/Gateway.cpp
    src/Client.cpp
    src/Images.cpp
    src/Style.cpp
    src/Markdown.cpp
    src/Chrome.cpp
    src/Sidebar.cpp
    src/EmojiPicker.cpp
    src/ChatView.cpp
    src/Composer.cpp
    src/Panels.cpp
    src/Notifier.cpp
    src/Demo.cpp
    src/MainWindow.cpp
)
target_compile_definitions(mavernix-messages PRIVATE
    MAVERNIX_MESSAGES_VERSION="${PROJECT_VERSION}"
    QT_NO_CAST_FROM_ASCII)
target_link_libraries(mavernix-messages PRIVATE Qt6::Widgets Qt6::Network Qt6::WebSockets)

find_package(Qt6 QUIET COMPONENTS DBus)
if(TARGET Qt6::DBus)
    target_compile_definitions(mavernix-messages PRIVATE HAVE_DBUS)
    target_link_libraries(mavernix-messages PRIVATE Qt6::DBus)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(mavernix-messages PRIVATE -Wall -Wextra)
endif()

include(GNUInstallDirs)
install(TARGETS mavernix-messages RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/mavernix-messages.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

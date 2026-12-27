find_package(Qt6 REQUIRED COMPONENTS PrintSupport Network)
add_executable(mavernix-mail
    src/main.cpp
    src/Store.cpp
    src/Paper.cpp
    src/Panels.cpp
    src/Notes.cpp
    src/MailView.cpp
    src/Mime.cpp
    src/Imap.cpp
    src/Smtp.cpp
    src/Account.cpp
    src/OAuth.cpp
    src/AccountSetup.cpp
    src/Compose.cpp
    src/MailIcons.cpp)
mavernix_app(mavernix-mail)
target_link_libraries(mavernix-mail PRIVATE Qt6::PrintSupport Qt6::Network)
install(FILES data/mavernix-mail.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)

// The Users & Groups pane: macOS-style user list, clickable profile picture
// picker (using installer-extracted User Pictures or custom image), password,
// and embedded Login Items tab.

#pragma once

#include <QWidget>

class Choices;
class QLabel;
class QListWidget;
class QPushButton;

class UsersPane : public QWidget
{
    Q_OBJECT

  public:
    UsersPane(Choices& choices, QWidget* parent = nullptr);

  private:
    void refreshAvatar();
    void openPicturePicker();

    Choices& choices;
    QListWidget* user_list = nullptr;
    QPushButton* avatar_button = nullptr;
    QLabel* full_name_label = nullptr;
    QLabel* role_label = nullptr;
    QString current_user;
    QString current_full_name;
    bool current_is_admin = false;
};

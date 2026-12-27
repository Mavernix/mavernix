
#pragma once

#include <QWidget>

class Choices;
class QCheckBox;
class QComboBox;
class QFileSystemWatcher;

class NotificationsPane : public QWidget
{
    Q_OBJECT

  public:
    NotificationsPane(Choices& choices, QWidget* parent = nullptr);

  private:
    void showCurrent();

    Choices& choices;
    QCheckBox* mountain_lion = nullptr;
    QComboBox* launch = nullptr;
    QComboBox* sidebar_style = nullptr;
    QFileSystemWatcher* watcher = nullptr;
};

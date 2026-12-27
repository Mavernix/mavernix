// The Software Update pane: checks Mavernix releases on GitHub
// (https://github.com/Davit-2100/Mavernix/releases) and system package updates.

#pragma once

#include <QWidget>

class Choices;
class QLabel;
class QListWidget;
class QNetworkAccessManager;
class QProcess;
class QPushButton;

class UpdatePane : public QWidget
{
    Q_OBJECT

  public:
    UpdatePane(Choices& choices, QWidget* parent = nullptr);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    void checkUpdates();
    void checkMavernixRelease();

    QLabel* mavernix_label = nullptr;
    QPushButton* release_button = nullptr;
    QString release_url;
    QNetworkAccessManager* net = nullptr;

    QLabel* status_label = nullptr;
    QListWidget* updates_list = nullptr;
    QPushButton* check_button = nullptr;
    QPushButton* update_button = nullptr;
    QProcess* checker = nullptr;
};

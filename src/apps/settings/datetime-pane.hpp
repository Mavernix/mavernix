// The Date & Time pane: timezone, NTP sync via timedatectl, and menu bar clock options.

#pragma once

#include <QWidget>

class Choices;
class QCheckBox;
class QComboBox;
class QLabel;

class DateTimePane : public QWidget
{
    Q_OBJECT

  public:
    DateTimePane(Choices& choices, QWidget* parent = nullptr);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    void refreshState();

    Choices& choices;
    QCheckBox* auto_time = nullptr;
    QComboBox* timezone_box = nullptr;
    QLabel* current_time = nullptr;
    QLabel* error_label = nullptr;
    QCheckBox* use_24h = nullptr;
    QCheckBox* show_day = nullptr;
    QCheckBox* show_seconds = nullptr;
    bool loading = false;
};

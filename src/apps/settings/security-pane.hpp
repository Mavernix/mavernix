// The Security & Privacy pane: screen lock timing, firewall toggle, and privacy actions.

#pragma once

#include <QWidget>

class Choices;
class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;

class SecurityPane : public QWidget
{
    Q_OBJECT

  public:
    SecurityPane(Choices& choices, QWidget* parent = nullptr);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    void refreshFirewall();

    Choices& choices;
    QCheckBox* lock_on_sleep = nullptr;
    QComboBox* lock_delay = nullptr;
    QLabel* fw_status = nullptr;
    QPushButton* fw_toggle = nullptr;
    QString fw_backend;
    bool fw_active = false;
    bool loading = false;
};

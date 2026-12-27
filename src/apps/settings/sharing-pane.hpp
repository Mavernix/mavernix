// The Sharing pane: computer hostname and SSH / Samba sharing services.

#pragma once

#include <QWidget>

class Choices;
class QCheckBox;
class QLabel;
class QLineEdit;

class SharingPane : public QWidget
{
    Q_OBJECT

  public:
    SharingPane(Choices& choices, QWidget* parent = nullptr);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    void refreshState();
    bool toggleService(const QString& unit, bool enable, bool userUnit = false);

    QLineEdit* host_edit = nullptr;
    QLabel* addr_label = nullptr;
    QCheckBox* ssh_box = nullptr;
    QCheckBox* smb_box = nullptr;
    QLabel* error_label = nullptr;
    bool loading = false;
};

// The Security & Privacy pane: screen lock timing, Fingerprint / fingerprint
// setup (with SDDM, sudo, and Polkit PAM toggles), firewall toggle, and
// privacy actions.

#pragma once

#include <QWidget>

class Choices;
class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QProcess;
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
    void refreshFingerprint();
    void refreshPamState();
    void setPamServiceEnabled(const QString& service, bool enable);
    void openEnrollDialog();
    void removeSelectedFinger();
    void removeAllFingers();
    static bool pamFileHasFprintd(const QString& path);
    static QString prettyFingerName(const QString& id);

    Choices& choices;
    QCheckBox* lock_on_sleep = nullptr;
    QComboBox* lock_delay = nullptr;
    QLabel* fw_status = nullptr;
    QPushButton* fw_toggle = nullptr;
    QString fw_backend;
    bool fw_active = false;

    // Fingerprint / Fingerprint tab
    QLabel* fp_status = nullptr;
    QListWidget* fp_list = nullptr;
    QPushButton* fp_add = nullptr;
    QPushButton* fp_remove = nullptr;
    QPushButton* fp_remove_all = nullptr;
    QCheckBox* fp_lock_screen = nullptr;
    QCheckBox* fp_pam_sddm = nullptr;
    QCheckBox* fp_pam_sudo = nullptr;
    QCheckBox* fp_pam_polkit = nullptr;
    QLabel* fp_pam_note = nullptr;
    QProcess* fp_list_proc = nullptr;
    QString fp_user;
    QStringList fp_enrolled;
    bool fp_tools_available = false;
    bool fp_device_ready = false;

    bool loading = false;
};

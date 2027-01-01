// The Fingerprint pane: macOS-style two-column biometric unlock setup with
// enrolled finger tiles, interactive enrollment dialog, and PAM toggles.

#pragma once

#include <QStringList>
#include <QWidget>

class Choices;
class QCheckBox;
class QHBoxLayout;
class QLabel;
class QProcess;

class FingerprintPane : public QWidget
{
    Q_OBJECT

  public:
    FingerprintPane(Choices& choices, QWidget* parent = nullptr);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    void refreshFingerprint();
    void refreshPamState();
    void rebuildTiles();
    void setPamServiceEnabled(const QString& service, bool enable);
    void openEnrollDialog();
    void removeFinger(const QString& finger);
    static bool pamFileHasFprintd(const QString& path);
    static QString prettyFingerName(const QString& id);

    Choices& choices;
    QString fp_name;
    QString fp_user;
    QStringList fp_enrolled;
    bool fp_tools_available = false;
    bool fp_device_ready = false;
    bool loading = false;

    QWidget* tiles_container = nullptr;
    QLabel* fp_status = nullptr;
    QCheckBox* fp_lock_screen = nullptr;
    QCheckBox* fp_pam_sddm = nullptr;
    QCheckBox* fp_pam_polkit = nullptr;
    QCheckBox* fp_pam_sudo = nullptr;
    QLabel* fp_pam_note = nullptr;
    QProcess* fp_list_proc = nullptr;
};

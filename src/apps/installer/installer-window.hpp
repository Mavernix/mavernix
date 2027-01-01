#pragma once

#include <QMainWindow>
#include <QString>

class QLabel;
class QProcess;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTemporaryDir;
class QTextEdit;

struct PackageMeta
{
    QString path;
    QString name;
    QString version;
    QString arch;
    QString size;
    QString description;
    bool isDeb = false;
    bool isTarZst = false;
};

class InstallerWindow : public QMainWindow
{
    Q_OBJECT

  public:
    explicit InstallerWindow(const QString& packagePath = QString(), QWidget* parent = nullptr);
    ~InstallerWindow() override;

  private:
    enum Step {
        Intro = 0,
        Destination = 1,
        InstallType = 2,
        Installing = 3,
        Summary = 4,
    };

    void loadPackage(const QString& path);
    void goToStep(int step);
    void updateSidebar();
    void startInstall();
    void runPacmanInstall(const QString& pkgPath, const QStringList& extraArgs = {}, bool allowConflictPrompt = true);
    void finishInstall(bool ok, const QString& message);

    PackageMeta pkg;
    int current_step = Intro;
    bool install_succeeded = false;

    QList<QLabel*> step_labels;
    QLabel* pkg_icon = nullptr;
    QLabel* heading_label = nullptr;
    QStackedWidget* pages = nullptr;

    QLabel* intro_title = nullptr;
    QLabel* intro_body = nullptr;
    QLabel* dest_disk = nullptr;
    QLabel* dest_free = nullptr;
    QLabel* type_summary = nullptr;
    QLabel* progress_status = nullptr;
    QProgressBar* progress_bar = nullptr;
    QTextEdit* install_log = nullptr;
    QLabel* summary_icon = nullptr;
    QLabel* summary_title = nullptr;
    QLabel* summary_detail = nullptr;

    QPushButton* back_btn = nullptr;
    QPushButton* next_btn = nullptr;
    QPushButton* choose_btn = nullptr;

    QProcess* active_proc = nullptr;
    QTemporaryDir* temp_dir = nullptr;
};

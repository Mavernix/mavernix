// The Printers & Scanners pane: lists CUPS printers, lets the user add
// discovered (IPP Everywhere / driverless) or manual printers, remove
// printers, set the default, pause/resume, print a test page, and manage jobs.

#pragma once

#include <QMap>
#include <QString>
#include <QVariantMap>
#include <QWidget>

class Choices;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;

struct PrinterInfo
{
    QString name;
    QString uri;
    QString location;
    QString status;
    bool paused = false;
    bool isDefault = false;
};

class PrintersPane : public QWidget
{
    Q_OBJECT

  public:
    PrintersPane(Choices& choices, QWidget* parent = nullptr);

  protected:
    void showEvent(QShowEvent* event) override;

  private:
    void refreshPrinters();
    void showSelected();
    void addPrinterDialog();
    void removeSelected();
    void openQueueDialog();
    void printTestPage();
    void togglePause();
    void setDefaultPrinter(const QString& name);
    bool runCupsAdmin(const QStringList& args, QString* errorOut = nullptr);
    QString word(const char* key, const char* fallback) const;

    QVariantMap words;
    QListWidget* printer_list = nullptr;
    QPushButton* add_button = nullptr;
    QPushButton* remove_button = nullptr;

    QLabel* detail_icon = nullptr;
    QLabel* detail_name = nullptr;
    QLabel* detail_status = nullptr;
    QLabel* detail_location = nullptr;
    QLabel* detail_uri = nullptr;
    QPushButton* queue_button = nullptr;
    QPushButton* test_button = nullptr;
    QPushButton* pause_button = nullptr;
    QPushButton* default_button = nullptr;
    QComboBox* default_combo = nullptr;
    QLabel* error_label = nullptr;

    QMap<QString, PrinterInfo> printers;
    QString default_name;
    bool refreshing = false;
};

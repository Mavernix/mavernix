#pragma once

#include <QIcon>
#include <QObject>
#include <QStringList>
#include <functional>

class QMenu;
class QMenuBar;
class QWidget;
class QLocalServer;

namespace Aqua {
class SingleInstance : public QObject {
    Q_OBJECT
public:
    bool claim(const QString &id, const QStringList &args);

signals:
    void received(const QStringList &args);

private:
    QLocalServer *m_server = nullptr;
};

struct AppInfo {
    QString name;
    QString version;
    QString copyright;
    QIcon icon;
    std::function<void()> preferences;
};

QMenu *addAppMenu(QMenuBar *bar, QWidget *window, const AppInfo &info);
QMenu *addWindowMenu(QMenuBar *bar, QWidget *window);
QMenu *addHelpMenu(QMenuBar *bar, const QString &appName, const QString &helpHtml);
}

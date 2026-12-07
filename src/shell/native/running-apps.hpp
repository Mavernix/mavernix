// Lists currently mapped top-level applications from Wayfire and lets the
// Force Quit dialog terminate unresponsive application PIDs owned by the user.

#pragma once

#include <QObject>
#include <QVariantList>

#include "compositor-socket.hpp"

class RunningApps : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)

  public:
    explicit RunningApps(QObject* parent = nullptr);

    QVariantList apps() const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE bool forceQuit(const QVariantList& pids);

  signals:
    void appsChanged();

  private:
    CompositorSocket compositor;
    QVariantList appList;
};

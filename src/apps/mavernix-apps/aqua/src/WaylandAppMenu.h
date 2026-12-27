#pragma once

#include <QDBusConnection>
#include <QString>

class QWindow;

namespace WaylandAppMenu {
bool available();
bool publish(QWindow *window, const QString &service, const QString &path);
void note(const QString &text);
QDBusConnection shellBus();
}

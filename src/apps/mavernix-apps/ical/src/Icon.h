#pragma once

#include <QDate>
#include <QImage>
#include <QIcon>

namespace DateIcon {
QImage draw(const QDate &date, int size);
QIcon icon(const QDate &date);
bool updateLauncher(QString *iconPath = nullptr);
bool mojaveStyle();
}

#pragma once

#include <QImage>
#include <QString>

namespace AlbumArt {
bool isMusic(const QString &path);
QImage cover(const QString &path);
}

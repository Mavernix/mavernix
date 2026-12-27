#pragma once

#include "AquaWidgets.h"

#include <QIcon>
#include <QImage>
#include <QString>

namespace Aqua {
QIcon artIcon(const QString &name);
QImage artImage(const QString &name);
Segmented::Glyph artGlyph(const QString &name, const Segmented::Glyph &fallback);
QIcon artTemplateIcon(const QString &name, const QColor &color, bool engraved = true);
}

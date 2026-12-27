#pragma once

#include <QString>
#include <QStringList>

namespace Markdown {
struct Result {
    QString html;
    bool jumbo = false;
    bool hasSpoiler = false;
};
Result toHtml(const QString &text, const QString &guildId, bool revealed, const QString &textColor);
QString toPlain(const QString &text, const QString &guildId);
QString escape(const QString &s);
}

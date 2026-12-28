#include "command-text.hpp"

#include <algorithm>

QString command_text(const QStringList& run)
{
    QStringList parts;
    parts.reserve(run.size());
    for (const QString& argument : run)
    {
        QString part = argument;
        part.replace(QLatin1Char('"'), QStringLiteral("\"\"\""));
        const bool has_space =
            std::any_of(argument.begin(), argument.end(), [](const QChar& letter) { return letter.isSpace(); });
        if (argument.isEmpty() || has_space)
        {
            part = QLatin1Char('"') + part + QLatin1Char('"');
        }
        parts.append(part);
    }
    return parts.join(QLatin1Char(' '));
}

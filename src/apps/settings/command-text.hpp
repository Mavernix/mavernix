// A command as one line of text, for a person to read and edit.

#pragma once

#include <QString>
#include <QStringList>

// The line that QProcess::splitCommand turns into `run` again. That knows only
// double quotes, three in a row being one that is meant. It has no way to
// write an empty argument, which is lost.
QString command_text(const QStringList& run);

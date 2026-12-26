// A window for making a shortcut that starts a program: its name, the
// program (one of those installed, or any command), and the keys.

#pragma once

#include <QDialog>
#include <QStringList>
#include <QVariantMap>

#include "shortcut-editor.hpp"
#include "shortcut-keys.hpp"

class QComboBox;
class QDialogButtonBox;
class QLabel;
class QLineEdit;

struct ProgramShortcut
{
    QString title;
    // The program and its arguments, as the config's [commands] holds them.
    QStringList run;
    Shortcut shortcut;
};

class ProgramShortcutDialog : public QDialog
{
    Q_OBJECT

  public:
    // Returns false if the person cancelled. When `initial` is given, the
    // dialog edits that shortcut instead of making a new one. OK takes
    // conflicting keys over.
    static bool ask(QWidget* parent, const QVariantMap& words, ProgramShortcut& made,
        const ConflictFinder& find_conflict, const ProgramShortcut* initial = nullptr);

    // Formats a command argument list for display or editing so
    // QProcess::splitCommand parses it back cleanly.
    static QString formatCommand(const QStringList& run);

  private:
    ProgramShortcutDialog(
        QWidget* parent, const QVariantMap& words, const ConflictFinder& find_conflict, const ProgramShortcut* initial);
    void checkInput();

    QLineEdit* title_field;
    QComboBox* program_list;
    QLineEdit* command_field;
    ShortcutEditor* editor;
    QLabel* problem_label;
    QDialogButtonBox* buttons;
    // The name the program list last put in the title field, so that
    // choosing another program replaces it but never a name the person typed.
    QString title_from_list;
};

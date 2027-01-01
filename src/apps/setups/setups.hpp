// The setups as the session's setups.py lists them, and the changes it makes.
// Its commands run one after the other beside the window, so two quick clicks
// never write the same file at once.

#pragma once

#include <QList>
#include <QObject>
#include <QProcess>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

class Setups : public QObject
{
    Q_OBJECT
    // What setups.py says of each setup; see its describe().
    Q_PROPERTY(QVariantList all READ all NOTIFY changed)
    // The versions of Mac OS X a new setup can start as.
    Q_PROPERTY(QStringList versions READ versions NOTIFY changed)
    // The programs left out of the application grid, in every setup.
    Q_PROPERTY(QStringList hiddenApps READ hiddenApps NOTIFY changed)
    // The desktop that runs: a setup's name, or one of its appearances'.
    Q_PROPERTY(QString running READ running NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)

  public:
    explicit Setups(QObject* parent = nullptr);

    QVariantList all() const { return setup_list; }
    QStringList versions() const { return known_versions; }
    QStringList hiddenApps() const { return hidden_apps; }
    QString running() const { return running_desktop; }
    // While a setup is switched to, made or put back. A picked feature and
    // reading the list anew hold up nobody.
    bool busy() const;
    QString problem() const { return problem_text; }

    // One of setups.py's commands with its arguments.
    Q_INVOKABLE void run(const QStringList& command);
    // Makes a feature's variant hold. The list has it at once; the file
    // follows, so quick clicks all count.
    Q_INVOKABLE void pick(const QString& setup, const QString& feature, const QString& variant);
    // Makes the session run the desktop called `name`.
    Q_INVOKABLE void use(const QString& name);
    Q_INVOKABLE void openThemeInstaller();
    Q_INVOKABLE void applyLoginScreen(const QString& desktopName);
    // A file dialog's answer as a path.
    Q_INVOKABLE QString pathOf(const QUrl& file) const { return file.toLocalFile(); }

  signals:
    void changed();
    void busyChanged();
    void problemChanged();
    // `create`, `copy` or `import` made a setup of this name.
    void created(const QString& name);
    // `inspect` read a file: { file, title, description, theme, behaves_as,
    // icons, names, notes }.
    void offered(const QVariantMap& setup);
    // `export` or `export-icons` wrote one: { file, notes }.
    void exported(const QVariantMap& result);
    // `import-icons` added some: { icons, names, notes }.
    void iconsAdded(const QVariantMap& result);

  private:
    void startNext();
    void finished(int exit_code, QProcess::ExitStatus status);
    void setProblem(const QString& text);

    QProcess process;
    // Each a program with its arguments; the first is the one that runs.
    QList<QStringList> waiting;
    QVariantList setup_list;
    QStringList known_versions;
    QStringList hidden_apps;
    QString running_desktop;
    QString problem_text;
};

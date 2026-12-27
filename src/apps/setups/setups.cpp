#include "setups.hpp"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

// The session's command that makes another desktop run (src/session/bin/).
static const QString switch_command = QStringLiteral("mavernix-switch");

Setups::Setups(QObject* parent) : QObject(parent)
{
    connect(&process, &QProcess::finished, this, &Setups::finished);
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        // Every other error also ends the process, which finished() reports.
        if (error == QProcess::FailedToStart)
        {
            setProblem(QStringLiteral("Could not start %1: %2").arg(process.program(), process.errorString()));
            waiting.clear();
            emit busyChanged();
        }
    });
}

bool Setups::busy() const
{
    return std::any_of(waiting.begin(), waiting.end(),
        [](const QStringList& command) { return command.value(2) != QStringLiteral("list"); });
}

void Setups::run(const QStringList& command)
{
    waiting.append(QStringList{QStringLiteral("python3"), QStringLiteral(SESSION_DIRECTORY "/setups.py")} + command);
    emit busyChanged();
    if (waiting.size() == 1)
    {
        startNext();
    }
}

void Setups::use(const QString& name)
{
    waiting.append({switch_command, name});
    emit busyChanged();
    if (waiting.size() == 1)
    {
        startNext();
    }
}

void Setups::openThemeInstaller()
{
    QProcess::startDetached(QStringLiteral("mavernix-theme-installer"), {});
}

void Setups::startNext()
{
    const QStringList command = waiting.first();
    process.start(command.first(), command.mid(1));
}

void Setups::setProblem(const QString& text)
{
    if (text != problem_text)
    {
        problem_text = text;
        emit problemChanged();
    }
}

void Setups::finished(int exit_code, QProcess::ExitStatus status)
{
    const QStringList command = waiting.first();
    const bool switched = command.first() == switch_command;
    const bool worked = status == QProcess::NormalExit && exit_code == 0;
    const QByteArray errors = process.readAllStandardError().trimmed();
    if (!errors.isEmpty())
    {
        qWarning("%s", errors.constData());
    }
    waiting.removeFirst();

    if (switched || !worked)
    {
        setProblem(worked ? QString()
                          : QStringLiteral("That did not work: %1").arg(QString::fromUtf8(errors).section('\n', -1)));
        if (switched)
        {
            run({QStringLiteral("list")});
        }
    }
    else
    {
        const QVariantMap answer = QJsonDocument::fromJson(process.readAllStandardOutput()).object().toVariantMap();
        setProblem(answer.value(QStringLiteral("problem")).toString());
        if (answer.contains(QStringLiteral("setups")))
        {
            setup_list = answer.value(QStringLiteral("setups")).toList();
            running_desktop = answer.value(QStringLiteral("running")).toString();
            emit changed();
        }
        if (answer.contains(QStringLiteral("created")))
        {
            emit created(answer.value(QStringLiteral("created")).toString());
        }
        // The shell reads some things only as it starts; windows stay open.
        if (answer.value(QStringLiteral("restart")).toBool())
        {
            const QString setup = command.value(3);
            for (const QVariant& one : std::as_const(setup_list))
            {
                const QVariantMap held = one.toMap();
                for (const QVariant& appearance : held.value(QStringLiteral("appearances")).toList())
                {
                    if (held.value(QStringLiteral("name")) == setup &&
                        appearance.toMap().value(QStringLiteral("name")) == running_desktop)
                    {
                        use(running_desktop);
                    }
                }
            }
        }
    }

    emit busyChanged();
    // run() above has started it already if it was the only one.
    if (!waiting.isEmpty() && process.state() == QProcess::NotRunning)
    {
        startNext();
    }
}

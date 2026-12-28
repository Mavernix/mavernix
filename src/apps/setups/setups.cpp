#include "setups.hpp"

#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

// The session's command that makes another desktop run (src/session/bin/).
static const QString switch_command = QStringLiteral("mavernix-switch");

static bool isPick(const QStringList& command)
{
    return command.value(2) == QStringLiteral("pick");
}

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
        [](const QStringList& command) { return command.value(2) != QStringLiteral("list") && !isPick(command); });
}

void Setups::pick(const QString& setup, const QString& feature, const QString& variant)
{
    for (QVariant& one : setup_list)
    {
        QVariantMap held = one.toMap();
        if (held.value(QStringLiteral("name")) != setup)
        {
            continue;
        }
        QVariantList features = held.value(QStringLiteral("features")).toList();
        for (QVariant& entry : features)
        {
            QVariantMap described = entry.toMap();
            if (described.value(QStringLiteral("name")) == feature)
            {
                described.insert(QStringLiteral("chosen"), variant);
                entry = described;
            }
        }
        held.insert(QStringLiteral("features"), features);
        one = held;
    }
    emit changed();
    // An earlier pick for the same feature that has not started is not needed
    // any more. The first in line runs already.
    for (qsizetype index = waiting.size() - 1; index > 0; --index)
    {
        const QStringList& command = waiting.at(index);
        if (isPick(command) && command.value(3) == setup && command.value(4) == feature)
        {
            waiting.removeAt(index);
        }
    }
    run({QStringLiteral("pick"), setup, feature, variant});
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
    // The same thing may go wrong twice, and is said twice.
    if (text != problem_text || !text.isEmpty())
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
        const QString problem = answer.value(QStringLiteral("problem")).toString();
        setProblem(problem);
        if (!problem.isEmpty() && isPick(command))
        {
            // The list says it holds, and it does not.
            run({QStringLiteral("list")});
        }
        // With more picks to come, this list is older than what the window shows.
        const bool stale = std::any_of(waiting.begin(), waiting.end(), isPick);
        if (answer.contains(QStringLiteral("setups")) && !stale)
        {
            setup_list = answer.value(QStringLiteral("setups")).toList();
            known_versions = answer.value(QStringLiteral("versions")).toStringList();
            hidden_apps = answer.value(QStringLiteral("hidden_apps")).toStringList();
            running_desktop = answer.value(QStringLiteral("running")).toString();
            emit changed();
        }
        if (answer.contains(QStringLiteral("created")))
        {
            emit created(answer.value(QStringLiteral("created")).toString());
        }
        if (answer.contains(QStringLiteral("offered")))
        {
            emit offered(answer.value(QStringLiteral("offered")).toMap());
        }
        if (answer.contains(QStringLiteral("exported")))
        {
            emit exported(answer.value(QStringLiteral("exported")).toMap());
        }
        if (answer.contains(QStringLiteral("icons_added")))
        {
            emit iconsAdded(answer.value(QStringLiteral("icons_added")).toMap());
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

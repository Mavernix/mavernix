#include "setups.hpp"

#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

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

void Setups::applyLoginScreen(const QString& desktopName)
{
    QString themeDir;
    QString themeName;
    QString chosenPic;
    for (const QVariant& one : std::as_const(setup_list))
    {
        const QVariantMap setup = one.toMap();
        for (const QVariant& entry : setup.value(QStringLiteral("appearances")).toList())
        {
            const QVariantMap app = entry.toMap();
            if (app.value(QStringLiteral("name")).toString() == desktopName)
            {
                themeDir = app.value(QStringLiteral("theme_dir")).toString();
                themeName = app.value(QStringLiteral("theme")).toString();
                chosenPic = app.value(QStringLiteral("picture")).toString();
                break;
            }
        }
        if (!themeDir.isEmpty())
        {
            break;
        }
        if (setup.value(QStringLiteral("name")).toString() == desktopName)
        {
            themeDir = setup.value(QStringLiteral("theme_dir")).toString();
        }
    }
    if (themeDir.isEmpty())
    {
        themeDir = QStandardPaths::locate(
            QStandardPaths::GenericDataLocation, QStringLiteral("mavernix/themes/%1").arg(desktopName),
            QStandardPaths::LocateDirectory);
    }
    QString sddmTheme = QStringLiteral("mavernix");
    QStringList candidates;
    const auto addCandidate = [&](const QString& raw) {
        if (raw.isEmpty())
            return;
        candidates << raw;
        if (raw.endsWith(QLatin1String("-dark")))
            candidates << raw.left(raw.size() - 5);
    };
    addCandidate(themeName);
    if (!themeDir.isEmpty())
        addCandidate(QFileInfo(themeDir).fileName());
    for (const QString& cand : candidates)
    {
        if (QFileInfo::exists(QStringLiteral("/usr/share/sddm/themes/mavernix-%1/theme.conf").arg(cand)))
        {
            sddmTheme = QStringLiteral("mavernix-") + cand;
            break;
        }
    }
    const QString sddmDir = QStringLiteral("/usr/share/sddm/themes/%1").arg(sddmTheme);
    const auto shellQuote = [](QString s) {
        s.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
        return QStringLiteral("'") + s + QStringLiteral("'");
    };

    QStringList copyCmds;
    QStringList bgCandidates;
    if (!chosenPic.isEmpty())
    {
        if (QFileInfo(chosenPic).isAbsolute())
            bgCandidates << chosenPic;
        else if (!themeDir.isEmpty())
            bgCandidates << (themeDir + QLatin1Char('/') + chosenPic)
                         << (themeDir + QStringLiteral("/wallpapers/") + chosenPic);
    }
    if (!themeDir.isEmpty())
    {
        for (const char* f : {"login-sleep.png", "login-restart.png", "login-shutdown.png"})
        {
            const QString src = themeDir + QStringLiteral("/images/%1").arg(QLatin1String(f));
            if (QFileInfo::exists(src))
                copyCmds << QStringLiteral("cp -f %1 %2").arg(
                    shellQuote(src), shellQuote(sddmDir + QLatin1Char('/') + QLatin1String(f)));
        }
        bgCandidates << (themeDir + QStringLiteral("/images/login-wallpaper.png"))
                     << (themeDir + QStringLiteral("/images/login-wallpaper.jpg"));
    }
    QString bgFile;
    for (const QString& cand : bgCandidates)
    {
        if (QFileInfo::exists(cand))
        {
            bgFile = QStringLiteral("login-wallpaper.") + QFileInfo(cand).suffix();
            copyCmds << QStringLiteral("cp -f %1 %2").arg(
                shellQuote(cand), shellQuote(sddmDir + QLatin1Char('/') + bgFile));
            break;
        }
    }
    const QString confUpdate = bgFile.isEmpty()
        ? QString()
        : QStringLiteral(" && sed -i 's|^background=.*|background=%1/%2|' %3")
              .arg(sddmDir, bgFile, shellQuote(sddmDir + QStringLiteral("/theme.conf")));
    const QString script = QStringLiteral(
        "mkdir -p /etc/sddm.conf.d && printf '[Theme]\\nCurrent=%1\\n' > /etc/sddm.conf.d/mavernix.conf%2%3")
        .arg(sddmTheme,
             copyCmds.isEmpty() ? QString() : QStringLiteral(" && ") + copyCmds.join(QStringLiteral(" && ")),
             confUpdate);
    QProcess proc;
    proc.start(QStringLiteral("pkexec"), {QStringLiteral("sh"), QStringLiteral("-c"), script});
    if (proc.waitForFinished(30000) && proc.exitCode() == 0)
    {
        setProblem(QString());
    }
    else
    {
        setProblem(QStringLiteral("Could not update /etc/sddm.conf.d/mavernix.conf."));
    }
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

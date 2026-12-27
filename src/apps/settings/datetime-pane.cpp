#include "datetime-pane.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

namespace {

QString runTimedatectl(const QStringList& args, int* exitCode = nullptr)
{
    QProcess proc;
    proc.start(QStringLiteral("timedatectl"), args);
    if (!proc.waitForFinished(5000))
    {
        if (exitCode)
            *exitCode = -1;
        return {};
    }
    if (exitCode)
        *exitCode = proc.exitCode();
    return QString::fromUtf8(proc.readAllStandardOutput());
}

bool runTimedatectlAdmin(const QStringList& args)
{
    int code = 0;
    runTimedatectl(args, &code);
    if (code == 0)
        return true;
    if (!QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
    {
        QProcess proc;
        proc.start(QStringLiteral("pkexec"), QStringList{QStringLiteral("timedatectl")} + args);
        return proc.waitForFinished(30000) && proc.exitCode() == 0;
    }
    return false;
}

} // namespace

DateTimePane::DateTimePane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    auto_time = new QCheckBox(QStringLiteral("Set date and time automatically"));
    timezone_box = new QComboBox;
    timezone_box->setMinimumWidth(260);
    current_time = new QLabel;

    use_24h = new QCheckBox(QStringLiteral("Use a 24-hour clock"));
    show_day = new QCheckBox(QStringLiteral("Show day of the week"));
    show_seconds = new QCheckBox(QStringLiteral("Show seconds"));

    const QString fmt = choices.value(QStringLiteral("panel"), QStringLiteral("clock_format")).toString();
    use_24h->setChecked(fmt.contains(QLatin1String("HH")) || !fmt.contains(QLatin1String("AP")));
    show_day->setChecked(fmt.contains(QLatin1String("ddd")));
    show_seconds->setChecked(fmt.contains(QLatin1String(":ss")));

    auto saveClockFormat = [this]() {
        if (loading)
            return;
        QString f;
        if (show_day->isChecked())
            f += QStringLiteral("ddd ");
        f += use_24h->isChecked() ? QStringLiteral("HH:mm") : QStringLiteral("h:mm");
        if (show_seconds->isChecked())
            f += QStringLiteral(":ss");
        if (!use_24h->isChecked())
            f += QStringLiteral(" AP");
        this->choices.set(QStringLiteral("panel"), QStringLiteral("clock_format"), f);
    };

    connect(use_24h, &QCheckBox::toggled, this, saveClockFormat);
    connect(show_day, &QCheckBox::toggled, this, saveClockFormat);
    connect(show_seconds, &QCheckBox::toggled, this, saveClockFormat);

    connect(auto_time, &QCheckBox::toggled, this, [this](bool on) {
        if (loading)
            return;
        error_label->hide();
        if (!runTimedatectlAdmin({QStringLiteral("set-ntp"), on ? QStringLiteral("true") : QStringLiteral("false")}))
        {
            error_label->setText(QStringLiteral("Could not change automatic time setting."));
            error_label->show();
        }
        refreshState();
    });

    connect(timezone_box, &QComboBox::currentTextChanged, this, [this](const QString& tz) {
        if (loading || tz.isEmpty())
            return;
        error_label->hide();
        if (!runTimedatectlAdmin({QStringLiteral("set-timezone"), tz}))
        {
            error_label->setText(QStringLiteral("Could not change time zone."));
            error_label->show();
        }
        refreshState();
    });

    error_label = new QLabel;
    error_label->setWordWrap(true);
    error_label->setStyleSheet(QStringLiteral("color: #c0392b;"));
    error_label->hide();

    auto* form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setVerticalSpacing(12);
    form->addRow(QStringLiteral("Current time:"), current_time);
    form->addRow(QString(), auto_time);
    form->addRow(QStringLiteral("Time zone:"), timezone_box);
    form->addRow(QStringLiteral("Menu bar clock:"), use_24h);
    form->addRow(QString(), show_day);
    form->addRow(QString(), show_seconds);
    form->addRow(QString(), error_label);

    auto* tick = new QTimer(this);
    tick->setInterval(1000);
    connect(tick, &QTimer::timeout, this, [this]() {
        current_time->setText(QDateTime::currentDateTime().toString(QStringLiteral("dddd, d MMMM yyyy  hh:mm:ss AP")));
    });
    tick->start();

    refreshState();
}

void DateTimePane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshState();
}

void DateTimePane::refreshState()
{
    loading = true;
    current_time->setText(QDateTime::currentDateTime().toString(QStringLiteral("dddd, d MMMM yyyy  hh:mm:ss AP")));

    if (timezone_box->count() == 0)
    {
        const QStringList zones = runTimedatectl({QStringLiteral("list-timezones")})
                                      .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        timezone_box->addItems(zones);
    }

    const QString props = runTimedatectl({QStringLiteral("show"), QStringLiteral("-p"), QStringLiteral("Timezone"),
                                          QStringLiteral("-p"), QStringLiteral("NTP"), QStringLiteral("--value")});
    const QStringList lines = props.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    if (lines.size() >= 2)
    {
        const int idx = timezone_box->findText(lines[0].trimmed());
        if (idx >= 0)
            timezone_box->setCurrentIndex(idx);
        auto_time->setChecked(lines[1].trimmed() == QLatin1String("yes"));
    }
    loading = false;
}

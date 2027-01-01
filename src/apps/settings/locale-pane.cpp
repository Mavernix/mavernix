#include "locale-pane.hpp"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QLocale>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>

#include "choices.hpp"

LocalePane::LocalePane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    locale_box = new QComboBox;
    locale_box->setMinimumWidth(220);

    QProcess locProc;
    locProc.start(QStringLiteral("locale"), {QStringLiteral("-a")});
    locProc.waitForFinished(2000);
    const QStringList allLocales = QString::fromUtf8(locProc.readAllStandardOutput())
                                       .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& l : allLocales)
    {
        if (l.contains(QLatin1String("utf8"), Qt::CaseInsensitive) || l.contains(QLatin1String("UTF-8")))
            locale_box->addItem(l);
    }
    const QString currentLang = qEnvironmentVariable("LANG");
    const int curIdx = locale_box->findText(currentLang, Qt::MatchFixedString);
    if (curIdx >= 0)
        locale_box->setCurrentIndex(curIdx);

    auto* apply_locale = new QPushButton(QStringLiteral("Apply System Locale"));
    apply_locale->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(apply_locale, &QPushButton::clicked, this, [this]() {
        const QString loc = locale_box->currentText();
        if (loc.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
            return;
        error_label->hide();
        QProcess p;
        p.start(QStringLiteral("pkexec"), {QStringLiteral("localectl"), QStringLiteral("set-locale"), QStringLiteral("LANG=%1").arg(loc)});
        if (!p.waitForFinished(30000) || p.exitCode() != 0)
        {
            error_label->setText(QStringLiteral("Could not update system locale."));
            error_label->show();
        }
    });

    temp_box = new QComboBox;
    temp_box->addItem(QStringLiteral("Celsius (°C)"), QStringLiteral("celsius"));
    temp_box->addItem(QStringLiteral("Fahrenheit (°F)"), QStringLiteral("fahrenheit"));

    week_box = new QComboBox;
    week_box->addItem(QStringLiteral("Monday"), QStringLiteral("monday"));
    week_box->addItem(QStringLiteral("Sunday"), QStringLiteral("sunday"));

    loading = true;
    const QString temp = choices.value(QStringLiteral("locale"), QStringLiteral("temperature_unit")).toString();
    const int tIdx = temp_box->findData(temp);
    if (tIdx >= 0)
        temp_box->setCurrentIndex(tIdx);
    const QString week = choices.value(QStringLiteral("locale"), QStringLiteral("first_day_of_week")).toString();
    const int wIdx = week_box->findData(week);
    if (wIdx >= 0)
        week_box->setCurrentIndex(wIdx);
    loading = false;

    connect(temp_box, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!loading && idx >= 0)
            this->choices.set(QStringLiteral("locale"), QStringLiteral("temperature_unit"), temp_box->itemData(idx).toString());
    });
    connect(week_box, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!loading && idx >= 0)
            this->choices.set(QStringLiteral("locale"), QStringLiteral("first_day_of_week"), week_box->itemData(idx).toString());
    });

    auto* kb_btn = new QPushButton(QStringLiteral("Keyboard Preferences…"));
    kb_btn->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(kb_btn, &QPushButton::clicked, this, []() {
        QProcess::startDetached(QStringLiteral("mavernix-settings"), {QStringLiteral("keyboard")});
    });

    error_label = new QLabel;
    error_label->setStyleSheet(QStringLiteral("color: #c0392b;"));
    error_label->hide();

    auto* form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setVerticalSpacing(14);
    form->addRow(QStringLiteral("System locale:"), locale_box);
    form->addRow(QString(), apply_locale);
    form->addRow(QStringLiteral("Temperature:"), temp_box);
    form->addRow(QStringLiteral("First day of week:"), week_box);
    form->addRow(QString(), kb_btn);
    form->addRow(QString(), error_label);
}

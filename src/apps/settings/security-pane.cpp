#include "security-pane.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QVBoxLayout>

#include "choices.hpp"
#include "pane-parts.hpp"

SecurityPane::SecurityPane(Choices& choices, QWidget* parent) : QWidget(parent), choices(choices)
{
    auto* tabs = new QTabWidget(this);

    // --- General tab ---
    auto* gen = new QWidget;
    lock_on_sleep = new QCheckBox(QStringLiteral("Require password after sleep or screen saver begins"));
    lock_delay = new QComboBox;
    lock_delay->addItem(QStringLiteral("Immediately"), 0);
    lock_delay->addItem(QStringLiteral("5 seconds"), 5);
    lock_delay->addItem(QStringLiteral("1 minute"), 60);
    lock_delay->addItem(QStringLiteral("5 minutes"), 300);

    loading = true;
    const QVariant lockVal = choices.value(QStringLiteral("energy"), QStringLiteral("lock_on_sleep"));
    lock_on_sleep->setChecked(lockVal.isValid() ? lockVal.toBool() : true);
    const int delayVal = choices.value(QStringLiteral("energy"), QStringLiteral("lock_delay_s")).toInt();
    const int dIdx = lock_delay->findData(delayVal);
    lock_delay->setCurrentIndex(dIdx >= 0 ? dIdx : 0);
    lock_delay->setEnabled(lock_on_sleep->isChecked());
    loading = false;

    connect(lock_on_sleep, &QCheckBox::toggled, this, [this](bool on) {
        lock_delay->setEnabled(on);
        if (!loading)
            this->choices.set(QStringLiteral("energy"), QStringLiteral("lock_on_sleep"), on);
    });
    connect(lock_delay, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (!loading && idx >= 0)
            this->choices.set(QStringLiteral("energy"), QStringLiteral("lock_delay_s"),
                lock_delay->itemData(idx).toInt());
    });

    auto* lock_now = new QPushButton(QStringLiteral("Lock Screen Now"));
    lock_now->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(lock_now, &QPushButton::clicked, this, []() {
        QProcess::startDetached(QStringLiteral("loginctl"), {QStringLiteral("lock-session")});
    });

    auto* gen_form = new QFormLayout(gen);
    gen_form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    gen_form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    gen_form->setVerticalSpacing(14);
    gen_form->addRow(QString(), lock_on_sleep);
    gen_form->addRow(QStringLiteral("Delay:"), lock_delay);
    gen_form->addRow(QString(), lock_now);
    tabs->addTab(gen, QStringLiteral("General"));

    // --- Firewall tab ---
    auto* fw = new QWidget;
    fw_status = new QLabel;
    fw_toggle = new QPushButton;
    fw_toggle->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(fw_toggle, &QPushButton::clicked, this, [this]() {
        if (fw_backend.isEmpty() || QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
            return;
        QStringList args;
        if (fw_backend == QLatin1String("ufw"))
            args = {QStringLiteral("ufw"), fw_active ? QStringLiteral("disable") : QStringLiteral("enable")};
        else
            args = {QStringLiteral("systemctl"), fw_active ? QStringLiteral("stop") : QStringLiteral("start"),
                QStringLiteral("firewalld")};
        QProcess proc;
        proc.start(QStringLiteral("pkexec"), args);
        proc.waitForFinished(30000);
        refreshFirewall();
    });

    auto* fw_form = new QFormLayout(fw);
    fw_form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    fw_form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    fw_form->setVerticalSpacing(14);
    fw_form->addRow(QStringLiteral("Firewall:"), fw_status);
    fw_form->addRow(QString(), fw_toggle);
    tabs->addTab(fw, QStringLiteral("Firewall"));

    // --- Privacy tab ---
    auto* priv = new QWidget;
    auto* priv_note = new QLabel(QStringLiteral("Manage desktop history and recent items."));
    priv_note->setWordWrap(true);
    auto* clear_recent = new QPushButton(QStringLiteral("Clear Recent Items"));
    clear_recent->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(clear_recent, &QPushButton::clicked, this, [this]() {
        this->choices.set(QStringLiteral("panel"), QStringLiteral("recent_items"), QStringList());
        QMessageBox::information(this, QStringLiteral("Privacy"), QStringLiteral("Recent items cleared."));
    });
    auto* priv_form = new QFormLayout(priv);
    priv_form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    priv_form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    priv_form->setVerticalSpacing(14);
    priv_form->addRow(QString(), priv_note);
    priv_form->addRow(QString(), clear_recent);
    tabs->addTab(priv, QStringLiteral("Privacy"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(tabs);

    refreshFirewall();
}

void SecurityPane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshFirewall();
}

void SecurityPane::refreshFirewall()
{
    if (!QStandardPaths::findExecutable(QStringLiteral("ufw")).isEmpty())
    {
        fw_backend = QStringLiteral("ufw");
        QProcess p;
        p.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("ufw")});
        p.waitForFinished(2000);
        fw_active = (p.exitCode() == 0);
    }
    else if (!QStandardPaths::findExecutable(QStringLiteral("firewall-cmd")).isEmpty())
    {
        fw_backend = QStringLiteral("firewalld");
        QProcess p;
        p.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), QStringLiteral("firewalld")});
        p.waitForFinished(2000);
        fw_active = (p.exitCode() == 0);
    }
    else
    {
        fw_backend.clear();
        fw_active = false;
    }

    if (fw_backend.isEmpty())
    {
        fw_status->setText(QStringLiteral("No supported firewall (ufw or firewalld) installed."));
        fw_toggle->setVisible(false);
    }
    else
    {
        fw_status->setText(
            fw_active ? QStringLiteral("On (%1)").arg(fw_backend) : QStringLiteral("Off (%1)").arg(fw_backend));
        fw_toggle->setText(fw_active ? QStringLiteral("Turn Off Firewall") : QStringLiteral("Turn On Firewall"));
        fw_toggle->setVisible(true);
    }
}

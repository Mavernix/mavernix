#include "sharing-pane.hpp"

#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostInfo>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>

namespace {

bool serviceExists(const QString& unit)
{
    QProcess p;
    p.start(QStringLiteral("systemctl"), {QStringLiteral("list-unit-files"), unit});
    p.waitForFinished(2000);
    return QString::fromUtf8(p.readAllStandardOutput()).contains(unit);
}

bool serviceActive(const QString& unit)
{
    QProcess p;
    p.start(QStringLiteral("systemctl"), {QStringLiteral("is-active"), unit});
    p.waitForFinished(2000);
    return p.exitCode() == 0;
}

} // namespace

SharingPane::SharingPane(Choices&, QWidget* parent) : QWidget(parent)
{
    host_edit = new QLineEdit;
    host_edit->setFixedWidth(240);
    auto* apply_host = new QPushButton(QStringLiteral("Apply"));
    apply_host->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);

    connect(apply_host, &QPushButton::clicked, this, [this]() {
        const QString name = host_edit->text().trimmed();
        if (name.isEmpty())
            return;
        error_label->hide();
        QProcess p;
        p.start(QStringLiteral("hostnamectl"), {QStringLiteral("set-hostname"), name});
        if (!p.waitForFinished(5000) || p.exitCode() != 0)
        {
            if (!QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
            {
                QProcess e;
                e.start(QStringLiteral("pkexec"), {QStringLiteral("hostnamectl"), QStringLiteral("set-hostname"), name});
                if (!e.waitForFinished(30000) || e.exitCode() != 0)
                {
                    error_label->setText(QStringLiteral("Could not change computer name."));
                    error_label->show();
                }
            }
        }
        refreshState();
    });

    auto* host_row = new QHBoxLayout;
    host_row->setSpacing(8);
    host_row->addWidget(host_edit);
    host_row->addWidget(apply_host);
    host_row->addStretch();

    addr_label = new QLabel;
    ssh_box = new QCheckBox(QStringLiteral("Remote Login (SSH)"));
    smb_box = new QCheckBox(QStringLiteral("File Sharing (Samba)"));

    connect(ssh_box, &QCheckBox::toggled, this, [this](bool on) {
        if (loading)
            return;
        if (!toggleService(QStringLiteral("sshd.service"), on))
            refreshState();
    });
    connect(smb_box, &QCheckBox::toggled, this, [this](bool on) {
        if (loading)
            return;
        if (!toggleService(QStringLiteral("smb.service"), on))
            refreshState();
    });

    error_label = new QLabel;
    error_label->setStyleSheet(QStringLiteral("color: #c0392b;"));
    error_label->hide();

    auto* form = new QFormLayout(this);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    form->setFormAlignment(Qt::AlignHCenter | Qt::AlignTop);
    form->setVerticalSpacing(14);
    form->addRow(QStringLiteral("Computer Name:"), host_row);
    form->addRow(QStringLiteral("Local address:"), addr_label);
    form->addRow(QStringLiteral("Services:"), ssh_box);
    form->addRow(QString(), smb_box);
    form->addRow(QString(), error_label);

    refreshState();
}

void SharingPane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    refreshState();
}

bool SharingPane::toggleService(const QString& unit, bool enable, bool)
{
    error_label->hide();
    const QString action = enable ? QStringLiteral("enable") : QStringLiteral("disable");
    if (QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty())
        return false;
    QProcess p;
    p.start(QStringLiteral("pkexec"), {QStringLiteral("systemctl"), action, QStringLiteral("--now"), unit});
    if (!p.waitForFinished(30000) || p.exitCode() != 0)
    {
        error_label->setText(QStringLiteral("Could not %1 %2.").arg(action, unit));
        error_label->show();
        return false;
    }
    refreshState();
    return true;
}

void SharingPane::refreshState()
{
    loading = true;
    const QString host = QHostInfo::localHostName();
    host_edit->setText(host);
    const QString user = qEnvironmentVariable("USER");
    addr_label->setText(QStringLiteral("ssh %1@%2.local").arg(user, host));

    ssh_box->setEnabled(serviceExists(QStringLiteral("sshd.service")));
    ssh_box->setChecked(serviceActive(QStringLiteral("sshd.service")));

    smb_box->setEnabled(serviceExists(QStringLiteral("smb.service")));
    smb_box->setChecked(serviceActive(QStringLiteral("smb.service")));
    loading = false;
}

#include "update-pane.hpp"

#include <QDesktopServices>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>
#include <QVersionNumber>

#include "choices.hpp"
#include "pane-parts.hpp"

#ifndef MAVERNIX_VERSION
#define MAVERNIX_VERSION "0.6.2"
#endif

static const char* kReleasesUrl = "https://github.com/Davit-2100/Mavernix/releases";
static const char* kLatestApiUrl = "https://api.github.com/repos/Davit-2100/Mavernix/releases/latest";

UpdatePane::UpdatePane(Choices&, QWidget* parent) : QWidget(parent)
{
    net = new QNetworkAccessManager(this);
    release_url = QString::fromLatin1(kReleasesUrl);

    auto* mavernix_box = new QFrame;
    mavernix_box->setFrameShape(QFrame::StyledPanel);
    mavernix_label = new QLabel(QStringLiteral("Checking Mavernix %1 for updates…").arg(QStringLiteral(MAVERNIX_VERSION)));
    mavernix_label->setWordWrap(true);
    release_button = new QPushButton(QStringLiteral("View Releases…"));
    release_button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    connect(release_button, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl(release_url));
    });

    auto* d_row = new QHBoxLayout(mavernix_box);
    d_row->setContentsMargins(12, 10, 12, 10);
    d_row->addWidget(mavernix_label, 1);
    d_row->addWidget(release_button);

    status_label = new QLabel(QStringLiteral("Checking system packages…"));
    updates_list = new QListWidget;
    updates_list->setFixedHeight(190);

    check_button = new QPushButton(QStringLiteral("Check Now"));
    update_button = new QPushButton(QStringLiteral("Update System…"));
    update_button->setEnabled(false);
    auto* app_store_btn = new QPushButton(QStringLiteral("Open App Store…"));

    connect(check_button, &QPushButton::clicked, this, [this]() {
        checkMavernixRelease();
        checkUpdates();
    });
    connect(update_button, &QPushButton::clicked, this, []() {
        const QString term = QStandardPaths::findExecutable(QStringLiteral("mavernix-terminal")).isEmpty()
            ? QStringLiteral("foot")
            : QStringLiteral("mavernix-terminal");
        QProcess::startDetached(term, {QStringLiteral("-e"), QStringLiteral("sh"), QStringLiteral("-c"),
                                       QStringLiteral("sudo pacman -Syu; echo 'Press Enter to close'; read _")});
    });
    connect(app_store_btn, &QPushButton::clicked, this, []() {
        QProcess::startDetached(QStringLiteral("mavernix-app-store"), {});
    });

    auto* btns = new QHBoxLayout;
    btns->setSpacing(8);
    btns->addWidget(check_button);
    btns->addWidget(update_button);
    btns->addStretch();
    btns->addWidget(app_store_btn);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(mavernix_box);
    layout->addWidget(status_label);
    layout->addWidget(updates_list);
    layout->addLayout(btns);
    layout->addStretch();
}

void UpdatePane::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    checkMavernixRelease();
    if (updates_list->count() == 0 && !checker)
        checkUpdates();
}

void UpdatePane::checkMavernixRelease()
{
    mavernix_label->setText(QStringLiteral("Checking Mavernix %1 for updates…").arg(QStringLiteral(MAVERNIX_VERSION)));
    QNetworkRequest req{QUrl(QString::fromLatin1(kLatestApiUrl))};
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mavernix/%1").arg(QStringLiteral(MAVERNIX_VERSION)));
    req.setRawHeader("Accept", "application/vnd.github+json");
    req.setTransferTimeout(10000);

    QNetworkReply* reply = net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
        {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status == 404)
                mavernix_label->setText(QStringLiteral("Mavernix %1 — no releases published yet.").arg(QStringLiteral(MAVERNIX_VERSION)));
            else
                mavernix_label->setText(QStringLiteral("Mavernix %1 — could not check GitHub releases.").arg(QStringLiteral(MAVERNIX_VERSION)));
            release_url = QString::fromLatin1(kReleasesUrl);
            release_button->setText(QStringLiteral("View Releases…"));
            return;
        }

        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        QString tag = obj.value(QStringLiteral("tag_name")).toString().trimmed();
        const QString html = obj.value(QStringLiteral("html_url")).toString().trimmed();
        release_url = html.isEmpty() ? QString::fromLatin1(kReleasesUrl) : html;

        QString cleanTag = tag;
        if (cleanTag.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
            cleanTag = cleanTag.mid(1);

        const QVersionNumber latest = QVersionNumber::fromString(cleanTag);
        const QVersionNumber current = QVersionNumber::fromString(QStringLiteral(MAVERNIX_VERSION));
        if (!latest.isNull() && QVersionNumber::compare(latest, current) > 0)
        {
            mavernix_label->setText(QStringLiteral("Mavernix %1 is available (installed: %2).")
                                         .arg(tag, QStringLiteral(MAVERNIX_VERSION)));
            release_button->setText(QStringLiteral("Download Update…"));
        }
        else
        {
            mavernix_label->setText(QStringLiteral("Mavernix %1 is up to date.").arg(QStringLiteral(MAVERNIX_VERSION)));
            release_button->setText(QStringLiteral("View Releases…"));
        }
    });
}

void UpdatePane::checkUpdates()
{
    if (checker)
        return;
    updates_list->clear();
    update_button->setEnabled(false);
    check_button->setEnabled(false);
    status_label->setText(QStringLiteral("Checking system packages…"));

    const QString cu = QStandardPaths::findExecutable(QStringLiteral("checkupdates"));
    const QString prog = cu.isEmpty() ? QStringLiteral("pacman") : cu;
    const QStringList args = cu.isEmpty() ? QStringList{QStringLiteral("-Qu")} : QStringList{};

    checker = new QProcess(this);
    connect(checker, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this](int, QProcess::ExitStatus) {
        const QStringList lines = QString::fromUtf8(checker->readAllStandardOutput())
                                      .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        updates_list->addItems(lines);
        if (lines.isEmpty())
            status_label->setText(QStringLiteral("System packages are up to date."));
        else
            status_label->setText(QStringLiteral("%1 system package update(s) available:").arg(lines.size()));
        update_button->setEnabled(!lines.isEmpty());
        check_button->setEnabled(true);
        checker->deleteLater();
        checker = nullptr;
    });
    checker->start(prog, args);
}

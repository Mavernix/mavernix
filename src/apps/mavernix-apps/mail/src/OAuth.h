#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <functional>

namespace OAuth {
struct OnlineAccount {
    QString id;
    QString provider;
    QString email;
    QString name;
    QString imapHost, imapUser, smtpHost;
    bool imapSsl = true, smtpSsl = false;
};

bool available();
bool canAddAccounts();
QList<OnlineAccount> accounts(const QStringList &providers = {});
bool addAccount(const QString &provider);
void token(const QString &id, const std::function<void(const QString &token, const QString &error)> &done);
QByteArray xoauth2(const QString &user, const QString &token);

class Watcher : public QObject {
    Q_OBJECT
public:
    explicit Watcher(QObject *parent = nullptr);
signals:
    void accountsChanged();
private slots:
    void onChanged();
};
}

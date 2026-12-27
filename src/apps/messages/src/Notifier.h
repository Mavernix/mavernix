#pragma once

#include <QHash>
#include <QObject>

class Notifier : public QObject {
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);
    void notify(const QString &title, const QString &body, const QString &channelId);
    void playSound(bool incoming);

signals:
    void activated(const QString &channelId);

private slots:
    void actionInvoked(uint id, const QString &action);

private:
    QHash<uint, QString> m_ids;
};

#pragma once

#include "FileOps.h"

#include <QList>
#include <QString>

class QMenu;
class QWidget;

namespace Convert {
struct Target {
    QString id;
    QString label;
    QString ext;
    QString missing;
};

QList<Target> targetsFor(const QStringList &paths);
void populate(QMenu *menu, QWidget *parent, const QStringList &paths);
void run(QWidget *parent, const QStringList &paths, const Target &target);
}

class ConvertJob : public FileJob {
    Q_OBJECT
public:
    ConvertJob(const QVector<Item> &items, const Convert::Target &target, QObject *parent = nullptr);
    QStringList complete(QWidget *owner);

protected:
    void run() override;

private:
    bool convert(const Item &item, QString *error, qint64 size);
    bool runTool(const QString &program, const QStringList &args, QString *error, qint64 size, double durationSec = 0);
    Convert::Target m_target;
    QStringList m_failed;
    QStringList m_made;
};

// Reads and watches recently used local documents from recently-used.xbel
// for the Apple menu's Recent Items submenu.

#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QVariantList>

class RecentItems : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList documents READ documents NOTIFY documentsChanged)

  public:
    explicit RecentItems(QObject* parent = nullptr);

    QVariantList documents() const;
    Q_INVOKABLE void clearDocuments();

  signals:
    void documentsChanged();

  private:
    void watchTargets();
    void reload();

    QString xbelPath;
    QVariantList recentDocs;
    QFileSystemWatcher watcher;
};

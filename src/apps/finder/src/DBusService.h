#pragma once

#include <QObject>
#include <QStringList>
#include <functional>

class FileManagerService : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.FileManager1")
public:
    using Opener = std::function<void(const QStringList &paths, bool reveal)>;

    explicit FileManagerService(Opener open, QObject *parent = nullptr);
    bool registerOnBus();
    static bool forwardToRunning(const QStringList &paths);

public slots:
    void ShowFolders(const QStringList &uris, const QString &startupId);
    void ShowItems(const QStringList &uris, const QString &startupId);
    void ShowItemProperties(const QStringList &uris, const QString &startupId);

private:
    Opener m_open;
};

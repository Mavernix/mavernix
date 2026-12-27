#include "DBusService.h"

#include "FileUtil.h"

#include "Dialogs.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusReply>
#include <QFileInfo>
#include <QUrl>

static const char kService[] = "org.freedesktop.FileManager1";
static const char kOwnService[] = "org.mavernix.Finder";
static const char kPath[] = "/org/freedesktop/FileManager1";

static QStringList localPaths(const QStringList &uris)
{
    QStringList out;
    for (const QString &u : uris) {
        const QString p = FileUtil::pathForLocation(u);
        if (!p.isEmpty() && QFileInfo::exists(p))
            out << QFileInfo(p).absoluteFilePath();
    }
    return out;
}

FileManagerService::FileManagerService(Opener open, QObject *parent)
    : QObject(parent)
    , m_open(std::move(open))
{
}

bool FileManagerService::registerOnBus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return true;
    QDBusConnectionInterface *iface = bus.interface();
    const QDBusReply<QDBusConnectionInterface::RegisterServiceReply> own = iface->registerService(
        QString::fromLatin1(kOwnService), QDBusConnectionInterface::DontQueueService,
        QDBusConnectionInterface::DontAllowReplacement);
    if (!own.isValid() || own.value() != QDBusConnectionInterface::ServiceRegistered)
        return false;
    bus.registerObject(QString::fromLatin1(kPath), this, QDBusConnection::ExportAllSlots);
    const QDBusReply<QDBusConnectionInterface::RegisterServiceReply> fm = iface->registerService(
        QString::fromLatin1(kService), QDBusConnectionInterface::ReplaceExistingService,
        QDBusConnectionInterface::DontAllowReplacement);
    if (!fm.isValid() || fm.value() != QDBusConnectionInterface::ServiceRegistered)
        iface->registerService(QString::fromLatin1(kService), QDBusConnectionInterface::QueueService,
                               QDBusConnectionInterface::DontAllowReplacement);
    return true;
}

bool FileManagerService::forwardToRunning(const QStringList &paths)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface()->isServiceRegistered(QString::fromLatin1(kOwnService)))
        return false;
    QStringList folders, items;
    for (const QString &p : paths)
        (QFileInfo(p).isDir() ? folders : items) << QUrl::fromLocalFile(p).toString();
    QDBusInterface fm(QString::fromLatin1(kOwnService), QString::fromLatin1(kPath), QString::fromLatin1(kService), bus);
    if (!fm.isValid())
        return false;
    if (!folders.isEmpty())
        fm.call(QStringLiteral("ShowFolders"), folders, QString());
    if (!items.isEmpty())
        fm.call(QStringLiteral("ShowItems"), items, QString());
    return true;
}

void FileManagerService::ShowFolders(const QStringList &uris, const QString &)
{
    for (const QString &p : localPaths(uris))
        m_open({p}, !QFileInfo(p).isDir());
}

void FileManagerService::ShowItems(const QStringList &uris, const QString &)
{
    QMap<QString, QStringList> byFolder;
    for (const QString &p : localPaths(uris))
        byFolder[QFileInfo(p).absolutePath()] << p;
    for (const QStringList &group : byFolder)
        m_open(group, true);
}

void FileManagerService::ShowItemProperties(const QStringList &uris, const QString &)
{
    for (const QString &p : localPaths(uris)) {
        auto *info = new InfoDialog(p, nullptr);
        info->show();
        info->raise();
        info->activateWindow();
    }
}

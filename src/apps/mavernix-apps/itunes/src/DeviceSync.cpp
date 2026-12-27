#include "DeviceSync.h"

#include "AquaTheme.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMetaObject>
#include <QProcess>
#include <QProgressBar>
#include <QPushButton>
#include <QRandomGenerator>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>

#ifdef HAVE_LIBIMOBILEDEVICE
#include <libimobiledevice/afc.h>
#include <libimobiledevice/house_arrest.h>
#include <libimobiledevice/installation_proxy.h>
#include <libimobiledevice/libimobiledevice.h>
#include <libimobiledevice/lockdown.h>
#include <plist/plist.h>
#endif

#ifdef HAVE_LIBGPOD
extern "C" {
#include <gpod/itdb.h>
}
#endif

#ifdef HAVE_SQLITE3
#include <sqlite3.h>
#endif

#include <unistd.h>

using namespace Aqua;

namespace {

QString formatSize(qint64 bytes)
{
    const double b = double(qMax<qint64>(0, bytes));
    if (b < 1024.0 * 1024.0)
        return QStringLiteral("%1 KB").arg(b / 1024.0, 0, 'f', 0);
    if (b < 1024.0 * 1024.0 * 1024.0)
        return QStringLiteral("%1 MB").arg(b / (1024.0 * 1024.0), 0, 'f', 1);
    return QStringLiteral("%1 GB").arg(b / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString sanitizeComponent(QString s)
{
    s = s.trimmed();
    if (s.isEmpty())
        s = QStringLiteral("Unknown");
    static const QString bad = QStringLiteral("/\\:*?\"<>|");
    for (QChar &ch : s) {
        if (bad.contains(ch) || ch.unicode() < 32)
            ch = QLatin1Char('_');
    }
    while (s.endsWith(QLatin1Char('.')))
        s.chop(1);
    return s.isEmpty() ? QStringLiteral("Unknown") : s;
}

bool needsTranscode(const QString &path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("flac") || ext == QLatin1String("ogg") ||
           ext == QLatin1String("opus") || ext == QLatin1String("wma") ||
           ext == QLatin1String("wv") || ext == QLatin1String("ape");
}

bool isKnownMediaApp(const QString &bundleId, const QString &name)
{
    const QString b = bundleId.toLower();
    const QString n = name.toLower();
    static const char *const hints[] = {
        "vlc", "foobar", "doppler", "flacbox", "evermusic", "infuse",
        "mimport", "filza", "documents", "nplayer", "vox", "kodi", "player", "music"
    };
    for (const char *h : hints) {
        if (b.contains(QLatin1String(h)) || n.contains(QLatin1String(h)))
            return true;
    }
    return false;
}

QString transcodeToM4a(const QString &inputPath, const QString &tempDir)
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        return QString();
    const QString outPath = QDir(tempDir).filePath(QFileInfo(inputPath).completeBaseName() + QStringLiteral(".m4a"));
    QProcess proc;
    proc.start(ffmpeg, {
        QStringLiteral("-y"),
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-vn"),
        QStringLiteral("-c:a"), QStringLiteral("aac"),
        QStringLiteral("-b:a"), QStringLiteral("256k"),
        QStringLiteral("-movflags"), QStringLiteral("+faststart"),
        outPath
    });
    if (!proc.waitForFinished(180000) || proc.exitCode() != 0 || !QFileInfo::exists(outPath))
        return QString();
    return outPath;
}

QJsonObject trackManifestEntry(const Track &t, const QString &remoteRelPath)
{
    QJsonObject o;
    o.insert(QStringLiteral("path"), remoteRelPath);
    o.insert(QStringLiteral("title"), t.displayTitle());
    o.insert(QStringLiteral("artist"), t.displayArtist());
    o.insert(QStringLiteral("albumArtist"), t.albumArtist);
    o.insert(QStringLiteral("album"), t.album);
    o.insert(QStringLiteral("genre"), t.genre);
    o.insert(QStringLiteral("year"), t.year);
    o.insert(QStringLiteral("trackNumber"), t.trackNo);
    o.insert(QStringLiteral("discNumber"), t.discNo);
    o.insert(QStringLiteral("durationMs"), t.duration);
    return o;
}

QList<IDeviceInfo> scanClassicIPods()
{
    QList<IDeviceInfo> out;
    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        if (!s.isValid() || !s.isReady())
            continue;
        const QString root = s.rootPath();
        const QString db1 = root + QStringLiteral("/iPod_Control/iTunes/iTunesDB");
        const QString db2 = root + QStringLiteral("/iPod_Control/iTunes/iTunesCDB");
        if (!QFileInfo::exists(db1) && !QFileInfo::exists(db2))
            continue;
        IDeviceInfo d;
        d.id = root;
        d.kind = IDeviceInfo::ClassicIPod;
        d.mountPath = root;
        d.name = s.displayName().isEmpty() ? QStringLiteral("iPod") : s.displayName();
        d.model = QStringLiteral("iPod");
        d.totalBytes = s.bytesTotal();
        d.freeBytes = s.bytesAvailable();
        out.append(d);
    }
    return out;
}

#ifdef HAVE_LIBIMOBILEDEVICE
static QString plistString(plist_t node)
{
    if (!node || plist_get_node_type(node) != PLIST_STRING)
        return QString();
    char *val = nullptr;
    plist_get_string_val(node, &val);
    QString out = val ? QString::fromUtf8(val) : QString();
    free(val);
    return out;
}

static qint64 plistUint(plist_t node)
{
    if (!node || plist_get_node_type(node) != PLIST_UINT)
        return 0;
    uint64_t val = 0;
    plist_get_uint_val(node, &val);
    return qint64(val);
}

static QString lockdownString(lockdownd_client_t client, const char *domain, const char *key)
{
    plist_t node = nullptr;
    if (lockdownd_get_value(client, domain, key, &node) != LOCKDOWN_E_SUCCESS || !node)
        return QString();
    QString s = plistString(node);
    plist_free(node);
    return s;
}

static qint64 lockdownUint(lockdownd_client_t client, const char *domain, const char *key)
{
    plist_t node = nullptr;
    if (lockdownd_get_value(client, domain, key, &node) != LOCKDOWN_E_SUCCESS || !node)
        return 0;
    qint64 v = plistUint(node);
    plist_free(node);
    return v;
}

static QList<SyncApp> queryFileSharingApps(idevice_t dev, lockdownd_client_t lockdown)
{
    QList<SyncApp> apps;
    lockdownd_service_descriptor_t svc = nullptr;
    if (lockdownd_start_service(lockdown, INSTPROXY_SERVICE_NAME, &svc) != LOCKDOWN_E_SUCCESS || !svc)
        return apps;

    instproxy_client_t inst = nullptr;
    if (instproxy_client_new(dev, svc, &inst) == INSTPROXY_E_SUCCESS && inst) {
        plist_t opts = instproxy_client_options_new();
        instproxy_client_options_add(opts, "ApplicationType", "User", nullptr);
        plist_t ret = nullptr;
        if (instproxy_browse(inst, opts, &ret) == INSTPROXY_E_SUCCESS && ret &&
            plist_get_node_type(ret) == PLIST_ARRAY) {
            const uint32_t count = plist_array_get_size(ret);
            for (uint32_t i = 0; i < count; ++i) {
                plist_t item = plist_array_get_item(ret, i);
                if (!item || plist_get_node_type(item) != PLIST_DICT)
                    continue;
                plist_t share = plist_dict_get_item(item, "UIFileSharingEnabled");
                uint8_t enabled = 0;
                if (!share || plist_get_node_type(share) != PLIST_BOOLEAN)
                    continue;
                plist_get_bool_val(share, &enabled);
                if (!enabled)
                    continue;
                const QString bundleId = plistString(plist_dict_get_item(item, "CFBundleIdentifier"));
                QString name = plistString(plist_dict_get_item(item, "CFBundleDisplayName"));
                if (name.isEmpty())
                    name = plistString(plist_dict_get_item(item, "CFBundleName"));
                if (name.isEmpty())
                    name = bundleId;
                if (bundleId.isEmpty())
                    continue;
                SyncApp app;
                app.bundleId = bundleId;
                app.name = name;
                app.preferred = isKnownMediaApp(bundleId, name);
                apps.append(app);
            }
        }
        if (ret)
            plist_free(ret);
        instproxy_client_options_free(opts);
        instproxy_client_free(inst);
    }
    lockdownd_service_descriptor_free(svc);
    std::sort(apps.begin(), apps.end(), [](const SyncApp &a, const SyncApp &b) {
        if (a.preferred != b.preferred)
            return a.preferred;
        return a.name.compare(b.name, Qt::CaseInsensitive) < 0;
    });
    return apps;
}

static QList<IDeviceInfo> scanIOSDevices()
{
    QList<IDeviceInfo> out;
    char **udids = nullptr;
    int count = 0;
    if (idevice_get_device_list(&udids, &count) != IDEVICE_E_SUCCESS || !udids)
        return out;

    for (int i = 0; i < count; ++i) {
        const QString udid = QString::fromLatin1(udids[i]);
        IDeviceInfo d;
        d.id = udid;
        d.kind = IDeviceInfo::IOS;
        d.name = QStringLiteral("iPhone / iPad");

        idevice_t dev = nullptr;
        if (idevice_new(&dev, udids[i]) == IDEVICE_E_SUCCESS && dev) {
            lockdownd_client_t lockdown = nullptr;
            if (lockdownd_client_new_with_handshake(dev, &lockdown, "mavernix-itunes") == LOCKDOWN_E_SUCCESS && lockdown) {
                const QString name = lockdownString(lockdown, nullptr, "DeviceName");
                if (!name.isEmpty())
                    d.name = name;
                d.model = lockdownString(lockdown, nullptr, "ProductType");
                d.osVersion = lockdownString(lockdown, nullptr, "ProductVersion");
                d.totalBytes = lockdownUint(lockdown, "com.apple.disk_usage", "TotalDataCapacity");
                d.freeBytes = lockdownUint(lockdown, "com.apple.disk_usage", "TotalDataAvailable");
                d.apps = queryFileSharingApps(dev, lockdown);
                d.paired = true;
                lockdownd_client_free(lockdown);
            } else {
                d.paired = false;
            }
            idevice_free(dev);
        }
        out.append(d);
    }
    idevice_device_list_free(udids);
    return out;
}

static bool afcEnsureDir(afc_client_t afc, const QString &path)
{
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    QString cur;
    for (const QString &part : parts) {
        if (!cur.isEmpty())
            cur += QLatin1Char('/');
        cur += part;
        const QByteArray utf8 = cur.toUtf8();
        afc_make_directory(afc, utf8.constData());
    }
    return true;
}

static bool afcFileExists(afc_client_t afc, const QString &remotePath)
{
    char **info = nullptr;
    const QByteArray remoteUtf8 = remotePath.toUtf8();
    if (afc_get_file_info(afc, remoteUtf8.constData(), &info) != AFC_E_SUCCESS || !info)
        return false;
    qint64 size = 0;
    for (int i = 0; info[i] && info[i + 1]; i += 2) {
        if (std::strcmp(info[i], "st_size") == 0)
            size = QByteArray(info[i + 1]).toLongLong();
    }
    afc_dictionary_free(info);
    return size > 0;
}

static bool afcUploadFile(afc_client_t afc, const QString &localPath, const QString &remotePath)
{
    QFile in(localPath);
    if (!in.open(QIODevice::ReadOnly))
        return false;
    uint64_t handle = 0;
    const QByteArray remoteUtf8 = remotePath.toUtf8();
    if (afc_file_open(afc, remoteUtf8.constData(), AFC_FOPEN_WRONLY, &handle) != AFC_E_SUCCESS)
        return false;

    char buf[128 * 1024];
    bool ok = true;
    while (!in.atEnd()) {
        const qint64 n = in.read(buf, sizeof(buf));
        if (n < 0) {
            ok = false;
            break;
        }
        if (n == 0)
            break;
        uint32_t written = 0;
        if (afc_file_write(afc, handle, buf, uint32_t(n), &written) != AFC_E_SUCCESS || written != uint32_t(n)) {
            ok = false;
            break;
        }
    }
    afc_file_close(afc, handle);
    return ok;
}

static bool afcUploadBytes(afc_client_t afc, const QByteArray &data, const QString &remotePath)
{
    uint64_t handle = 0;
    const QByteArray remoteUtf8 = remotePath.toUtf8();
    if (afc_file_open(afc, remoteUtf8.constData(), AFC_FOPEN_WRONLY, &handle) != AFC_E_SUCCESS)
        return false;
    uint32_t written = 0;
    const bool ok = afc_file_write(afc, handle, data.constData(), uint32_t(data.size()), &written) == AFC_E_SUCCESS &&
                    written == uint32_t(data.size());
    afc_file_close(afc, handle);
    return ok;
}
#endif

} // namespace

QString IDeviceInfo::kindLabel() const
{
    if (kind == ClassicIPod)
        return QStringLiteral("iPod");
    if (model.startsWith(QLatin1String("iPad")))
        return QStringLiteral("iPad");
    if (model.startsWith(QLatin1String("iPod")))
        return QStringLiteral("iPod touch");
    return QStringLiteral("iPhone");
}

QString IDeviceInfo::displaySubtitle() const
{
    QStringList parts;
    if (!model.isEmpty())
        parts << model;
    if (!osVersion.isEmpty())
        parts << QStringLiteral("iOS %1").arg(osVersion);
    if (!paired)
        parts << QStringLiteral("Trust this computer on the device");
    return parts.join(QStringLiteral(" · "));
}

DeviceManager &DeviceManager::instance()
{
    static DeviceManager dm;
    return dm;
}

DeviceManager::DeviceManager(QObject *parent)
    : QObject(parent)
{
    m_poll = new QTimer(this);
    m_poll->setInterval(4000);
    connect(m_poll, &QTimer::timeout, this, &DeviceManager::refresh);
    m_poll->start();
    QTimer::singleShot(300, this, &DeviceManager::refresh);
}

IDeviceInfo DeviceManager::device(const QString &id) const
{
    for (const IDeviceInfo &d : m_devices) {
        if (d.id == id)
            return d;
    }
    return {};
}

void DeviceManager::refresh()
{
    if (m_scanning.exchange(true) || m_syncing.load())
        return;
    QThread *t = QThread::create([this] { scanNow(); });
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

void DeviceManager::scanNow()
{
    QList<IDeviceInfo> found = scanClassicIPods();
#ifdef HAVE_LIBIMOBILEDEVICE
    found.append(scanIOSDevices());
#endif
    QMetaObject::invokeMethod(this, [this, found] {
        bool same = (found.size() == m_devices.size());
        if (same) {
            for (int i = 0; i < found.size(); ++i) {
                if (found[i].id != m_devices[i].id || found[i].name != m_devices[i].name ||
                    found[i].paired != m_devices[i].paired || found[i].freeBytes != m_devices[i].freeBytes ||
                    found[i].apps.size() != m_devices[i].apps.size()) {
                    same = false;
                    break;
                }
            }
        }
        m_devices = found;
        m_scanning.store(false);
        if (!same)
            emit devicesChanged();
    }, Qt::QueuedConnection);
}

void DeviceManager::eject(const QString &id)
{
    const IDeviceInfo d = device(id);
    if (d.kind == IDeviceInfo::ClassicIPod && !d.mountPath.isEmpty()) {
        QProcess::startDetached(QStringLiteral("umount"), {d.mountPath});
    }
    m_devices.erase(std::remove_if(m_devices.begin(), m_devices.end(),
                                   [&id](const IDeviceInfo &x) { return x.id == id; }),
                    m_devices.end());
    emit devicesChanged();
}

static QString ipodBackupRoot(const QString &mountPath)
{
    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString base = dataDir.isEmpty()
                             ? QDir::homePath() + QStringLiteral("/.local/share/Mavernix/iTunes")
                             : dataDir;
    const QString key = sanitizeComponent(QFileInfo(mountPath).fileName() + QLatin1Char('_') +
                                          QString::number(qHash(mountPath), 16));
    return base + QStringLiteral("/DeviceBackups/") + key;
}

static bool copyTreeFiles(const QString &srcDir, const QString &dstDir, qint64 maxSingleFileBytes = 64 * 1024 * 1024)
{
    QDir src(srcDir);
    if (!src.exists())
        return false;
    QDir().mkpath(dstDir);
    bool copiedAny = false;
    for (const QFileInfo &fi : src.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString dstPath = dstDir + QLatin1Char('/') + fi.fileName();
        if (fi.isDir()) {
            copiedAny |= copyTreeFiles(fi.absoluteFilePath(), dstPath, maxSingleFileBytes);
        } else if (fi.size() <= maxSingleFileBytes) {
            QFile::remove(dstPath);
            if (QFile::copy(fi.absoluteFilePath(), dstPath))
                copiedAny = true;
        }
    }
    return copiedAny;
}

QString DeviceManager::latestIPodBackup(const QString &mountPath) const
{
    QDir root(ipodBackupRoot(mountPath));
    if (!root.exists())
        return QString();
    const QStringList entries = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    return entries.isEmpty() ? QString() : root.filePath(entries.first());
}

bool DeviceManager::backupIPodDatabase(const QString &mountPath, QString *backupDirOut, QString *errorOut)
{
    const QString rootPath = ipodBackupRoot(mountPath);
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
    const QString target = rootPath + QLatin1Char('/') + stamp;

    const bool okItunes = copyTreeFiles(mountPath + QStringLiteral("/iPod_Control/iTunes"),
                                        target + QStringLiteral("/iPod_Control/iTunes"));
    const bool okDevice = copyTreeFiles(mountPath + QStringLiteral("/iPod_Control/Device"),
                                        target + QStringLiteral("/iPod_Control/Device"));
    if (!okItunes && !okDevice) {
        QDir(target).removeRecursively();
        if (errorOut)
            *errorOut = tr("Could not find iPod database files to back up.");
        return false;
    }

    // Keep only the 5 most recent metadata backups per device.
    QDir root(rootPath);
    const QStringList entries = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (int i = 5; i < entries.size(); ++i)
        QDir(root.filePath(entries[i])).removeRecursively();

    if (backupDirOut)
        *backupDirOut = target;
    return true;
}

bool DeviceManager::restoreLatestIPodBackup(const QString &mountPath, QString *errorOut)
{
    const QString latest = latestIPodBackup(mountPath);
    if (latest.isEmpty()) {
        if (errorOut)
            *errorOut = tr("No library backup found for this iPod.");
        return false;
    }
    const bool okItunes = copyTreeFiles(latest + QStringLiteral("/iPod_Control/iTunes"),
                                        mountPath + QStringLiteral("/iPod_Control/iTunes"));
    const bool okDevice = copyTreeFiles(latest + QStringLiteral("/iPod_Control/Device"),
                                        mountPath + QStringLiteral("/iPod_Control/Device"));
    if (!okItunes && !okDevice) {
        if (errorOut)
            *errorOut = tr("Failed to restore database files from backup.");
        return false;
    }
    return true;
}

// Hash72 HashInfo extraction derived from libgpod's itdb_hash72.c:
//   Copyright (c) 2009 Chris Lee <clee@mg8.org> (WTFPL)
//   Copyright (C) 2009 Christophe Fergeau <cfergeau@mandriva.com> (LGPL-2.1+)
static QString readFirewireGuidFromSysInfo(const QString &mountPath)
{
    QFile f(mountPath + QStringLiteral("/iPod_Control/Device/SysInfo"));
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith("FirewireGuid:")) {
            QString val = QString::fromLatin1(line.mid(13)).trimmed();
            if (val.startsWith(QLatin1String("0x"), Qt::CaseInsensitive))
                val = val.mid(2);
            return val;
        }
    }
    return QString();
}

static QString detectAppleIPodUsbSerial()
{
    QDir usb(QStringLiteral("/sys/bus/usb/devices"));
    for (const QString &entry : usb.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = usb.filePath(entry);
        auto readSmall = [&](const char *name) {
            QFile f(base + QLatin1Char('/') + QLatin1String(name));
            return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
        };
        if (readSmall("idVendor").compare(QLatin1String("05ac"), Qt::CaseInsensitive) != 0)
            continue;
        const QString prod = readSmall("idProduct").toLower();
        // Classic/Nano/Mini/Video iPods (0x1200..0x126f)
        bool ok = false;
        const int pid = prod.toInt(&ok, 16);
        if (!ok || pid < 0x1200 || pid > 0x126f)
            continue;
        const QString serial = readSmall("serial");
        if (serial.size() >= 16)
            return serial.left(16);
    }
    return QString();
}

static bool ensureIPodHashInfo(const QString &mountPath, QString *errorOut)
{
    const QString cdbPath = mountPath + QStringLiteral("/iPod_Control/iTunes/iTunesCDB");
    if (!QFileInfo::exists(cdbPath))
        return true; // Non-iTunesCDB iPod; no HashInfo needed.

    const QString devDir = mountPath + QStringLiteral("/iPod_Control/Device");
    QDir().mkpath(devDir);
    const QString sysInfoPath = devDir + QStringLiteral("/SysInfo");
    const QString sysInfoExtPath = devDir + QStringLiteral("/SysInfoExtended");
    const QString hashInfoPath = devDir + QStringLiteral("/HashInfo");

    QString guid = readFirewireGuidFromSysInfo(mountPath);
    if (guid.isEmpty()) {
        const QString detected = detectAppleIPodUsbSerial();
        if (!detected.isEmpty()) {
            QFile out(sysInfoPath);
            if (out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
                out.write("FirewireGuid: 0x");
                out.write(detected.toLatin1());
                out.write("\n");
                out.close();
                guid = detected;
            }
        }
    }
    const bool hasSysInfo = !guid.isEmpty() ||
                            (QFileInfo::exists(sysInfoExtPath) && QFileInfo(sysInfoExtPath).size() > 0);
    if (!hasSysInfo) {
        if (errorOut)
            *errorOut = QObject::tr("Could not determine this iPod's FirewireGuid for iPod_Control/Device/SysInfo.");
        return false;
    }

    if (QFileInfo::exists(hashInfoPath) && QFileInfo(hashInfoPath).size() == 54)
        return true; // Already present and valid size.

    if (guid.isEmpty()) {
        if (errorOut)
            *errorOut = QObject::tr("FirewireGuid is missing from iPod_Control/Device/SysInfo.");
        return false;
    }

    QFile cdb(cdbPath);
    if (!cdb.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QObject::tr("Could not read iTunesCDB to generate HashInfo.");
        return false;
    }
    QByteArray data = cdb.readAll();
    cdb.close();

    if (data.size() < 0xF4 || !data.startsWith("mhbd")) {
        if (errorOut)
            *errorOut = QObject::tr("iTunesCDB is not a valid mhbd database.");
        return false;
    }
    const QByteArray sig = data.mid(0x72, 46);
    if (sig.size() != 46 || static_cast<unsigned char>(sig[0]) != 0x01 || static_cast<unsigned char>(sig[1]) != 0x00) {
        if (errorOut)
            *errorOut = QObject::tr("iTunesCDB does not contain a Hash72 signature.");
        return false;
    }

    // Zero db_id (0x18, 8B), hash58 (0x58, 20B), hash72 (0x72, 46B) per libgpod itdb_hash72.c.
    data.replace(0x18, 8, QByteArray(8, '\0'));
    data.replace(0x58, 20, QByteArray(20, '\0'));
    data.replace(0x72, 46, QByteArray(46, '\0'));
    const QByteArray sha1 = QCryptographicHash::hash(data, QCryptographicHash::Sha1);
    const QByteArray rnd = sig.mid(2, 12);
    const QByteArray ct = sig.mid(14, 32);
    const QByteArray pt = sha1 + rnd; // 32 bytes

    const QString openssl = QStandardPaths::findExecutable(QStringLiteral("openssl"));
    if (openssl.isEmpty()) {
        if (errorOut)
            *errorOut = QObject::tr("openssl is required to derive iPod_Control/Device/HashInfo.");
        return false;
    }
    QProcess proc;
    proc.start(openssl, {
        QStringLiteral("enc"),
        QStringLiteral("-aes-128-cbc"),
        QStringLiteral("-d"),
        QStringLiteral("-nopad"),
        QStringLiteral("-K"), QStringLiteral("618ca10dc7f57fd3b4723e08157463d7"),
        QStringLiteral("-iv"), QStringLiteral("00000000000000000000000000000000"),
    });
    if (!proc.waitForStarted(3000)) {
        if (errorOut)
            *errorOut = QObject::tr("Failed to run openssl for HashInfo extraction.");
        return false;
    }
    proc.write(ct);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0) {
        if (errorOut)
            *errorOut = QObject::tr("openssl failed to decrypt Hash72 signature.");
        return false;
    }
    const QByteArray dec = proc.readAllStandardOutput();
    if (dec.size() != 32 || dec.mid(16, 16) != pt.mid(16, 16)) {
        if (errorOut)
            *errorOut = QObject::tr("Could not verify Hash72 signature from existing iTunesCDB.");
        return false;
    }

    QByteArray iv(16, '\0');
    for (int i = 0; i < 16; ++i)
        iv[i] = char(static_cast<unsigned char>(dec[i]) ^ static_cast<unsigned char>(pt[i]));

    QByteArray uuidBytes = QByteArray::fromHex(guid.toLatin1());
    uuidBytes.resize(20, '\0');

    QByteArray hashInfo;
    hashInfo.reserve(54);
    hashInfo.append("HASHv0", 6);
    hashInfo.append(uuidBytes);
    hashInfo.append(rnd);
    hashInfo.append(iv);

    QFile out(hashInfoPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(hashInfo) != 54) {
        if (errorOut)
            *errorOut = QObject::tr("Failed to write iPod_Control/Device/HashInfo.");
        return false;
    }
    return true;
}

static QString transcodeToMp3(const QString &inputPath, const QString &tempDir)
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        return QString();
    const QString outPath = QDir(tempDir).filePath(QFileInfo(inputPath).completeBaseName() + QStringLiteral(".mp3"));
    QProcess proc;
    proc.start(ffmpeg, {
        QStringLiteral("-y"),
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-i"), inputPath,
        QStringLiteral("-vn"),
        QStringLiteral("-c:a"), QStringLiteral("libmp3lame"),
        QStringLiteral("-b:a"), QStringLiteral("256k"),
        QStringLiteral("-ar"), QStringLiteral("44100"),
        QStringLiteral("-id3v2_version"), QStringLiteral("3"),
        outPath
    });
    if (!proc.waitForFinished(180000) || proc.exitCode() != 0 || !QFileInfo::exists(outPath))
        return QString();
    return outPath;
}

static double probeDurationSeconds(const QString &path, qint64 fallbackMs)
{
    const QString ffprobe = QStandardPaths::findExecutable(QStringLiteral("ffprobe"));
    if (!ffprobe.isEmpty()) {
        QProcess proc;
        proc.start(ffprobe, {
            QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-show_entries"), QStringLiteral("format=duration"),
            QStringLiteral("-of"), QStringLiteral("default=noprint_wrappers=1:nokey=1"),
            path
        });
        if (proc.waitForFinished(10000) && proc.exitCode() == 0) {
            bool ok = false;
            const double sec = QString::fromLatin1(proc.readAllStandardOutput()).trimmed().toDouble(&ok);
            if (ok && sec > 0.0)
                return sec;
        }
    }
    return fallbackMs > 0 ? double(fallbackMs) / 1000.0 : 0.0;
}

static bool signLocationsCbk(const QString &mountPath, QString *errorOut)
{
    const QString itlp = mountPath + QStringLiteral("/iPod_Control/iTunes/iTunes Library.itlp");
    const QString locPath = itlp + QStringLiteral("/Locations.itdb");
    const QString cbkPath = itlp + QStringLiteral("/Locations.itdb.cbk");
    const QString hiPath = mountPath + QStringLiteral("/iPod_Control/Device/HashInfo");

    QFile hi(hiPath);
    if (!hi.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QObject::tr("HashInfo is missing; cannot sign Locations.itdb.cbk.");
        return false;
    }
    const QByteArray hiBytes = hi.readAll();
    if (hiBytes.size() != 54) {
        if (errorOut)
            *errorOut = QObject::tr("HashInfo has invalid size (%1 bytes).").arg(hiBytes.size());
        return false;
    }
    const QByteArray rnd = hiBytes.mid(26, 12);
    const QByteArray iv = hiBytes.mid(38, 16);

    QFile loc(locPath);
    if (!loc.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QObject::tr("Could not read Locations.itdb for signing.");
        return false;
    }
    const QByteArray rawLoc = loc.readAll();
    loc.close();

    QByteArray blocks;
    blocks.reserve(((rawLoc.size() + 1023) / 1024) * 20);
    for (int off = 0; off < rawLoc.size(); off += 1024) {
        blocks.append(QCryptographicHash::hash(rawLoc.mid(off, 1024), QCryptographicHash::Sha1));
    }
    const QByteArray finalSha1 = QCryptographicHash::hash(blocks, QCryptographicHash::Sha1);

    const QString openssl = QStandardPaths::findExecutable(QStringLiteral("openssl"));
    if (openssl.isEmpty()) {
        if (errorOut)
            *errorOut = QObject::tr("openssl is required to sign Locations.itdb.cbk.");
        return false;
    }
    QProcess proc;
    proc.start(openssl, {
        QStringLiteral("enc"),
        QStringLiteral("-aes-128-cbc"),
        QStringLiteral("-e"),
        QStringLiteral("-nopad"),
        QStringLiteral("-K"), QStringLiteral("618ca10dc7f57fd3b4723e08157463d7"),
        QStringLiteral("-iv"), QString::fromLatin1(iv.toHex()),
    });
    if (!proc.waitForStarted(3000)) {
        if (errorOut)
            *errorOut = QObject::tr("Failed to start openssl for Locations.itdb.cbk signing.");
        return false;
    }
    proc.write(finalSha1 + rnd);
    proc.closeWriteChannel();
    if (!proc.waitForFinished(5000) || proc.exitCode() != 0) {
        if (errorOut)
            *errorOut = QObject::tr("openssl failed to sign Locations.itdb.cbk.");
        return false;
    }
    const QByteArray ct = proc.readAllStandardOutput();
    if (ct.size() != 32) {
        if (errorOut)
            *errorOut = QObject::tr("Unexpected Hash72 signature length.");
        return false;
    }

    QByteArray cbk;
    cbk.reserve(46 + 20 + blocks.size());
    cbk.append("\x01\x00", 2);
    cbk.append(rnd);
    cbk.append(ct);
    cbk.append(finalSha1);
    cbk.append(blocks);

    QFile out(cbkPath);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate) || out.write(cbk) != cbk.size()) {
        if (errorOut)
            *errorOut = QObject::tr("Failed to write Locations.itdb.cbk.");
        return false;
    }
    return true;
}

#ifdef HAVE_SQLITE3
static QByteArray le16(quint16 v)
{
    QByteArray b(2, '\0');
    b[0] = char(v & 0xFF);
    b[1] = char((v >> 8) & 0xFF);
    return b;
}

static QByteArray le32(quint32 v)
{
    QByteArray b(4, '\0');
    for (int i = 0; i < 4; ++i)
        b[i] = char((v >> (i * 8)) & 0xFF);
    return b;
}

static void putMagic(QByteArray &b, const char *magic)
{
    std::memcpy(b.data(), magic, 4);
}

static void putLe16(QByteArray &b, int off, quint16 v)
{
    b[off] = char(v & 0xFF);
    b[off + 1] = char((v >> 8) & 0xFF);
}

static void putLe32(QByteArray &b, int off, quint32 v)
{
    for (int i = 0; i < 4; ++i)
        b[off + i] = char((v >> (i * 8)) & 0xFF);
}

static void putLe64(QByteArray &b, int off, quint64 v)
{
    for (int i = 0; i < 8; ++i)
        b[off + i] = char((v >> (i * 8)) & 0xFF);
}

static QByteArray extractRgb565(const QString &srcPath, int size)
{
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty() || srcPath.isEmpty() || !QFileInfo::exists(srcPath))
        return {};
    QProcess proc;
    proc.start(ffmpeg, {
        QStringLiteral("-v"), QStringLiteral("error"),
        QStringLiteral("-i"), srcPath,
        QStringLiteral("-an"), QStringLiteral("-vframes"), QStringLiteral("1"),
        QStringLiteral("-vf"),
        QStringLiteral("scale=%1:%1:force_original_aspect_ratio=increase,crop=%1:%1").arg(size),
        QStringLiteral("-f"), QStringLiteral("rawvideo"),
        QStringLiteral("-pix_fmt"), QStringLiteral("rgb565le"),
        QStringLiteral("-")
    });
    if (!proc.waitForFinished(15000) || proc.exitCode() != 0)
        return {};
    const QByteArray raw = proc.readAllStandardOutput();
    return raw.size() == size * size * 2 ? raw : QByteArray();
}

static QByteArray makeArtMhodFilename(const QString &name)
{
    QByteArray utf16;
    utf16.reserve(name.size() * 2);
    for (QChar ch : name)
        utf16.append(le16(ch.unicode()));
    QByteArray body;
    body.append(le32(quint32(utf16.size())));
    body.append(le32(2)); // UTF-16LE
    body.append(le32(0));
    body.append(utf16);
    QByteArray hdr(24, '\0');
    putMagic(hdr, "mhod");
    putLe32(hdr, 4, 24);
    putLe32(hdr, 8, quint32(24 + body.size()));
    putLe16(hdr, 12, 3); // filename mhod
    return hdr + body;
}

static QByteArray makeArtMhni(quint32 fid, quint32 ithOff, quint32 imgSize, quint16 dim, const QString &fname)
{
    const QByteArray child = makeArtMhodFilename(fname);
    QByteArray hdr(76, '\0');
    putMagic(hdr, "mhni");
    putLe32(hdr, 4, 76);
    putLe32(hdr, 8, quint32(76 + child.size()));
    putLe32(hdr, 12, 1);
    putLe32(hdr, 16, fid);
    putLe32(hdr, 20, ithOff);
    putLe32(hdr, 24, imgSize);
    putLe16(hdr, 0x1c, 0);
    putLe16(hdr, 0x1e, 0);
    putLe16(hdr, 0x20, dim);
    putLe16(hdr, 0x22, dim);
    putLe32(hdr, 0x24, 0);
    putLe32(hdr, 0x28, imgSize);
    return hdr + child;
}

static QByteArray makeArtMhii(quint32 imageId, quint64 songId, quint32 origSize,
                              const QList<std::tuple<quint32, quint32, quint32, quint16>> &thumbs)
{
    QByteArray children;
    for (const auto &[fid, off, sz, dim] : thumbs) {
        const QByteArray mhni = makeArtMhni(fid, off, sz, dim, QStringLiteral(":F%1_1.ithmb").arg(fid));
        QByteArray mhod(24, '\0');
        putMagic(mhod, "mhod");
        putLe32(mhod, 4, 24);
        putLe32(mhod, 8, quint32(24 + mhni.size()));
        putLe16(mhod, 12, 2);
        children.append(mhod);
        children.append(mhni);
    }
    QByteArray hdr(152, '\0');
    putMagic(hdr, "mhii");
    putLe32(hdr, 4, 152);
    putLe32(hdr, 8, quint32(152 + children.size()));
    putLe32(hdr, 12, quint32(thumbs.size()));
    putLe32(hdr, 16, imageId);
    putLe64(hdr, 0x14, songId);
    putLe32(hdr, 0x30, origSize);
    return hdr + children;
}

static int rebuildIPodArtworkDb(const QString &mountPath, sqlite3 *libDb, const QVector<Track> &tracks)
{
    struct ArtFmt { quint32 fid; quint16 dim; quint32 size; };
    static const ArtFmt formats[] = {
        {1056, 128, 32768},
        {1078, 80, 12800},
        {1073, 240, 115200},
        {1074, 50, 5000},
    };
    const QString artDir = mountPath + QStringLiteral("/iPod_Control/Artwork");
    QDir().mkpath(artDir);

    auto keyOf = [](const QString &t, const QString &a, const QString &al) {
        return t.trimmed().toLower() + QLatin1Char('|') + a.trimmed().toLower() + QLatin1Char('|') + al.trimmed().toLower();
    };

    QHash<QString, QString> pathByKey;
    for (const Track &t : tracks) {
        if (t.path.isEmpty() || !QFileInfo::exists(t.path))
            continue;
        const QString tt = t.displayTitle();
        const QString aa = t.displayArtist();
        const QString al = t.album.isEmpty() ? tt : t.album;
        const QString k = keyOf(tt, aa, al);
        if (!pathByKey.contains(k))
            pathByKey.insert(k, t.path);
    }

    QHash<quint32, QFile *> ithmbs;
    QHash<quint32, quint32> offsets;
    for (const ArtFmt &f : formats) {
        auto *file = new QFile(artDir + QStringLiteral("/F%1_1.ithmb").arg(f.fid));
        if (!file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            qDeleteAll(ithmbs);
            delete file;
            return 0;
        }
        ithmbs.insert(f.fid, file);
        offsets.insert(f.fid, 0);
    }

    sqlite3_exec(libDb, "UPDATE item SET artwork_status=0, artwork_cache_id=0", nullptr, nullptr, nullptr);
    sqlite3_exec(libDb, "UPDATE album SET artwork_status=0, artwork_item_pid=0", nullptr, nullptr, nullptr);

    QHash<qint64, quint32> albumImgId; // 0 means checked & no art
    quint32 nextImgId = 100;
    QByteArray mhliBody;
    quint32 mhiiCount = 0;
    int matched = 0;

    sqlite3_stmt *q = nullptr, *uItem = nullptr, *uAlb = nullptr;
    sqlite3_prepare_v2(libDb, "SELECT pid, COALESCE(title,''), COALESCE(artist,''), COALESCE(album,''), COALESCE(album_pid,0) FROM item", -1, &q, nullptr);
    sqlite3_prepare_v2(libDb, "UPDATE item SET artwork_status=1, artwork_cache_id=? WHERE pid=?", -1, &uItem, nullptr);
    sqlite3_prepare_v2(libDb, "UPDATE album SET artwork_status=1, artwork_item_pid=? WHERE pid=?", -1, &uAlb, nullptr);

    while (q && sqlite3_step(q) == SQLITE_ROW) {
        const qint64 itemPid = sqlite3_column_int64(q, 0);
        const QString title = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(q, 1)));
        const QString artist = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(q, 2)));
        const QString album = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(q, 3)));
        const qint64 albumPid = sqlite3_column_int64(q, 4);

        quint32 imgId = 0;
        if (albumImgId.contains(albumPid)) {
            imgId = albumImgId.value(albumPid);
        } else {
            const QString src = pathByKey.value(keyOf(title, artist, album));
            bool ok = !src.isEmpty();
            QHash<quint32, QByteArray> bufs;
            if (ok) {
                for (const ArtFmt &f : formats) {
                    const QByteArray raw = extractRgb565(src, f.dim);
                    if (raw.isEmpty()) {
                        ok = false;
                        break;
                    }
                    bufs.insert(f.fid, raw);
                }
            }
            if (ok) {
                imgId = nextImgId++;
                QList<std::tuple<quint32, quint32, quint32, quint16>> thumbs;
                for (const ArtFmt &f : formats) {
                    const quint32 off = offsets[f.fid];
                    ithmbs[f.fid]->write(bufs[f.fid]);
                    offsets[f.fid] += f.size;
                    thumbs.append({f.fid, off, f.size, f.dim});
                }
                mhliBody.append(makeArtMhii(imgId, quint64(itemPid), 16000, thumbs));
                ++mhiiCount;
                if (uAlb) {
                    sqlite3_reset(uAlb);
                    sqlite3_bind_int64(uAlb, 1, itemPid);
                    sqlite3_bind_int64(uAlb, 2, albumPid);
                    sqlite3_step(uAlb);
                }
            }
            albumImgId.insert(albumPid, imgId);
        }
        if (imgId != 0 && uItem) {
            sqlite3_reset(uItem);
            sqlite3_bind_int(uItem, 1, int(imgId));
            sqlite3_bind_int64(uItem, 2, itemPid);
            sqlite3_step(uItem);
            ++matched;
        }
    }
    if (q) sqlite3_finalize(q);
    if (uItem) sqlite3_finalize(uItem);
    if (uAlb) sqlite3_finalize(uAlb);
    for (QFile *file : ithmbs) {
        file->close();
        delete file;
    }

    QByteArray mhli(92, '\0');
    putMagic(mhli, "mhli");
    putLe32(mhli, 4, 92);
    putLe32(mhli, 8, mhiiCount);
    QByteArray mhsd1(96, '\0');
    putMagic(mhsd1, "mhsd");
    putLe32(mhsd1, 4, 96);
    putLe32(mhsd1, 8, quint32(96 + mhli.size() + mhliBody.size()));
    putLe32(mhsd1, 12, 1);
    const QByteArray sec1 = mhsd1 + mhli + mhliBody;

    QByteArray mhla(92, '\0');
    putMagic(mhla, "mhla");
    putLe32(mhla, 4, 92);
    QByteArray mhsd2(96, '\0');
    putMagic(mhsd2, "mhsd");
    putLe32(mhsd2, 4, 96);
    putLe32(mhsd2, 8, quint32(96 + mhla.size()));
    putLe32(mhsd2, 12, 2);
    const QByteArray sec2 = mhsd2 + mhla;

    QByteArray mhlfBody;
    for (const ArtFmt &f : formats) {
        QByteArray mhif(124, '\0');
        putMagic(mhif, "mhif");
        putLe32(mhif, 4, 124);
        putLe32(mhif, 8, 124);
        putLe32(mhif, 16, f.fid);
        putLe32(mhif, 20, f.size);
        mhlfBody.append(mhif);
    }
    QByteArray mhifVid(124, '\0');
    putMagic(mhifVid, "mhif");
    putLe32(mhifVid, 4, 124);
    putLe32(mhifVid, 8, 124);
    putLe32(mhifVid, 16, 1068);
    putLe32(mhifVid, 20, 32768);
    mhlfBody.append(mhifVid);

    QByteArray mhlf(92, '\0');
    putMagic(mhlf, "mhlf");
    putLe32(mhlf, 4, 92);
    putLe32(mhlf, 8, 5);
    QByteArray mhsd3(96, '\0');
    putMagic(mhsd3, "mhsd");
    putLe32(mhsd3, 4, 96);
    putLe32(mhsd3, 8, quint32(96 + mhlf.size() + mhlfBody.size()));
    putLe32(mhsd3, 12, 3);
    const QByteArray sec3 = mhsd3 + mhlf + mhlfBody;

    const QByteArray allSecs = sec1 + sec2 + sec3;
    QByteArray mhfd(132, '\0');
    putMagic(mhfd, "mhfd");
    putLe32(mhfd, 4, 132);
    putLe32(mhfd, 8, quint32(132 + allSecs.size()));
    putLe32(mhfd, 16, 6);
    putLe32(mhfd, 20, 3);
    putLe32(mhfd, 28, nextImgId);

    QFile dbOut(artDir + QStringLiteral("/ArtworkDB"));
    if (dbOut.open(QIODevice::WriteOnly | QIODevice::Truncate))
        dbOut.write(mhfd + allSecs);
    return matched;
}

static QString stripSortArticle(const QString &s)
{
    QString t = s.trimmed();
    for (const QLatin1String prefix : {QLatin1String("the "), QLatin1String("a "), QLatin1String("an ")}) {
        if (t.toLower().startsWith(prefix))
            return t.mid(prefix.size()).trimmed();
    }
    return t;
}

static qint64 randomPid63()
{
    return qint64(QRandomGenerator::global()->generate64() & 0x3FFFFFFFFFFFFFFFULL) + 100000;
}

static QString randomShortName(const QString &dir)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    for (int attempt = 0; attempt < 1000; ++attempt) {
        QString code;
        for (int i = 0; i < 4; ++i)
            code += QLatin1Char(alphabet[QRandomGenerator::global()->bounded(26)]);
        code += QStringLiteral(".mp3");
        if (!QFileInfo::exists(dir + QLatin1Char('/') + code))
            return code;
    }
    return QStringLiteral("T%1.mp3").arg(QRandomGenerator::global()->bounded(999));
}

static QSet<QString> sqliteTableCols(sqlite3 *db, const char *table)
{
    QSet<QString> cols;
    sqlite3_stmt *st = nullptr;
    const QByteArray sql = QByteArray("PRAGMA table_info(") + table + ")";
    if (sqlite3_prepare_v2(db, sql.constData(), -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const unsigned char *name = sqlite3_column_text(st, 1);
            if (name)
                cols.insert(QString::fromUtf8(reinterpret_cast<const char *>(name)));
        }
        sqlite3_finalize(st);
    }
    return cols;
}

static void rebuildAlphabeticalOrders(sqlite3 *lib)
{
    auto sortKeyLess = [](const QPair<qint64, QString> &a, const QPair<qint64, QString> &b) {
        const QString ka = stripSortArticle(a.second).toLower();
        const QString kb = stripSortArticle(b.second).toLower();
        return ka != kb ? ka < kb : a.second.toLower() < b.second.toLower();
    };

    auto loadTable = [&](const char *sql) {
        QList<QPair<qint64, QString>> rows;
        sqlite3_stmt *st = nullptr;
        if (sqlite3_prepare_v2(lib, sql, -1, &st, nullptr) == SQLITE_OK) {
            while (sqlite3_step(st) == SQLITE_ROW) {
                const qint64 pid = sqlite3_column_int64(st, 0);
                const unsigned char *txt = sqlite3_column_text(st, 1);
                rows.append({pid, txt ? QString::fromUtf8(reinterpret_cast<const char *>(txt)) : QString()});
            }
            sqlite3_finalize(st);
        }
        return rows;
    };

    // Artists
    QHash<qint64, int> artistOrder;
    QList<QPair<qint64, QString>> artists = loadTable("SELECT pid, COALESCE(sort_name, name, '') FROM artist");
    std::sort(artists.begin(), artists.end(), sortKeyLess);
    sqlite3_stmt *up = nullptr;
    if (sqlite3_prepare_v2(lib, "UPDATE artist SET name_order=? WHERE pid=?", -1, &up, nullptr) == SQLITE_OK) {
        int order = 100;
        for (const auto &row : artists) {
            artistOrder.insert(row.first, order);
            sqlite3_reset(up);
            sqlite3_bind_int(up, 1, order);
            sqlite3_bind_int64(up, 2, row.first);
            sqlite3_step(up);
            order += 100;
        }
        sqlite3_finalize(up);
    }

    // Albums
    QHash<qint64, int> albumOrder;
    QList<QPair<qint64, QString>> albums = loadTable("SELECT pid, COALESCE(sort_name, name, '') FROM album");
    std::sort(albums.begin(), albums.end(), sortKeyLess);
    const QSet<QString> albCols = sqliteTableCols(lib, "album");
    if (sqlite3_prepare_v2(lib,
                           albCols.contains(QStringLiteral("sort_order"))
                               ? "UPDATE album SET name_order=?, sort_order=?, artist_order=COALESCE((SELECT name_order FROM artist WHERE artist.pid=album.artist_pid), 100) WHERE pid=?"
                               : "UPDATE album SET name_order=? WHERE pid=?",
                           -1, &up, nullptr) == SQLITE_OK) {
        int order = 100;
        for (const auto &row : albums) {
            albumOrder.insert(row.first, order);
            sqlite3_reset(up);
            sqlite3_bind_int(up, 1, order);
            if (albCols.contains(QStringLiteral("sort_order"))) {
                sqlite3_bind_int(up, 2, order);
                sqlite3_bind_int64(up, 3, row.first);
            } else {
                sqlite3_bind_int64(up, 2, row.first);
            }
            sqlite3_step(up);
            order += 100;
        }
        sqlite3_finalize(up);
    }

    // Track artists
    if (!sqliteTableCols(lib, "track_artist").isEmpty()) {
        QList<QPair<qint64, QString>> tas = loadTable("SELECT pid, COALESCE(sort_name, name, '') FROM track_artist");
        std::sort(tas.begin(), tas.end(), sortKeyLess);
        if (sqlite3_prepare_v2(lib, "UPDATE track_artist SET name_order=? WHERE pid=?", -1, &up, nullptr) == SQLITE_OK) {
            int order = 100;
            for (const auto &row : tas) {
                sqlite3_reset(up);
                sqlite3_bind_int(up, 1, order);
                sqlite3_bind_int64(up, 2, row.first);
                sqlite3_step(up);
                order += 100;
            }
            sqlite3_finalize(up);
        }
    }

    // Items
    QList<QPair<qint64, QString>> items = loadTable("SELECT pid, COALESCE(sort_title, title, '') FROM item");
    std::sort(items.begin(), items.end(), sortKeyLess);
    if (sqlite3_prepare_v2(lib, "UPDATE item SET title_order=? WHERE pid=?", -1, &up, nullptr) == SQLITE_OK) {
        int order = 100;
        for (const auto &row : items) {
            sqlite3_reset(up);
            sqlite3_bind_int(up, 1, order);
            sqlite3_bind_int64(up, 2, row.first);
            sqlite3_step(up);
            order += 100;
        }
        sqlite3_finalize(up);
    }
    sqlite3_exec(lib,
                 "UPDATE item SET "
                 "artist_order=COALESCE((SELECT name_order FROM artist WHERE artist.pid=item.artist_pid), 100), "
                 "album_order=COALESCE((SELECT name_order FROM album WHERE album.pid=item.album_pid), 100)",
                 nullptr, nullptr, nullptr);
}
#endif

void DeviceManager::cancelSync()
{
    m_cancel.store(true);
}

void DeviceManager::startSync(const QString &deviceId,
                              const QVector<Track> &tracks,
                              const QString &targetAppBundleId,
                              bool stageForMImport,
                              bool transcodeUnsupported,
                              bool pruneMissing)
{
    if (m_syncing.exchange(true))
        return;
    const IDeviceInfo devInfo = device(deviceId);
    if (devInfo.id.isEmpty()) {
        m_syncing.store(false);
        emit syncFinished(false, tr("Device is no longer connected."));
        return;
    }
    m_cancel.store(false);
    emit syncStarted(deviceId, tracks.size());

    QThread *worker = QThread::create([this, devInfo, tracks, targetAppBundleId, stageForMImport, transcodeUnsupported, pruneMissing] {
        int done = 0;
        int failed = 0;
        int skipped = 0;
        int removed = 0;
        QString err;
        QTemporaryDir tempDir;

        auto report = [this, &done, &tracks](const QString &msg) {
            QMetaObject::invokeMethod(this, [this, done, total = tracks.size(), msg] {
                emit syncProgress(done, total, msg);
            }, Qt::QueuedConnection);
        };

        if (devInfo.kind == IDeviceInfo::ClassicIPod) {
            const QString itlp = devInfo.mountPath + QStringLiteral("/iPod_Control/iTunes/iTunes Library.itlp");
            const QString libPath = itlp + QStringLiteral("/Library.itdb");
            const QString locPath = itlp + QStringLiteral("/Locations.itdb");
            const bool hasItlp = QFileInfo::exists(libPath) && QFileInfo::exists(locPath);

            QString backupDir;
            report(tr("Backing up iPod library database…"));
            backupIPodDatabase(devInfo.mountPath, &backupDir, nullptr);

            if (hasItlp) {
#ifdef HAVE_SQLITE3
                if (!ensureIPodHashInfo(devInfo.mountPath, &err)) {
                    // err already populated.
                } else {
                    sqlite3 *libDb = nullptr;
                    sqlite3 *locDb = nullptr;
                    if (sqlite3_open(libPath.toUtf8().constData(), &libDb) != SQLITE_OK ||
                        sqlite3_open(locPath.toUtf8().constData(), &locDb) != SQLITE_OK) {
                        err = tr("Could not open iPod SQLite library databases.");
                    } else {
                        auto trackKey = [](const QString &title, const QString &artist, const QString &album) {
                            return title.trimmed().toLower() + QLatin1Char('|') +
                                   artist.trimmed().toLower() + QLatin1Char('|') +
                                   album.trimmed().toLower();
                        };

                        QSet<QString> existing;
                        QHash<QString, qint64> artistPids;
                        QHash<QString, qint64> albumPids;
                        QHash<QString, qint64> trackArtistPids;
                        qint64 mainContainer = 0;
                        qint64 maxPos = 0;
                        qint64 defaultGenreId = 1;
                        qint64 nextTrackArtistPid = 1;

                        sqlite3_stmt *st = nullptr;
                        if (sqlite3_prepare_v2(libDb, "SELECT COALESCE(title,''), COALESCE(artist,''), COALESCE(album,'') FROM item", -1, &st, nullptr) == SQLITE_OK) {
                            while (sqlite3_step(st) == SQLITE_ROW) {
                                const QString t = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 0)));
                                const QString a = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 1)));
                                const QString al = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 2)));
                                existing.insert(trackKey(t, a, al));
                            }
                            sqlite3_finalize(st);
                        }
                        if (sqlite3_prepare_v2(libDb, "SELECT pid, COALESCE(name,'') FROM artist", -1, &st, nullptr) == SQLITE_OK) {
                            while (sqlite3_step(st) == SQLITE_ROW)
                                artistPids.insert(QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 1))).trimmed().toLower(),
                                                  sqlite3_column_int64(st, 0));
                            sqlite3_finalize(st);
                        }
                        if (sqlite3_prepare_v2(libDb, "SELECT pid, COALESCE(name,''), COALESCE(artist_pid,0) FROM album", -1, &st, nullptr) == SQLITE_OK) {
                            while (sqlite3_step(st) == SQLITE_ROW) {
                                const QString nm = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 1))).trimmed().toLower();
                                const qint64 ap = sqlite3_column_int64(st, 2);
                                albumPids.insert(nm + QLatin1Char('|') + QString::number(ap), sqlite3_column_int64(st, 0));
                            }
                            sqlite3_finalize(st);
                        }
                        if (sqlite3_prepare_v2(libDb, "SELECT pid FROM container WHERE distinguished_kind=0 LIMIT 1", -1, &st, nullptr) == SQLITE_OK) {
                            if (sqlite3_step(st) == SQLITE_ROW)
                                mainContainer = sqlite3_column_int64(st, 0);
                            sqlite3_finalize(st);
                        }
                        if (sqlite3_prepare_v2(libDb, "SELECT COALESCE(MAX(physical_order),0) FROM item", -1, &st, nullptr) == SQLITE_OK) {
                            if (sqlite3_step(st) == SQLITE_ROW)
                                maxPos = sqlite3_column_int64(st, 0);
                            sqlite3_finalize(st);
                        }
                        if (sqlite3_prepare_v2(libDb, "SELECT id FROM genre_map LIMIT 1", -1, &st, nullptr) == SQLITE_OK) {
                            if (sqlite3_step(st) == SQLITE_ROW)
                                defaultGenreId = sqlite3_column_int64(st, 0);
                            sqlite3_finalize(st);
                        }
                        const QSet<QString> taCols = sqliteTableCols(libDb, "track_artist");
                        if (!taCols.isEmpty()) {
                            if (sqlite3_prepare_v2(libDb, "SELECT pid, COALESCE(name,'') FROM track_artist", -1, &st, nullptr) == SQLITE_OK) {
                                while (sqlite3_step(st) == SQLITE_ROW) {
                                    const qint64 p = sqlite3_column_int64(st, 0);
                                    if (p >= nextTrackArtistPid)
                                        nextTrackArtistPid = p + 1;
                                    trackArtistPids.insert(QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 1))).trimmed().toLower(), p);
                                }
                                sqlite3_finalize(st);
                            }
                        }

                        const QSet<QString> itemCols = sqliteTableCols(libDb, "item");
                        const QSet<QString> albCols = sqliteTableCols(libDb, "album");
                        const QSet<QString> avCols = sqliteTableCols(libDb, "avformat_info");
                        const qint64 nowMac = qint64(QDateTime::currentSecsSinceEpoch()) + 2082844800LL;
                        int folderIdx = 0;
                        int addedCount = 0;

                        sqlite3_exec(libDb, "BEGIN TRANSACTION", nullptr, nullptr, nullptr);
                        sqlite3_exec(locDb, "BEGIN TRANSACTION", nullptr, nullptr, nullptr);

                        for (const Track &trItem : tracks) {
                            if (m_cancel.load())
                                break;
                            QString srcPath = trItem.path;
                            if (srcPath.isEmpty() || !QFileInfo::exists(srcPath)) {
                                ++failed;
                                ++done;
                                continue;
                            }
                            const QString title = trItem.displayTitle();
                            const QString artist = trItem.displayArtist();
                            const QString album = trItem.album.isEmpty() ? title : trItem.album;
                            const QString key = trackKey(title, artist, album);
                            if (existing.contains(key)) {
                                ++skipped;
                                ++done;
                                report(tr("Skipped %1 (already on iPod)").arg(title));
                                continue;
                            }

                            const QString ext = QFileInfo(srcPath).suffix().toLower();
                            if (ext != QLatin1String("mp3") && tempDir.isValid()) {
                                report(tr("Converting %1…").arg(title));
                                const QString conv = transcodeToMp3(srcPath, tempDir.path());
                                if (conv.isEmpty()) {
                                    ++failed;
                                    ++done;
                                    continue;
                                }
                                srcPath = conv;
                            }

                            const QString fName = QStringLiteral("F%1").arg(folderIdx % 50, 2, 10, QLatin1Char('0'));
                            ++folderIdx;
                            const QString relDir = fName;
                            const QString absDir = devInfo.mountPath + QStringLiteral("/iPod_Control/Music/") + relDir;
                            QDir().mkpath(absDir);
                            const QString shortFile = randomShortName(absDir);
                            const QString destRel = relDir + QLatin1Char('/') + shortFile;
                            const QString destAbs = absDir + QLatin1Char('/') + shortFile;

                            report(tr("Copying %1…").arg(title));
                            if (!QFile::copy(srcPath, destAbs)) {
                                ++failed;
                                ++done;
                                continue;
                            }

                            const qint64 fsize = QFileInfo(destAbs).size();
                            const double durSec = probeDurationSeconds(destAbs, trItem.duration);
                            const double durMs = durSec * 1000.0;
                            const qint64 durSamples = qint64(qRound(durSec * 44100.0));
                            const qint64 itemPid = randomPid63();
                            const QString artKey = artist.trimmed().toLower();
                            qint64 artistPid = artistPids.value(artKey, 0);
                            if (artistPid == 0) {
                                artistPid = randomPid63();
                                sqlite3_stmt *ins = nullptr;
                                if (sqlite3_prepare_v2(libDb,
                                                       "INSERT INTO artist (pid, kind, artwork_status, artwork_album_pid, name, name_order, sort_name, is_unknown, has_songs, has_music_videos) "
                                                       "VALUES (?, 2, 0, 0, ?, 100, ?, 0, 1, 0)",
                                                       -1, &ins, nullptr) == SQLITE_OK) {
                                    sqlite3_bind_int64(ins, 1, artistPid);
                                    sqlite3_bind_text(ins, 2, artist.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_text(ins, 3, artist.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                    sqlite3_step(ins);
                                    sqlite3_finalize(ins);
                                }
                                artistPids.insert(artKey, artistPid);
                            }

                            const QString albKey = album.trimmed().toLower() + QLatin1Char('|') + QString::number(artistPid);
                            qint64 albumPid = albumPids.value(albKey, 0);
                            if (albumPid == 0) {
                                albumPid = randomPid63();
                                sqlite3_stmt *ins = nullptr;
                                const char *albSql = albCols.contains(QStringLiteral("artist_count_calc"))
                                                         ? "INSERT INTO album (pid, kind, artwork_status, artwork_item_pid, artist_pid, user_rating, name, name_order, all_compilations, season_number, is_unknown, has_songs, has_music_videos, sort_order, artist_order, sort_name, artist_count_calc) "
                                                           "VALUES (?, 2, 0, 0, ?, 0, ?, 100, 0, 0, 0, 1, 0, 100, 100, ?, 1)"
                                                         : "INSERT INTO album (pid, kind, artwork_status, artwork_item_pid, artist_pid, user_rating, name, name_order, all_compilations, season_number, is_unknown, has_songs, has_music_videos, sort_name) "
                                                           "VALUES (?, 2, 0, 0, ?, 0, ?, 100, 0, 0, 0, 1, 0, ?)";
                                if (sqlite3_prepare_v2(libDb, albSql, -1, &ins, nullptr) == SQLITE_OK) {
                                    sqlite3_bind_int64(ins, 1, albumPid);
                                    sqlite3_bind_int64(ins, 2, artistPid);
                                    sqlite3_bind_text(ins, 3, album.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                    sqlite3_bind_text(ins, 4, album.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                    sqlite3_step(ins);
                                    sqlite3_finalize(ins);
                                }
                                albumPids.insert(albKey, albumPid);
                            }

                            qint64 taPid = 0;
                            if (!taCols.isEmpty()) {
                                taPid = trackArtistPids.value(artKey, 0);
                                if (taPid == 0) {
                                    taPid = nextTrackArtistPid++;
                                    sqlite3_stmt *ins = nullptr;
                                    const char *taSql = taCols.contains(QStringLiteral("has_non_compilation_tracks"))
                                                            ? "INSERT INTO track_artist (pid, name, name_order, sort_name, has_songs, has_music_videos, has_non_compilation_tracks, is_unknown, album_count) "
                                                              "VALUES (?, ?, 100, ?, 1, 0, 1, 0, 1)"
                                                            : "INSERT INTO track_artist (pid, name, name_order, sort_name) VALUES (?, ?, 100, ?)";
                                    if (sqlite3_prepare_v2(libDb, taSql, -1, &ins, nullptr) == SQLITE_OK) {
                                        sqlite3_bind_int64(ins, 1, taPid);
                                        sqlite3_bind_text(ins, 2, artist.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                        sqlite3_bind_text(ins, 3, artist.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                        sqlite3_step(ins);
                                        sqlite3_finalize(ins);
                                    }
                                    trackArtistPids.insert(artKey, taPid);
                                }
                            }

                            ++maxPos;
                            sqlite3_stmt *ins = nullptr;
                            if (sqlite3_prepare_v2(libDb,
                                                   "INSERT INTO item (pid, media_kind, is_song, date_modified, year, artwork_status, artwork_cache_id, total_time_ms, "
                                                   "track_number, track_count, disc_number, disc_count, genre_id, album_pid, artist_pid, composer_pid, "
                                                   "title, artist, album, album_artist, sort_title, sort_artist, sort_album, sort_album_artist, "
                                                   "title_order, artist_order, album_order, genre_order, composer_order, album_artist_order, series_name_order, "
                                                   "track_artist_pid, physical_order) "
                                                   "VALUES (?, 1, 1, ?, ?, 0, 0, ?, ?, ?, ?, ?, ?, ?, ?, 0, ?, ?, ?, ?, ?, ?, ?, ?, 100, 100, 100, 0, 0, 0, 0, ?, ?)",
                                                   -1, &ins, nullptr) == SQLITE_OK) {
                                sqlite3_bind_int64(ins, 1, itemPid);
                                sqlite3_bind_int64(ins, 2, nowMac);
                                sqlite3_bind_int(ins, 3, trItem.year > 10000 ? trItem.year / 10000 : trItem.year);
                                sqlite3_bind_double(ins, 4, durMs);
                                sqlite3_bind_int(ins, 5, trItem.trackNo);
                                sqlite3_bind_int(ins, 6, trItem.trackCount);
                                sqlite3_bind_int(ins, 7, trItem.discNo > 0 ? trItem.discNo : 1);
                                sqlite3_bind_int(ins, 8, trItem.discCount > 0 ? trItem.discCount : 1);
                                sqlite3_bind_int64(ins, 9, defaultGenreId);
                                sqlite3_bind_int64(ins, 10, albumPid);
                                sqlite3_bind_int64(ins, 11, artistPid);
                                sqlite3_bind_text(ins, 12, title.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 13, artist.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 14, album.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 15, (trItem.albumArtist.isEmpty() ? artist : trItem.albumArtist).toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 16, title.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 17, artist.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 18, album.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_text(ins, 19, (trItem.albumArtist.isEmpty() ? artist : trItem.albumArtist).toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_int64(ins, 20, taPid);
                                sqlite3_bind_int64(ins, 21, maxPos);
                                sqlite3_step(ins);
                                sqlite3_finalize(ins);
                            }

                            if (!avCols.isEmpty() &&
                                sqlite3_prepare_v2(libDb,
                                                   "INSERT INTO avformat_info (item_pid, sub_id, audio_format, bit_rate, sample_rate, duration, "
                                                   "gapless_heuristic_info, gapless_encoding_delay, gapless_encoding_drain, gapless_last_frame_resynch, "
                                                   "analysis_inhibit_flags, audio_fingerprint, volume_normalization_energy) "
                                                   "VALUES (?, 0, 301, ?, 44100.0, ?, 0, 0, 0, 0, 0, 0, 0)",
                                                   -1, &ins, nullptr) == SQLITE_OK) {
                                sqlite3_bind_int64(ins, 1, itemPid);
                                sqlite3_bind_int(ins, 2, ext == QLatin1String("mp3") && trItem.bitrate > 0 ? trItem.bitrate : 256);
                                sqlite3_bind_int64(ins, 3, durSamples);
                                sqlite3_step(ins);
                                sqlite3_finalize(ins);
                            }

                            if (mainContainer != 0 &&
                                sqlite3_prepare_v2(libDb, "INSERT INTO item_to_container (item_pid, container_pid, physical_order) VALUES (?, ?, ?)", -1, &ins, nullptr) == SQLITE_OK) {
                                sqlite3_bind_int64(ins, 1, itemPid);
                                sqlite3_bind_int64(ins, 2, mainContainer);
                                sqlite3_bind_int64(ins, 3, maxPos);
                                sqlite3_step(ins);
                                sqlite3_finalize(ins);
                            }

                            if (sqlite3_prepare_v2(locDb,
                                                   "INSERT INTO location (item_pid, sub_id, base_location_id, location_type, location, extension, kind_id, date_created, file_size) "
                                                   "VALUES (?, 0, 1, 1179208773, ?, 1297101600, 1, ?, ?)",
                                                   -1, &ins, nullptr) == SQLITE_OK) {
                                sqlite3_bind_int64(ins, 1, itemPid);
                                sqlite3_bind_text(ins, 2, destRel.toUtf8().constData(), -1, SQLITE_TRANSIENT);
                                sqlite3_bind_int64(ins, 3, nowMac);
                                sqlite3_bind_int64(ins, 4, fsize);
                                sqlite3_step(ins);
                                sqlite3_finalize(ins);
                            }

                            existing.insert(key);
                            ++addedCount;
                            ++done;
                            report(tr("Synced %1 of %2").arg(done).arg(tracks.size()));
                        }

                        if (!m_cancel.load() && pruneMissing) {
                            QSet<QString> wantedKeys;
                            for (const Track &t : tracks) {
                                if (!t.path.isEmpty() && QFileInfo::exists(t.path)) {
                                    const QString tt = t.displayTitle();
                                    const QString aa = t.displayArtist();
                                    const QString al = t.album.isEmpty() ? tt : t.album;
                                    wantedKeys.insert(trackKey(tt, aa, al));
                                }
                            }
                            QList<qint64> toDelete;
                            if (sqlite3_prepare_v2(libDb, "SELECT pid, COALESCE(title,''), COALESCE(artist,''), COALESCE(album,'') FROM item", -1, &st, nullptr) == SQLITE_OK) {
                                while (sqlite3_step(st) == SQLITE_ROW) {
                                    const qint64 pid = sqlite3_column_int64(st, 0);
                                    const QString t = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 1)));
                                    const QString a = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 2)));
                                    const QString al = QString::fromUtf8(reinterpret_cast<const char *>(sqlite3_column_text(st, 3)));
                                    if (!wantedKeys.contains(trackKey(t, a, al)))
                                        toDelete.append(pid);
                                }
                                sqlite3_finalize(st);
                            }
                            if (!toDelete.isEmpty()) {
                                report(tr("Removing %1 deleted tracks…").arg(toDelete.size()));
                                sqlite3_stmt *qLoc = nullptr, *dLoc = nullptr, *dItem = nullptr, *dAv = nullptr, *dC = nullptr;
                                sqlite3_prepare_v2(locDb, "SELECT location FROM location WHERE item_pid=?", -1, &qLoc, nullptr);
                                sqlite3_prepare_v2(locDb, "DELETE FROM location WHERE item_pid=?", -1, &dLoc, nullptr);
                                sqlite3_prepare_v2(libDb, "DELETE FROM item WHERE pid=?", -1, &dItem, nullptr);
                                sqlite3_prepare_v2(libDb, "DELETE FROM avformat_info WHERE item_pid=?", -1, &dAv, nullptr);
                                sqlite3_prepare_v2(libDb, "DELETE FROM item_to_container WHERE item_pid=?", -1, &dC, nullptr);
                                for (qint64 pid : toDelete) {
                                    if (qLoc) {
                                        sqlite3_reset(qLoc);
                                        sqlite3_bind_int64(qLoc, 1, pid);
                                        if (sqlite3_step(qLoc) == SQLITE_ROW) {
                                            const unsigned char *rel = sqlite3_column_text(qLoc, 0);
                                            if (rel) {
                                                const QString abs = devInfo.mountPath + QStringLiteral("/iPod_Control/Music/") +
                                                                    QString::fromUtf8(reinterpret_cast<const char *>(rel));
                                                QFile::remove(abs);
                                            }
                                        }
                                    }
                                    for (sqlite3_stmt *ds : {dLoc, dItem, dAv, dC}) {
                                        if (ds) {
                                            sqlite3_reset(ds);
                                            sqlite3_bind_int64(ds, 1, pid);
                                            sqlite3_step(ds);
                                        }
                                    }
                                    ++removed;
                                }
                                for (sqlite3_stmt *s : {qLoc, dLoc, dItem, dAv, dC}) {
                                    if (s)
                                        sqlite3_finalize(s);
                                }
                                // Drop orphaned albums, artists, and track_artists.
                                sqlite3_exec(libDb, "DELETE FROM album WHERE pid NOT IN (SELECT DISTINCT album_pid FROM item WHERE album_pid IS NOT NULL)", nullptr, nullptr, nullptr);
                                sqlite3_exec(libDb, "DELETE FROM artist WHERE pid NOT IN (SELECT DISTINCT artist_pid FROM item WHERE artist_pid IS NOT NULL)", nullptr, nullptr, nullptr);
                                if (!taCols.isEmpty())
                                    sqlite3_exec(libDb, "DELETE FROM track_artist WHERE pid NOT IN (SELECT DISTINCT track_artist_pid FROM item WHERE track_artist_pid IS NOT NULL)", nullptr, nullptr, nullptr);
                            }
                        }

                        if (!m_cancel.load() && (addedCount > 0 || removed > 0)) {
                            report(tr("Updating album artwork…"));
                            rebuildIPodArtworkDb(devInfo.mountPath, libDb, tracks);
                            report(tr("Updating Cover Flow & alphabetical order…"));
                            rebuildAlphabeticalOrders(libDb);
                            sqlite3_exec(libDb, "COMMIT", nullptr, nullptr, nullptr);
                            sqlite3_exec(locDb, "COMMIT", nullptr, nullptr, nullptr);
                        } else {
                            sqlite3_exec(libDb, "ROLLBACK", nullptr, nullptr, nullptr);
                            sqlite3_exec(locDb, "ROLLBACK", nullptr, nullptr, nullptr);
                        }
                    }
                    if (libDb)
                        sqlite3_close(libDb);
                    if (locDb)
                        sqlite3_close(locDb);

                    if (err.isEmpty() && !m_cancel.load()) {
                        if (!signLocationsCbk(devInfo.mountPath, &err) && !backupDir.isEmpty())
                            restoreLatestIPodBackup(devInfo.mountPath, nullptr);
                        else {
                            QFile::remove(devInfo.mountPath + QStringLiteral("/iPod_Control/iTunes/iTunesDB"));
                            ::sync();
                        }
                    }
                }
#else
                err = tr("Native iTunes Library.itlp syncing requires sqlite3 at build time.");
#endif
            } else {
#ifdef HAVE_LIBGPOD
            GError *gerr = nullptr;
            if (!ensureIPodHashInfo(devInfo.mountPath, &err)) {
                // err populated with exact HashInfo/SysInfo failure message.
            }
            Itdb_iTunesDB *db = err.isEmpty() ? itdb_parse(devInfo.mountPath.toUtf8().constData(), &gerr) : nullptr;
            if (!err.isEmpty()) {
                // Already set a clear pre-sync error message above.
            } else if (!db) {
                err = gerr ? QString::fromUtf8(gerr->message) : tr("Could not read iPod database.");
                if (gerr)
                    g_error_free(gerr);
            } else {
                Itdb_Playlist *mpl = itdb_playlist_mpl(db);
                auto trackKey = [](const QString &title, const QString &artist, const QString &album) {
                    return title.trimmed().toLower() + QLatin1Char('|') +
                           artist.trimmed().toLower() + QLatin1Char('|') +
                           album.trimmed().toLower();
                };
                QSet<QString> existing;
                for (GList *l = db->tracks; l != nullptr; l = l->next) {
                    const Itdb_Track *et = static_cast<const Itdb_Track *>(l->data);
                    if (!et)
                        continue;
                    const QString t = et->title ? QString::fromUtf8(et->title) : QString();
                    const QString a = et->artist ? QString::fromUtf8(et->artist) : QString();
                    const QString al = et->album ? QString::fromUtf8(et->album) : QString();
                    existing.insert(trackKey(t, a, al));
                }

                for (const Track &trItem : tracks) {
                    if (m_cancel.load())
                        break;
                    QString srcPath = trItem.path;
                    if (srcPath.isEmpty() || !QFileInfo::exists(srcPath)) {
                        ++failed;
                        ++done;
                        continue;
                    }
                    const QString key = trackKey(trItem.displayTitle(), trItem.displayArtist(), trItem.album);
                    if (existing.contains(key)) {
                        ++skipped;
                        ++done;
                        report(tr("Skipped %1 (already on iPod)").arg(trItem.displayTitle()));
                        continue;
                    }
                    if (transcodeUnsupported && needsTranscode(srcPath) && tempDir.isValid()) {
                        report(tr("Converting %1…").arg(trItem.displayTitle()));
                        const QString conv = transcodeToM4a(srcPath, tempDir.path());
                        if (!conv.isEmpty())
                            srcPath = conv;
                    }
                    report(tr("Copying %1…").arg(trItem.displayTitle()));
                    Itdb_Track *it = itdb_track_new();
                    it->title = g_strdup(trItem.displayTitle().toUtf8().constData());
                    it->artist = g_strdup(trItem.displayArtist().toUtf8().constData());
                    it->album = g_strdup(trItem.album.toUtf8().constData());
                    it->genre = g_strdup(trItem.genre.toUtf8().constData());
                    it->track_nr = trItem.trackNo;
                    it->cd_nr = trItem.discNo;
                    it->year = trItem.year;
                    it->tracklen = int(trItem.duration);
                    it->size = int(QFileInfo(srcPath).size());
                    itdb_track_add(db, it, -1);
                    if (mpl)
                        itdb_playlist_add_track(mpl, it, -1);
                    if (itdb_cp_track_to_ipod(it, srcPath.toUtf8().constData(), &gerr)) {
                        existing.insert(key);
                    } else {
                        ++failed;
                        if (gerr) {
                            g_error_free(gerr);
                            gerr = nullptr;
                        }
                    }
                    ++done;
                    report(tr("Synced %1 of %2").arg(done).arg(tracks.size()));
                }
                if (!m_cancel.load() && !itdb_write(db, &gerr)) {
                    err = gerr ? QString::fromUtf8(gerr->message) : tr("Failed to save iPod database.");
                    if (gerr)
                        g_error_free(gerr);
                    if (!backupDir.isEmpty())
                        restoreLatestIPodBackup(devInfo.mountPath, nullptr);
                }
                itdb_free(db);
            }
#else
            err = tr("Classic iPod syncing requires libgpod at build time.");
#endif
            }
        } else if (devInfo.kind == IDeviceInfo::IOS) {
#ifdef HAVE_LIBIMOBILEDEVICE
            idevice_t dev = nullptr;
            lockdownd_client_t lockdown = nullptr;
            house_arrest_client_t ha = nullptr;
            afc_client_t afc = nullptr;
            lockdownd_service_descriptor_t svc = nullptr;
            const QByteArray udidUtf8 = devInfo.id.toUtf8();

            if (idevice_new(&dev, udidUtf8.constData()) != IDEVICE_E_SUCCESS || !dev) {
                err = tr("Could not connect to iOS device.");
            } else if (lockdownd_client_new_with_handshake(dev, &lockdown, "mavernix-itunes") != LOCKDOWN_E_SUCCESS || !lockdown) {
                err = tr("Device is not trusted. Unlock it and tap Trust.");
            } else {
                QString baseDir;
                if (stageForMImport || targetAppBundleId.isEmpty()) {
                    if (lockdownd_start_service(lockdown, AFC_SERVICE_NAME, &svc) == LOCKDOWN_E_SUCCESS && svc) {
                        if (afc_client_new(dev, svc, &afc) == AFC_E_SUCCESS && afc)
                            baseDir = QStringLiteral("MavernixSync/Music");
                    }
                } else {
                    if (lockdownd_start_service(lockdown, HOUSE_ARREST_SERVICE_NAME, &svc) == LOCKDOWN_E_SUCCESS && svc) {
                        if (house_arrest_client_new(dev, svc, &ha) == HOUSE_ARREST_E_SUCCESS && ha) {
                            const QByteArray bid = targetAppBundleId.toUtf8();
                            if (house_arrest_send_command(ha, "VendDocuments", bid.constData()) == HOUSE_ARREST_E_SUCCESS) {
                                plist_t dict = nullptr;
                                if (house_arrest_get_result(ha, &dict) == HOUSE_ARREST_E_SUCCESS && dict) {
                                    const QString errVal = plistString(plist_dict_get_item(dict, "Error"));
                                    plist_free(dict);
                                    if (errVal.isEmpty() && afc_client_new_from_house_arrest_client(ha, &afc) == AFC_E_SUCCESS)
                                        baseDir = QStringLiteral("Documents/Music");
                                }
                            }
                        }
                    }
                }

                if (!afc) {
                    err = stageForMImport
                              ? tr("Could not open AFC media service on device.")
                              : tr("Could not open File Sharing for the selected app.");
                } else {
                    afcEnsureDir(afc, baseDir);
                    QJsonArray manifestTracks;
                    for (const Track &trItem : tracks) {
                        if (m_cancel.load())
                            break;
                        QString srcPath = trItem.path;
                        if (srcPath.isEmpty() || !QFileInfo::exists(srcPath)) {
                            ++failed;
                            ++done;
                            continue;
                        }
                        const QString artistDir = sanitizeComponent(trItem.displayArtist());
                        const QString albumDir = sanitizeComponent(trItem.album.isEmpty() ? QStringLiteral("Singles") : trItem.album);
                        const bool willTranscode = transcodeUnsupported && needsTranscode(srcPath);
                        const QString targetName = sanitizeComponent(
                            willTranscode ? QFileInfo(srcPath).completeBaseName() + QStringLiteral(".m4a")
                                          : QFileInfo(srcPath).fileName());
                        const QString folder = baseDir + QLatin1Char('/') + artistDir + QLatin1Char('/') + albumDir;
                        const QString remotePath = folder + QLatin1Char('/') + targetName;
                        const QString relPath = artistDir + QLatin1Char('/') + albumDir + QLatin1Char('/') + targetName;

                        if (afcFileExists(afc, remotePath)) {
                            manifestTracks.append(trackManifestEntry(trItem, relPath));
                            ++skipped;
                            ++done;
                            report(tr("Skipped %1 (already on device)").arg(trItem.displayTitle()));
                            continue;
                        }

                        if (willTranscode && tempDir.isValid()) {
                            report(tr("Converting %1…").arg(trItem.displayTitle()));
                            const QString conv = transcodeToM4a(srcPath, tempDir.path());
                            if (!conv.isEmpty())
                                srcPath = conv;
                        }

                        report(tr("Copying %1…").arg(trItem.displayTitle()));
                        afcEnsureDir(afc, folder);
                        if (afcUploadFile(afc, srcPath, remotePath)) {
                            manifestTracks.append(trackManifestEntry(trItem, relPath));
                        } else {
                            ++failed;
                        }
                        ++done;
                        report(tr("Synced %1 of %2").arg(done).arg(tracks.size()));
                    }
                    // Write manifest.json for the companion jailbreak MImport scanner
                    // or third-party apps that want track metadata alongside files.
                    QJsonObject root;
                    root.insert(QStringLiteral("version"), 1);
                    root.insert(QStringLiteral("source"), QStringLiteral("Mavernix iTunes"));
                    root.insert(QStringLiteral("mimport"), stageForMImport);
                    root.insert(QStringLiteral("prune"), pruneMissing);
                    root.insert(QStringLiteral("tracks"), manifestTracks);
                    const QString manifestPath = baseDir + QStringLiteral("/mavernix-sync-manifest.json");
                    afcUploadBytes(afc, QJsonDocument(root).toJson(QJsonDocument::Indented), manifestPath);
                    afc_client_free(afc);

                    // For Jailbreak MImport staging, attempt to open MImport in bulk
                    // over USB (iproxy + SSH) right after staging finishes.
                    bool triggeredMImport = false;
                    if (stageForMImport && !m_cancel.load()) {
                        const QString iproxy = QStandardPaths::findExecutable(QStringLiteral("iproxy"));
                        const QString ssh = QStandardPaths::findExecutable(QStringLiteral("ssh"));
                        const QString sshpass = QStandardPaths::findExecutable(QStringLiteral("sshpass"));
                        if (!iproxy.isEmpty() && !ssh.isEmpty()) {
                            QProcess proxy;
                            proxy.start(iproxy, {QStringLiteral("-u"), devInfo.id, QStringLiteral("2222"), QStringLiteral("22")});
                            if (proxy.waitForStarted(1500)) {
                                QThread::msleep(350);
                                QProcess trigger;
                                trigger.start(ssh, {
                                    QStringLiteral("-p"), QStringLiteral("2222"),
                                    QStringLiteral("-o"), QStringLiteral("BatchMode=yes"),
                                    QStringLiteral("-o"), QStringLiteral("StrictHostKeyChecking=no"),
                                    QStringLiteral("-o"), QStringLiteral("UserKnownHostsFile=/dev/null"),
                                    QStringLiteral("-o"), QStringLiteral("ConnectTimeout=3"),
                                    QStringLiteral("root@127.0.0.1"),
                                    QStringLiteral("mavernix-import --batch")
                                });
                                if (trigger.waitForFinished(6000) && trigger.exitCode() == 0) {
                                    triggeredMImport = true;
                                } else if (!sshpass.isEmpty()) {
                                    QProcess fallback;
                                    fallback.start(sshpass, {
                                        QStringLiteral("-p"), QStringLiteral("alpine"),
                                        ssh,
                                        QStringLiteral("-p"), QStringLiteral("2222"),
                                        QStringLiteral("-o"), QStringLiteral("StrictHostKeyChecking=no"),
                                        QStringLiteral("-o"), QStringLiteral("UserKnownHostsFile=/dev/null"),
                                        QStringLiteral("-o"), QStringLiteral("ConnectTimeout=3"),
                                        QStringLiteral("root@127.0.0.1"),
                                        QStringLiteral("mavernix-import --batch")
                                    });
                                    if (fallback.waitForFinished(6000) && fallback.exitCode() == 0)
                                        triggeredMImport = true;
                                }
                                proxy.terminate();
                                proxy.waitForFinished(1000);
                            }
                        }
                    }
                    if (triggeredMImport)
                        report(tr("Opened MImport on device."));
                }
            }
            if (ha)
                house_arrest_client_free(ha);
            if (svc)
                lockdownd_service_descriptor_free(svc);
            if (lockdown)
                lockdownd_client_free(lockdown);
            if (dev)
                idevice_free(dev);
#else
            err = tr("iOS syncing requires libimobiledevice at build time.");
#endif
        }

        const bool ok = err.isEmpty() && !m_cancel.load();
        const int copied = done - failed - skipped;
        QString msg;
        if (!err.isEmpty())
            msg = err;
        else if (m_cancel.load())
            msg = tr("Sync canceled (%1 copied, %2 skipped).").arg(copied).arg(skipped);
        else if (failed > 0)
            msg = tr("Synced %1 tracks (%2 skipped, %3 failed).").arg(copied).arg(skipped).arg(failed);
        else if (stageForMImport && devInfo.kind == IDeviceInfo::IOS)
            msg = tr("Staged %1 tracks in Media/MavernixSync/Music (%2 skipped).").arg(copied).arg(skipped);
        else if (removed > 0)
            msg = tr("Synced %1 tracks (%2 skipped, %3 removed).").arg(copied).arg(skipped).arg(removed);
        else if (skipped > 0)
            msg = tr("Synced %1 tracks (%2 already on device).").arg(copied).arg(skipped);
        else
            msg = tr("Synced %1 tracks successfully.").arg(copied);

        QMetaObject::invokeMethod(this, [this, ok, msg] {
            m_syncing.store(false);
            emit syncFinished(ok, msg);
            refresh();
        }, Qt::QueuedConnection);
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

DevicePage::DevicePage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(28, 22, 28, 20);
    root->setSpacing(14);

    auto *header = new QHBoxLayout;
    auto *titles = new QVBoxLayout;
    m_title = new QLabel(tr("Device"));
    m_title->setFont(Theme::font(20, true));
    m_subtitle = new QLabel;
    m_subtitle->setStyleSheet(QStringLiteral("color: #777;"));
    titles->addWidget(m_title);
    titles->addWidget(m_subtitle);
    header->addLayout(titles, 1);

    m_ejectBtn = new QPushButton(tr("Eject"));
    connect(m_ejectBtn, &QPushButton::clicked, this, [this] {
        if (!m_deviceId.isEmpty())
            emit ejectRequested(m_deviceId);
    });
    header->addWidget(m_ejectBtn);
    root->addLayout(header);

    auto *storageBox = new QGroupBox(tr("Capacity"));
    auto *storageLayout = new QVBoxLayout(storageBox);
    m_storageBar = new QProgressBar;
    m_storageBar->setRange(0, 100);
    m_storageBar->setTextVisible(false);
    m_storageBar->setFixedHeight(14);
    m_storageText = new QLabel;
    storageLayout->addWidget(m_storageBar);
    storageLayout->addWidget(m_storageText);
    root->addWidget(storageBox);

    auto *optsBox = new QGroupBox(tr("Music Sync Options"));
    auto *opts = new QFormLayout(optsBox);
    m_targetApp = new QComboBox;
    opts->addRow(tr("Target player app:"), m_targetApp);
    m_mimportMode = new QCheckBox(tr("Stage in Media/MavernixSync/Music for Jailbreak MImport (with manifest.json)"));
    opts->addRow(QString(), m_mimportMode);
    m_transcode = new QCheckBox(tr("Convert FLAC / Ogg / Opus to AAC (256 kbps) during sync"));
    m_transcode->setChecked(true);
    opts->addRow(QString(), m_transcode);
    m_pruneMissing = new QCheckBox(tr("Remove songs on iPod that are not in the sync selection"));
    m_pruneMissing->setChecked(QSettings().value(QStringLiteral("DeviceSync/PruneMissing"), true).toBool());
    connect(m_pruneMissing, &QCheckBox::toggled, this, [](bool on) {
        QSettings().setValue(QStringLiteral("DeviceSync/PruneMissing"), on);
    });
    opts->addRow(QString(), m_pruneMissing);
    root->addWidget(optsBox);

    m_helpNote = new QLabel;
    m_helpNote->setWordWrap(true);
    m_helpNote->setStyleSheet(QStringLiteral("color: #777; font-size: 11px; padding: 2px 4px;"));
    root->addWidget(m_helpNote);

    connect(m_mimportMode, &QCheckBox::toggled, this, [this](bool on) {
        m_targetApp->setEnabled(!on && m_targetApp->count() > 0);
    });

    auto *plBox = new QGroupBox(tr("Sync Selection (leave all unchecked to sync entire Music library)"));
    auto *plLayout = new QVBoxLayout(plBox);
    m_playlists = new QListWidget;
    m_playlists->setMinimumHeight(110);
    plLayout->addWidget(m_playlists);
    root->addWidget(plBox, 1);

    auto *bottom = new QHBoxLayout;
    m_syncBar = new QProgressBar;
    m_syncBar->setRange(0, 100);
    m_syncBar->setVisible(false);
    m_status = new QLabel;
    m_restoreBtn = new QPushButton(tr("Restore Backup"));
    m_restoreBtn->setVisible(false);
    connect(m_restoreBtn, &QPushButton::clicked, this, [this] {
        const IDeviceInfo d = DeviceManager::instance().device(m_deviceId);
        if (d.kind != IDeviceInfo::ClassicIPod)
            return;
        QString err;
        const bool ok = DeviceManager::instance().restoreLatestIPodBackup(d.mountPath, &err);
        m_status->setText(ok ? tr("Restored latest iPod library backup.") : err);
        m_status->setStyleSheet(ok ? QString() : QStringLiteral("color: #c33;"));
    });
    m_syncBtn = new QPushButton(tr("Sync"));
    m_syncBtn->setDefault(true);
    bottom->addWidget(m_syncBar, 1);
    bottom->addWidget(m_status, 1);
    bottom->addWidget(m_restoreBtn);
    bottom->addWidget(m_syncBtn);
    root->addLayout(bottom);

    connect(m_syncBtn, &QPushButton::clicked, this, [this] {
        if (DeviceManager::instance().syncing())
            DeviceManager::instance().cancelSync();
        else
            startSync();
    });

    connect(&DeviceManager::instance(), &DeviceManager::devicesChanged, this, &DevicePage::reloadDevice);
    connect(&DeviceManager::instance(), &DeviceManager::syncStarted, this, [this](const QString &id, int total) {
        if (id != m_deviceId)
            return;
        m_syncBar->setVisible(true);
        m_syncBar->setRange(0, qMax(1, total));
        m_syncBar->setValue(0);
        m_status->setText(tr("Preparing sync…"));
        m_syncBtn->setText(tr("Cancel"));
    });
    connect(&DeviceManager::instance(), &DeviceManager::syncProgress, this, [this](int done, int total, const QString &st) {
        m_syncBar->setRange(0, qMax(1, total));
        m_syncBar->setValue(done);
        m_status->setText(st);
    });
    connect(&DeviceManager::instance(), &DeviceManager::syncFinished, this, [this](bool ok, const QString &msg) {
        m_syncBar->setVisible(false);
        m_syncBtn->setText(tr("Sync"));
        m_status->setText(msg);
        m_status->setStyleSheet(ok ? QString() : QStringLiteral("color: #c33;"));
        reloadDevice();
    });
}

void DevicePage::setDevice(const QString &deviceId)
{
    m_deviceId = deviceId;
    reloadDevice();
}

void DevicePage::reloadDevice()
{
    const IDeviceInfo d = DeviceManager::instance().device(m_deviceId);
    if (d.id.isEmpty())
        return;
    m_title->setText(d.name);
    m_subtitle->setText(d.displaySubtitle());
    if (d.totalBytes > 0) {
        const qint64 used = qMax<qint64>(0, d.totalBytes - d.freeBytes);
        m_storageBar->setValue(int(std::clamp<qint64>(used * 100 / d.totalBytes, 0, 100)));
        m_storageText->setText(tr("%1 used · %2 free of %3")
                                   .arg(formatSize(used), formatSize(d.freeBytes), formatSize(d.totalBytes)));
    } else {
        m_storageBar->setValue(0);
        m_storageText->setText(tr("Capacity unavailable"));
    }

    const bool isIOS = d.kind == IDeviceInfo::IOS;
    m_mimportMode->setVisible(isIOS);
    m_targetApp->setVisible(isIOS);
    m_pruneMissing->setVisible(d.kind == IDeviceInfo::ClassicIPod || isIOS);
    m_pruneMissing->setText(isIOS ? tr("Remove songs on iPhone that are not in the sync selection")
                                  : tr("Remove songs on iPod that are not in the sync selection"));
    m_restoreBtn->setVisible(d.kind == IDeviceInfo::ClassicIPod);
    m_restoreBtn->setEnabled(d.kind == IDeviceInfo::ClassicIPod &&
                             !DeviceManager::instance().latestIPodBackup(d.mountPath).isEmpty());
    if (isIOS) {
        m_helpNote->setText(tr(
            "Tip: If music doesn't auto-import into the Music app after syncing, make sure the device is unlocked and trusted, "
            "and install Mavernix iOS Sync Import (Cydia/Sileo/Zebra repo: https://davit-2100.github.io/Mavernix/ — requires MImport + OpenSSH), "
            "or choose a File Sharing player app above (VLC, foobar2000, Doppler, Flacbox)."));
    } else if (d.kind == IDeviceInfo::ClassicIPod) {
        const bool hasItlp = QFileInfo::exists(d.mountPath + QStringLiteral("/iPod_Control/iTunes/iTunes Library.itlp/Library.itdb"));
        if (hasItlp) {
            m_helpNote->setText(tr(
                "Tip: Nano 5G / Classic databases are backed up automatically before every sync (use Restore Backup to roll back). "
                "If this iPod was just factory-restored and has never been synced before, sync it once on macOS/Windows iTunes to initialize its Hash72 signature — "
                "after that, Mavernix handles SysInfo, HashInfo, artwork, and syncing automatically."));
        } else {
            m_helpNote->setText(tr(
                "Tip: Classic iPods sync directly via libgpod. If a sync fails or songs don't appear, check that iPod_Control/Device/SysInfo exists "
                "or click Restore Backup to roll back the database."));
        }
    } else {
        m_helpNote->clear();
    }
    populateTargets();

    m_playlists->clear();
    for (const Playlist &p : Library::instance().playlists()) {
        if (p.kind == Playlist::Remote)
            continue;
        auto *it = new QListWidgetItem(p.name, m_playlists);
        it->setData(Qt::UserRole, p.id);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Unchecked);
    }
    m_syncBtn->setEnabled(d.paired || d.kind == IDeviceInfo::ClassicIPod);
}

void DevicePage::populateTargets()
{
    const IDeviceInfo d = DeviceManager::instance().device(m_deviceId);
    m_targetApp->clear();
    for (const SyncApp &app : d.apps) {
        const QString label = app.preferred ? QStringLiteral("%1 ★").arg(app.name) : app.name;
        m_targetApp->addItem(label, app.bundleId);
    }
    m_targetApp->setEnabled(!m_mimportMode->isChecked() && m_targetApp->count() > 0);
}

void DevicePage::startSync()
{
    QSet<int> trackIds;
    bool anyChecked = false;
    for (int i = 0; i < m_playlists->count(); ++i) {
        QListWidgetItem *it = m_playlists->item(i);
        if (it->checkState() == Qt::Checked) {
            anyChecked = true;
            for (int tid : Library::instance().playlistTracks(it->data(Qt::UserRole).toString()))
                trackIds.insert(tid);
        }
    }
    if (!anyChecked) {
        for (int tid : Library::instance().allIds())
            trackIds.insert(tid);
    }

    QVector<Track> tracks;
    for (int tid : trackIds) {
        if (const Track *t = Library::instance().track(tid)) {
            if (!t->isRemote() && !t->path.isEmpty())
                tracks.append(*t);
        }
    }
    if (tracks.isEmpty()) {
        m_status->setText(tr("No local tracks to sync."));
        return;
    }

    const QString bundleId = m_targetApp->currentData().toString();
    DeviceManager::instance().startSync(m_deviceId, tracks, bundleId, m_mimportMode->isChecked(),
                                        m_transcode->isChecked(), m_pruneMissing->isChecked());
}

#include "Volumes.h"
#include "Alert.h"

#include "FileUtil.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStorageInfo>

#include <memory>
#include <unistd.h>
#include <QTimer>
#include <QHash>
#include <QUrl>

static QString tool(const char *name);

static const QStringList kColumns = {QStringLiteral("NAME"),    QStringLiteral("PATH"),   QStringLiteral("LABEL"),
                                     QStringLiteral("SIZE"),    QStringLiteral("FSTYPE"), QStringLiteral("MOUNTPOINT"),
                                     QStringLiteral("RM"),      QStringLiteral("HOTPLUG"), QStringLiteral("TYPE"),
                                     QStringLiteral("PARTTYPE"), QStringLiteral("PKNAME")};

static QStringList lsblkArgs()
{
    return {QStringLiteral("-J"), QStringLiteral("-l"), QStringLiteral("-b"), QStringLiteral("-o"), kColumns.join(QLatin1Char(','))};
}

static bool flag(const QJsonValue &v)
{
    return v.isBool() ? v.toBool() : (v.toString() == QLatin1String("1") || v.toInt() == 1);
}

static qint64 number(const QJsonValue &v)
{
    return v.isDouble() ? qint64(v.toDouble()) : v.toString().toLongLong();
}

static QString sizeName(qint64 bytes)
{
    QString s = FileUtil::sizeString(bytes);
    const int dot = s.indexOf(QLatin1Char('.'));
    const int space = s.indexOf(QLatin1Char(' '));
    if (dot > 0 && space > dot)
        s.remove(dot, space - dot);
    return QApplication::translate("Finder", "%1 Volume").arg(s);
}

static QString backingFile(const QString &loopDevice)
{
    const QString name = loopDevice.section(QLatin1Char('/'), -1);
    QFile f(QStringLiteral("/sys/block/%1/loop/backing_file").arg(name));
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    QString file = QString::fromLocal8Bit(f.readAll()).trimmed();
    if (file.endsWith(QLatin1String(" (deleted)")))
        file.chop(10);
    return file;
}

bool Volumes::isDiskImage(const QString &path)
{
    static const QStringList suffixes = {QStringLiteral(".iso"), QStringLiteral(".img"), QStringLiteral(".raw"),
                                         QStringLiteral(".dmg"), QStringLiteral(".toast"), QStringLiteral(".cdr")};
    for (const QString &s : suffixes)
        if (path.endsWith(s, Qt::CaseInsensitive))
            return QFileInfo(path).isFile();
    return false;
}

Volumes &Volumes::instance()
{
    static Volumes *v = new Volumes;
    return *v;
}

Volumes::Volumes()
{
    QProcess p;
    p.start(QStringLiteral("lsblk"), lsblkArgs());
    if (p.waitForFinished(3000))
        parse(p.readAllStandardOutput());
    if (!tool("gio").isEmpty()) {
        QProcess g;
        g.start(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-li")});
        if (g.waitForFinished(3000))
            parsePhones(g.readAllStandardOutput());
    }
    m_timer.setInterval(2500);
    connect(&m_timer, &QTimer::timeout, this, &Volumes::poll);
    m_timer.start();
}

static QString gvfsPathFor(const QString &uri)
{
    const QUrl url(uri);
    const QString scheme = url.scheme().toLower();
    const QString host = QUrl::fromPercentEncoding(url.host(QUrl::FullyEncoded).toUtf8()).toLower();
    const QString wanted = QUrl::fromPercentEncoding(uri.section(QStringLiteral("://"), 1).section(QLatin1Char('/'), 0, 0).toUtf8()).toLower();
    const QDir gvfs(QStringLiteral("/run/user/%1/gvfs").arg(getuid()));
    for (const QString &entry : gvfs.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!entry.startsWith(scheme + QLatin1Char(':')))
            continue;
        for (const QString &part : entry.section(QLatin1Char(':'), 1).split(QLatin1Char(','))) {
            if (!part.startsWith(QLatin1String("host=")))
                continue;
            const QString h = QUrl::fromPercentEncoding(part.mid(5).toUtf8()).toLower();
            if (h == host || h == wanted)
                return gvfs.filePath(entry);
        }
    }
    return QString();
}

void Volumes::parsePhones(const QByteArray &text)
{
    static const QRegularExpression head(QStringLiteral("^\\s*(Drive|Volume|Mount)\\(\\d+\\):\\s*(.*)$"));
    static const QStringList schemes = {QStringLiteral("mtp"), QStringLiteral("gphoto2"), QStringLiteral("afc")};
    QList<Volume> found;
    QHash<QString, int> byUri;
    auto add = [&](const QString &name, const QString &uri) {
        const QString scheme = QUrl(uri).scheme().toLower();
        if (!schemes.contains(scheme))
            return;
        QString key = uri;
        if (!key.endsWith(QLatin1Char('/')))
            key += QLatin1Char('/');
        if (byUri.contains(key)) {
            if (!name.isEmpty())
                found[byUri[key]].name = name;
            return;
        }
        Volume v;
        v.device = key;
        v.name = name.isEmpty() ? QUrl(uri).host() : name;
        v.removable = true;
        v.phone = true;
        byUri.insert(key, found.size());
        found << v;
    };
    QString kind, name;
    for (const QString &raw : QString::fromLocal8Bit(text).split(QLatin1Char('\n'))) {
        const QRegularExpressionMatch m = head.match(raw);
        if (m.hasMatch()) {
            kind = m.captured(1);
            name = m.captured(2).trimmed();
            if (kind == QLatin1String("Mount")) {
                const int arrow = name.lastIndexOf(QLatin1String(" -> "));
                if (arrow > 0) {
                    add(name.left(arrow), name.mid(arrow + 4).trimmed());
                    name = name.left(arrow);
                }
            }
            continue;
        }
        const QString line = raw.trimmed();
        if (kind == QLatin1String("Volume") && line.startsWith(QLatin1String("activation_root=")))
            add(name, line.mid(16));
        else if (line.startsWith(QLatin1String("default_location=")))
            add(name, line.mid(17));
    }
    for (Volume &v : found)
        v.mountPoint = gvfsPathFor(v.device);
    m_phones = found;
    parse(m_lastLsblk);
}

void Volumes::pollPhones()
{
    if (m_gio || tool("gio").isEmpty())
        return;
    m_gio = new QProcess(this);
    m_gio->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_gio, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int, QProcess::ExitStatus) {
        const QByteArray out = m_gio->readAll();
        m_gio->deleteLater();
        m_gio = nullptr;
        parsePhones(out);
    });
    m_gio->start(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-li")});
}

void Volumes::poll()
{
    pollPhones();
    if (m_proc)
        return;
    m_proc = new QProcess(this);
    connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this](int, QProcess::ExitStatus) {
        parse(m_proc->readAllStandardOutput());
        m_proc->deleteLater();
        m_proc = nullptr;
    });
    connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
        if (m_proc && m_proc->state() == QProcess::NotRunning) {
            m_proc->deleteLater();
            m_proc = nullptr;
        }
    });
    m_proc->start(QStringLiteral("lsblk"), lsblkArgs());
}

void Volumes::parse(const QByteArray &json)
{
    const QJsonArray devices = QJsonDocument::fromJson(json).object().value(QStringLiteral("blockdevices")).toArray();
    if (devices.isEmpty() && !json.isEmpty())
        return;
    m_lastLsblk = json;

    static const QStringList systemMounts = {QStringLiteral("/"),    QStringLiteral("/boot"), QStringLiteral("/boot/efi"),
                                             QStringLiteral("/efi"), QStringLiteral("/home"), QStringLiteral("/var"),
                                             QStringLiteral("/usr"), QStringLiteral("/opt"),  QStringLiteral("/srv"),
                                             QStringLiteral("/tmp"), QStringLiteral("/nix"),  QStringLiteral("/recovery"),
                                             QStringLiteral("[SWAP]")};
    static const QStringList hiddenTypes = {
        QStringLiteral("c12a7328-f81f-11d2-ba4b-00a0c93ec93b"), QStringLiteral("21686148-6449-6e6f-744e-656564454649"),
        QStringLiteral("e3c9e316-0b5c-4db8-817d-f92df00215ae"), QStringLiteral("de94bba4-06d1-4d40-a16a-bfd50179d6ac"),
        QStringLiteral("0xef"), QStringLiteral("0x27")};
    static const QStringList notFiles = {QStringLiteral("swap"),          QStringLiteral("crypto_LUKS"),
                                         QStringLiteral("LVM2_member"),   QStringLiteral("linux_raid_member"),
                                         QStringLiteral("zfs_member"),    QStringLiteral("bcache"),
                                         QStringLiteral("BitLocker")};

    QList<Volume> list;
    for (const QJsonValue &v : devices) {
        const QJsonObject d = v.toObject();
        const QString type = d.value(QStringLiteral("type")).toString();
        const QString fs = d.value(QStringLiteral("fstype")).toString();
        const QString mount = d.value(QStringLiteral("mountpoint")).toString();
        const QString parent = d.value(QStringLiteral("pkname")).toString();
        if (fs.isEmpty() || notFiles.contains(fs) || systemMounts.contains(mount))
            continue;
        const QString path = d.value(QStringLiteral("path")).toString();
        const QString loop = type == QLatin1String("loop") ? path
                             : parent.startsWith(QLatin1String("loop")) ? QStringLiteral("/dev/") + parent
                                                                        : QString();
        const QString image = loop.isEmpty() ? QString() : backingFile(loop);
        if (!loop.isEmpty() && !isDiskImage(image))
            continue;
        if (image.isEmpty() && type != QLatin1String("part") && type != QLatin1String("disk") && type != QLatin1String("rom") &&
            type != QLatin1String("crypt") && type != QLatin1String("lvm"))
            continue;
        if (mount.startsWith(QLatin1String("/snap/")) || mount.startsWith(QLatin1String("/var/lib/")))
            continue;
        Volume vol;
        vol.device = d.value(QStringLiteral("path")).toString();
        if (vol.device.isEmpty())
            vol.device = QStringLiteral("/dev/") + d.value(QStringLiteral("name")).toString();
        vol.disk = parent.isEmpty() ? vol.device : QStringLiteral("/dev/") + parent;
        vol.image = image;
        if (!image.isEmpty())
            vol.disk = loop;
        vol.removable = flag(d.value(QStringLiteral("rm"))) || flag(d.value(QStringLiteral("hotplug"))) || !image.isEmpty();
        vol.optical = type == QLatin1String("rom");
        const QString partType = d.value(QStringLiteral("parttype")).toString().toLower();
        if (!vol.removable && hiddenTypes.contains(partType) && mount.isEmpty())
            continue;
        vol.mountPoint = mount;
        vol.fsType = fs;
        vol.size = number(d.value(QStringLiteral("size")));
        const QString label = d.value(QStringLiteral("label")).toString();
        vol.name = !label.isEmpty() ? label
                   : !image.isEmpty() ? QFileInfo(image).completeBaseName()
                   : !mount.isEmpty() && mount.startsWith(QLatin1String("/run/media/"))
                       ? mount.section(QLatin1Char('/'), -1)
                       : sizeName(vol.size);
        list << vol;
    }

    for (const QStorageInfo &si : QStorageInfo::mountedVolumes()) {
        const QString root = si.rootPath();
        if (!si.isValid() || !si.isReady() ||
            !(root.startsWith(QLatin1String("/media/")) || root.startsWith(QLatin1String("/run/media/")) ||
              root.startsWith(QLatin1String("/mnt/"))))
            continue;
        bool known = false;
        for (const Volume &v : list)
            known = known || v.mountPoint == root;
        if (known)
            continue;
        Volume vol;
        vol.mountPoint = root;
        vol.fsType = QString::fromLatin1(si.fileSystemType());
        vol.size = si.bytesTotal();
        vol.name = si.displayName() != root && !si.displayName().isEmpty() ? si.displayName() : root.section(QLatin1Char('/'), -1);
        list << vol;
    }

    for (const Volume &phone : m_phones) {
        for (int i = list.size() - 1; i >= 0; --i)
            if (!phone.mountPoint.isEmpty() && list[i].mountPoint == phone.mountPoint)
                list.removeAt(i);
        list << phone;
    }

    QString sig;
    for (const Volume &v : list)
        sig += v.device + QLatin1Char('|') + v.name + QLatin1Char('|') + v.mountPoint + QLatin1Char('\n');
    if (sig == m_signature)
        return;
    m_signature = sig;
    m_list = list;
    emit changed();
}

const Volume *Volumes::find(const QString &device) const
{
    if (device.isEmpty())
        return nullptr;
    for (const Volume &v : m_list)
        if (v.device == device)
            return &v;
    return nullptr;
}

static QString tool(const char *name)
{
    return QStandardPaths::findExecutable(QString::fromLatin1(name));
}

void Volumes::mount(const QString &device, QWidget *parent, std::function<void(const QString &)> done)
{
    const Volume *v = find(device);
    if (v && !v->mountPoint.isEmpty()) {
        done(v->mountPoint);
        return;
    }
    if (v && v->phone) {
        QPointer<QWidget> owner(parent);
        const QString uri = v->device, name = v->name;
        auto *p = new QProcess(this);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p, uri, name, owner, done](int code, QProcess::ExitStatus) {
            const QString out = QString::fromLocal8Bit(p->readAll()).trimmed();
            p->deleteLater();
            auto tries = std::make_shared<int>(0);
            auto wait = std::make_shared<std::function<void()>>();
            *wait = [this, uri, name, owner, done, out, code, tries, wait]() {
                const QString where = gvfsPathFor(uri);
                if (where.isEmpty() && ++*tries < 40) {
                    QTimer::singleShot(250, this, [wait] { (*wait)(); });
                    return;
                }
                QTimer::singleShot(0, this, [wait] { *wait = nullptr; });
                if (where.isEmpty()) {
                    if (owner)
                        Alerts::warning(owner, QApplication::translate("Finder", "“%1” couldn’t be opened.").arg(name),
                                        code != 0 && !out.isEmpty()
                                            ? out
                                            : QApplication::translate("Finder", "On the device, choose “File transfer” for USB "
                                                                                "and allow access, then try again."));
                    done(QString());
                    return;
                }
                poll();
                done(where);
            };
            (*wait)();
        });
        p->start(QStringLiteral("gio"), {QStringLiteral("mount"), uri});
        return;
    }
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    QPointer<QWidget> owner(parent);
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, p, device, owner, done](int code, QProcess::ExitStatus) {
                const QString out = QString::fromLocal8Bit(p->readAll()).trimmed();
                p->deleteLater();
                QProcess q;
                q.start(QStringLiteral("lsblk"), {QStringLiteral("-n"), QStringLiteral("-o"), QStringLiteral("MOUNTPOINT"), device});
                q.waitForFinished(3000);
                const QString where = QString::fromLocal8Bit(q.readAllStandardOutput()).trimmed().section(QLatin1Char('\n'), 0, 0);
                if (where.isEmpty()) {
                    if (owner)
                        Alerts::warning(owner, QApplication::translate("Finder", "The disk couldn’t be opened.\n\n%1")
                                                 .arg(code == 0 ? QString() : out));
                    done(QString());
                    return;
                }
                poll();
                done(where);
            });
    if (!tool("udisksctl").isEmpty())
        p->start(QStringLiteral("udisksctl"), {QStringLiteral("mount"), QStringLiteral("-b"), device});
    else
        p->start(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-d"), device});
}

void Volumes::eject(const QString &device, QWidget *parent)
{
    const Volume *v = find(device);
    if (!v)
        return;
    const Volume vol = *v;
    if (vol.phone) {
        auto *p = new QProcess(this);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this, [this, p](int, QProcess::ExitStatus) {
            p->deleteLater();
            poll();
        });
        p->start(QStringLiteral("gio"), {QStringLiteral("mount"), QStringLiteral("-u"), vol.device});
        Q_UNUSED(parent);
        return;
    }
    const bool udisks = !tool("udisksctl").isEmpty();
    QList<Volume> targets;
    for (const Volume &o : m_list)
        if (o.device == vol.device || (vol.removable && o.disk == vol.disk))
            targets << o;
    auto *chain = new QObject(this);
    auto steps = std::make_shared<QList<QStringList>>();
    for (const Volume &t : targets) {
        if (t.mountPoint.isEmpty())
            continue;
        if (udisks)
            steps->append({QStringLiteral("udisksctl"), QStringLiteral("unmount"), QStringLiteral("-b"), t.device});
        else
            steps->append({QStringLiteral("gio"), QStringLiteral("mount"), QStringLiteral("-u"), t.mountPoint});
    }
    if (udisks && !vol.image.isEmpty())
        steps->append({QStringLiteral("udisksctl"), QStringLiteral("loop-delete"), QStringLiteral("-b"), vol.disk});
    else if (udisks && (vol.removable || vol.optical))
        steps->append({QStringLiteral("udisksctl"), QStringLiteral("power-off"), QStringLiteral("-b"), vol.disk});
    QPointer<QWidget> owner(parent);
    auto run = std::make_shared<std::function<void()>>();
    *run = [this, steps, run, owner, chain, vol]() {
        if (steps->isEmpty()) {
            chain->deleteLater();
            poll();
            QTimer::singleShot(0, [run] { *run = nullptr; });
            return;
        }
        const QStringList cmd = steps->takeFirst();
        auto *p = new QProcess(chain);
        p->setProcessChannelMode(QProcess::MergedChannels);
        connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), chain,
                [p, run, owner, steps, chain, vol, cmd](int code, QProcess::ExitStatus) {
                    const QString out = QString::fromLocal8Bit(p->readAll()).trimmed();
                    p->deleteLater();
                    if (code != 0 && !cmd.contains(QStringLiteral("power-off")) && !cmd.contains(QStringLiteral("loop-delete"))) {
                        if (owner)
                            Alerts::warning(owner, QApplication::translate("Finder", "“%1” wasn’t ejected because one or more "
                                                                                   "programs may be using it.\n\n%2")
                                                     .arg(vol.name, out));
                        steps->clear();
                    }
                    (*run)();
                });
        p->start(cmd.first(), cmd.mid(1));
    };
    (*run)();
}

static QList<QPair<QString, QString>> imageFilesystems(const QString &loop)
{
    QProcess q;
    q.start(QStringLiteral("lsblk"), {QStringLiteral("-J"), QStringLiteral("-l"), QStringLiteral("-o"),
                                      QStringLiteral("PATH,FSTYPE,MOUNTPOINT"), loop});
    q.waitForFinished(3000);
    QList<QPair<QString, QString>> out;
    const QJsonArray devices = QJsonDocument::fromJson(q.readAllStandardOutput()).object().value(QStringLiteral("blockdevices")).toArray();
    for (const QJsonValue &v : devices) {
        const QJsonObject d = v.toObject();
        if (!d.value(QStringLiteral("fstype")).toString().isEmpty())
            out.append({d.value(QStringLiteral("path")).toString(), d.value(QStringLiteral("mountpoint")).toString()});
    }
    return out;
}

void Volumes::openImage(const QString &file, QWidget *parent, std::function<void(const QString &)> done)
{
    const QString image = QFileInfo(file).canonicalFilePath();
    QPointer<QWidget> owner(parent);
    auto fail = [owner, done](const QString &why) {
        if (owner)
            Alerts::warning(owner, why);
        done(QString());
    };

    for (const Volume &v : m_list) {
        if (v.image != image)
            continue;
        if (!v.mountPoint.isEmpty())
            return done(v.mountPoint);
        return mount(v.device, parent, done);
    }
    if (tool("udisksctl").isEmpty())
        return fail(QApplication::translate("Finder", "“%1” can’t be opened: install udisks2 to open disk images.")
                        .arg(QFileInfo(file).fileName()));

    QStringList args = {QStringLiteral("loop-setup"), QStringLiteral("-f"), image};
    if (image.endsWith(QLatin1String(".iso"), Qt::CaseInsensitive) || !QFileInfo(image).isWritable())
        args.insert(1, QStringLiteral("-r"));
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    const QString name = QFileInfo(file).fileName();
    connect(p, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, p, owner, done, fail, name](int code, QProcess::ExitStatus) {
                const QString out = QString::fromLocal8Bit(p->readAll()).trimmed();
                p->deleteLater();
                const QString loop = QRegularExpression(QStringLiteral("/dev/loop\\d+")).match(out).captured(0);
                if (code != 0 || loop.isEmpty())
                    return fail(QApplication::translate("Finder", "“%1” couldn’t be opened.\n\n%2").arg(name, out));
                auto tries = std::make_shared<int>(0);
                auto step = std::make_shared<std::function<void()>>();
                *step = [this, loop, tries, step, owner, done, fail, name]() {
                    const QList<QPair<QString, QString>> fss = imageFilesystems(loop);
                    if (fss.isEmpty() && ++*tries < 12) {
                        QTimer::singleShot(250, this, [step] { (*step)(); });
                        return;
                    }
                    QTimer::singleShot(0, this, [step] { *step = nullptr; });
                    if (fss.isEmpty()) {
                        QProcess::startDetached(QStringLiteral("udisksctl"),
                                                {QStringLiteral("loop-delete"), QStringLiteral("-b"), loop});
                        return fail(QApplication::translate("Finder", "“%1” has no disk on it that can be opened.").arg(name));
                    }
                    for (int k = 1; k < fss.size(); ++k)
                        if (fss[k].second.isEmpty())
                            QProcess::startDetached(QStringLiteral("udisksctl"),
                                                    {QStringLiteral("mount"), QStringLiteral("-b"), fss[k].first});
                    if (!fss.first().second.isEmpty()) {
                        poll();
                        return done(fss.first().second);
                    }
                    mount(fss.first().first, owner, done);
                };
                (*step)();
            });
    p->start(QStringLiteral("udisksctl"), args);
}

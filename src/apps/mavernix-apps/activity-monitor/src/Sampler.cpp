#include "Sampler.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QSettings>
#include <QStorageInfo>
#include <QTextStream>

#include <pwd.h>
#include <sys/utsname.h>
#include <unistd.h>

Sampler::Sampler(QObject *parent)
    : QObject(parent)
{
    m_hz = sysconf(_SC_CLK_TCK);
    m_page = sysconf(_SC_PAGESIZE);
    m_sys.cpus = int(qMax(1L, sysconf(_SC_NPROCESSORS_ONLN)));
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

static QVector<qint64> numbers(const QByteArray &line, int skip)
{
    QVector<qint64> v;
    const QList<QByteArray> parts = line.simplified().split(' ');
    for (int i = skip; i < parts.size(); ++i)
        v << parts[i].toLongLong();
    return v;
}

void Sampler::sample()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const double secs = m_lastWall ? qMax(0.05, (now - m_lastWall) / 1000.0) : 0;
    sampleCpu();
    sampleMemory();
    sampleDisk(secs);
    sampleNetwork(secs);
    sampleProcesses(secs);
    m_lastWall = now;
    emit sampled();
}

void Sampler::sampleCpu()
{
    const QList<QByteArray> lines = readAll(QStringLiteral("/proc/stat")).split('\n');
    QVector<QVector<qint64>> per;
    QVector<qint64> total;
    for (const QByteArray &l : lines) {
        if (l.startsWith("cpu ")) {
            total = numbers(l, 1);
        } else if (l.startsWith("cpu")) {
            per << numbers(l, 1);
        } else if (l.startsWith("procs_running")) {
        }
    }
    auto split = [](const QVector<qint64> &now, const QVector<qint64> &before, double *user, double *sys, double *nice, double *idle) {
        if (now.size() < 8 || before.size() < 8) {
            *user = *sys = *nice = 0;
            *idle = 100;
            return;
        }
        auto d = [&](int i) { return double(now[i] - before[i]); };
        const double u = d(0), n = d(1), s = d(2) + d(5) + d(6) + d(7), id = d(3) + d(4);
        const double all = qMax(1.0, u + n + s + id);
        *user = 100 * u / all;
        *nice = 100 * n / all;
        *sys = 100 * s / all;
        *idle = 100 * id / all;
    };
    double n2;
    split(total, m_lastCpu, &m_sys.user, &m_sys.system, &m_sys.nice, &m_sys.idle);
    m_sys.perCpuUser.resize(per.size());
    m_sys.perCpuSystem.resize(per.size());
    for (int i = 0; i < per.size(); ++i) {
        double idle;
        split(per[i], m_lastPerCpu.value(i), &m_sys.perCpuUser[i], &m_sys.perCpuSystem[i], &n2, &idle);
        m_sys.perCpuUser[i] += n2;
    }
    m_lastCpu = total;
    m_lastPerCpu = per;
    qint64 t = 0;
    for (qint64 x : total)
        t += x;
    m_lastTotalTicks = t;
    m_sys.cpus = qMax(1, int(per.size()));
}

void Sampler::sampleMemory()
{
    QHash<QByteArray, qint64> m;
    for (const QByteArray &l : readAll(QStringLiteral("/proc/meminfo")).split('\n')) {
        const int c = l.indexOf(':');
        if (c > 0)
            m.insert(l.left(c), l.mid(c + 1).simplified().split(' ').value(0).toLongLong() * 1024);
    }
    m_sys.memTotal = m.value("MemTotal");
    m_sys.memFree = m.value("MemFree");
    m_sys.memAvailable = m.contains("MemAvailable") ? m.value("MemAvailable") : m_sys.memFree;
    m_sys.active = m.value("Active");
    m_sys.inactive = m.value("Inactive");
    m_sys.buffers = m.value("Buffers");
    m_sys.appMem = m.contains("AnonPages") ? m.value("AnonPages") : m_sys.active;
    m_sys.fileCache = qMax<qint64>(0, m.value("Cached") - m.value("Shmem")) + m.value("SReclaimable");
    m_sys.cached = m.value("Cached") + m_sys.buffers;
    m_sys.wired = m.value("SUnreclaim") + m.value("KernelStack") + m.value("PageTables") + m.value("Unevictable");
    m_sys.used = qMax<qint64>(0, m_sys.memTotal - m_sys.memAvailable);
    m_sys.swapTotal = m.value("SwapTotal");
    m_sys.swapUsed = m_sys.swapTotal - m.value("SwapFree");
    for (const QByteArray &l : readAll(QStringLiteral("/proc/vmstat")).split('\n')) {
        const QList<QByteArray> p = l.split(' ');
        if (p.size() != 2)
            continue;
        if (p[0] == "pgpgin")
            m_sys.pageIns = p[1].toLongLong();
        else if (p[0] == "pgpgout")
            m_sys.pageOuts = p[1].toLongLong();
        else if (p[0] == "pswpin")
            m_sys.swapIns = p[1].toLongLong();
        else if (p[0] == "pswpout")
            m_sys.swapOuts = p[1].toLongLong();
    }
}

void Sampler::sampleDisk(double secs)
{
    qint64 r = 0, w = 0, rs = 0, ws = 0;
    for (const QByteArray &l : readAll(QStringLiteral("/proc/diskstats")).split('\n')) {
        const QList<QByteArray> p = l.simplified().split(' ');
        if (p.size() < 10)
            continue;
        const QByteArray dev = p[2];
        if (dev.startsWith("loop") || dev.startsWith("ram") || dev.startsWith("zram") || dev.startsWith("dm-"))
            continue;
        if (!QFileInfo::exists(QStringLiteral("/sys/block/") + QString::fromLatin1(dev)))
            continue;
        r += p[3].toLongLong();
        rs += p[5].toLongLong();
        w += p[7].toLongLong();
        ws += p[9].toLongLong();
    }
    m_sys.readsIn = r;
    m_sys.writesOut = w;
    m_sys.dataRead = rs * 512;
    m_sys.dataWritten = ws * 512;
    if (m_lastDisk[0] >= 0 && secs > 0) {
        m_sys.readsPerSec = (r - m_lastDisk[0]) / secs;
        m_sys.writesPerSec = (w - m_lastDisk[1]) / secs;
        m_sys.readBytesPerSec = (rs - m_lastDisk[2]) * 512 / secs;
        m_sys.writeBytesPerSec = (ws - m_lastDisk[3]) * 512 / secs;
    }
    m_lastDisk[0] = r;
    m_lastDisk[1] = w;
    m_lastDisk[2] = rs;
    m_lastDisk[3] = ws;
}

void Sampler::sampleNetwork(double secs)
{
    qint64 pi = 0, po = 0, bi = 0, bo = 0;
    const QList<QByteArray> lines = readAll(QStringLiteral("/proc/net/dev")).split('\n');
    for (int i = 2; i < lines.size(); ++i) {
        const int c = lines[i].indexOf(':');
        if (c < 0)
            continue;
        const QByteArray name = lines[i].left(c).trimmed();
        if (name == "lo")
            continue;
        const QVector<qint64> v = numbers(lines[i].mid(c + 1), 0);
        if (v.size() < 10)
            continue;
        bi += v[0];
        pi += v[1];
        bo += v[8];
        po += v[9];
    }
    m_sys.packetsIn = pi;
    m_sys.packetsOut = po;
    m_sys.dataReceived = bi;
    m_sys.dataSent = bo;
    if (m_lastNet[0] >= 0 && secs > 0) {
        m_sys.packetsInPerSec = (pi - m_lastNet[0]) / secs;
        m_sys.packetsOutPerSec = (po - m_lastNet[1]) / secs;
        m_sys.bytesInPerSec = (bi - m_lastNet[2]) / secs;
        m_sys.bytesOutPerSec = (bo - m_lastNet[3]) / secs;
    }
    m_lastNet[0] = pi;
    m_lastNet[1] = po;
    m_lastNet[2] = bi;
    m_lastNet[3] = bo;
}

static QString kindFor(const QString &exe)
{
    static QString machine;
    if (machine.isEmpty()) {
        struct utsname u;
        uname(&u);
        const QString m = QString::fromLatin1(u.machine);
        machine = m.startsWith(QLatin1String("x86")) || m.startsWith(QLatin1Char('i')) ? QStringLiteral("Intel")
                  : m.startsWith(QLatin1String("aarch")) || m.startsWith(QLatin1String("arm")) ? QStringLiteral("ARM")
                                                                                                : m;
    }
    QFile f(exe);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    const QByteArray h = f.read(5);
    if (h.size() < 5 || !h.startsWith("\x7f" "ELF"))
        return QString();
    return h[4] == 2 ? machine + QStringLiteral(" (64 bit)") : machine;
}

void Sampler::sampleProcesses(double secs)
{
    QHash<int, ProcInfo> next;
    int threads = 0;
    const uint me = getuid();
    for (const QString &d : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false;
        const int pid = d.toInt(&ok);
        if (!ok)
            continue;
        const QString base = QStringLiteral("/proc/") + d;
        const QByteArray stat = readAll(base + QStringLiteral("/stat"));
        const int open = stat.indexOf('('), close = stat.lastIndexOf(')');
        if (open < 0 || close < 0)
            continue;
        ProcInfo p = m_procs.value(pid);
        const bool known = p.pid == pid;
        p.pid = pid;
        if (!known)
            p.name = QString::fromLocal8Bit(stat.mid(open + 1, close - open - 1));
        const QList<QByteArray> f = stat.mid(close + 2).split(' ');
        if (f.size() < 22)
            continue;
        p.state = f[0].isEmpty() ? 'S' : f[0][0];
        p.ppid = f[1].toInt();
        const qint64 ticks = f[11].toLongLong() + f[12].toLongLong();
        p.nice = f[16].toInt();
        p.threads = f[17].toInt();
        p.startTicks = f[19].toLongLong();
        p.vsize = f[20].toLongLong();
        p.rss = f[21].toLongLong() * m_page;
        if (known && secs > 0)
            p.cpu = qMax(0.0, (ticks - p.cpuTicks) * 100.0 / (m_hz * secs));
        else
            p.cpu = 0;
        p.cpuTicks = ticks;
        if (!known) {
            p.uid = QFileInfo(base).ownerId();
            p.user = m_users.value(p.uid);
            if (p.user.isEmpty()) {
                if (struct passwd *pw = getpwuid(p.uid))
                    p.user = QString::fromLocal8Bit(pw->pw_name);
                else
                    p.user = QString::number(p.uid);
                m_users.insert(p.uid, p.user);
            }
            QByteArray cmd = readAll(base + QStringLiteral("/cmdline"));
            cmd.replace('\0', ' ');
            p.command = QString::fromLocal8Bit(cmd).trimmed();
            p.exe = QFile::symLinkTarget(base + QStringLiteral("/exe"));
            if (p.name.size() == 15 && !p.command.isEmpty()) {
                const QString first = QFileInfo(p.command.section(QLatin1Char(' '), 0, 0)).fileName();
                if (first.startsWith(p.name))
                    p.name = first;
            }
            p.kernel = p.command.isEmpty() && (p.ppid == 2 || pid == 2);
            p.kind = p.exe.isEmpty() ? QString() : kindFor(base + QStringLiteral("/exe"));
            p.windowed = false;
            if (p.uid == me) {
                const QByteArray env = readAll(base + QStringLiteral("/environ"));
                p.windowed = !p.command.isEmpty() && (env.contains("DESKTOP_STARTUP_ID=") || env.contains("GIO_LAUNCHED_DESKTOP_FILE="));
            }
        }
        const QByteArray statm = readAll(base + QStringLiteral("/statm"));
        const QList<QByteArray> sm = statm.split(' ');
        if (sm.size() > 2) {
            p.shared = sm[2].toLongLong() * m_page;
            p.priv = qMax<qint64>(0, p.rss - p.shared);
        }
        for (const QByteArray &l : readAll(base + QStringLiteral("/io")).split('\n')) {
            if (l.startsWith("read_bytes:"))
                p.readBytes = l.mid(11).trimmed().toLongLong();
            else if (l.startsWith("write_bytes:"))
                p.writeBytes = l.mid(12).trimmed().toLongLong();
        }
        threads += p.threads;
        next.insert(pid, p);
    }
    m_procs = next;
    m_sys.processes = int(m_procs.size());
    m_sys.threads = threads;
}

QList<DiskInfo> Sampler::disks()
{
    QList<DiskInfo> out;
    for (const QStorageInfo &s : QStorageInfo::mountedVolumes()) {
        if (!s.isValid() || !s.isReady() || s.bytesTotal() <= 0)
            continue;
        const QString dev = QString::fromLocal8Bit(s.device());
        if (!dev.startsWith(QLatin1Char('/')) || dev.startsWith(QLatin1String("/dev/loop")))
            continue;
        DiskInfo d;
        d.device = dev;
        d.mountPoint = s.rootPath();
        d.name = s.rootPath() == QLatin1String("/") ? QStringLiteral("Macintosh HD") : (s.displayName().isEmpty() ? dev : s.displayName());
        d.fsType = QString::fromLatin1(s.fileSystemType());
        d.total = s.bytesTotal();
        d.free = s.bytesAvailable();
        bool dup = false;
        for (const DiskInfo &o : out)
            if (o.device == d.device)
                dup = true;
        if (!dup)
            out << d;
    }
    return out;
}

QIcon Sampler::iconFor(const ProcInfo &p)
{
    static QHash<QString, QString> byExec;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        QStringList dirs{QDir::homePath() + QStringLiteral("/.local/share/applications"), QStringLiteral("/usr/local/share/applications"),
                         QStringLiteral("/usr/share/applications"), QStringLiteral("/var/lib/flatpak/exports/share/applications")};
        for (const QString &d : dirs) {
            QDirIterator it(d, {QStringLiteral("*.desktop")}, QDir::Files);
            while (it.hasNext()) {
                const QString path = it.next();
                QSettings s(path, QSettings::IniFormat);
                s.beginGroup(QStringLiteral("Desktop Entry"));
                const QString exec = s.value(QStringLiteral("Exec")).toString().section(QLatin1Char(' '), 0, 0);
                const QString icon = s.value(QStringLiteral("Icon")).toString();
                if (exec.isEmpty() || icon.isEmpty())
                    continue;
                const QString key = QFileInfo(exec).fileName();
                if (!byExec.contains(key))
                    byExec.insert(key, icon);
            }
        }
    }
    static QHash<QString, QIcon> cache;
    QString iconName = byExec.value(p.name);
    if (iconName.isEmpty() && !p.exe.isEmpty())
        iconName = byExec.value(QFileInfo(p.exe).fileName());
    if (iconName.isEmpty())
        return QIcon();
    auto it = cache.find(iconName);
    if (it != cache.end())
        return *it;
    QIcon icon = QFileInfo(iconName).isAbsolute() ? QIcon(iconName) : QIcon::fromTheme(iconName);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    cache.insert(iconName, icon);
    return icon;
}

QString Sampler::formatBytes(qint64 b, int decimals)
{
    const double v = double(b);
    if (v < 1024)
        return QStringLiteral("%1 bytes").arg(b);
    if (v < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(v / 1024, 0, 'f', v < 10 * 1024 ? decimals : 0);
    if (v < 1024.0 * 1024 * 1024)
        return QStringLiteral("%1 MB").arg(v / (1024 * 1024), 0, 'f', decimals);
    if (v < 1024.0 * 1024 * 1024 * 1024)
        return QStringLiteral("%1 GB").arg(v / (1024.0 * 1024 * 1024), 0, 'f', 2);
    return QStringLiteral("%1 TB").arg(v / (1024.0 * 1024 * 1024 * 1024), 0, 'f', 2);
}

QStringList Sampler::openFiles(int pid)
{
    QStringList out;
    QDir d(QStringLiteral("/proc/%1/fd").arg(pid));
    for (const QString &fd : d.entryList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::System)) {
        const QString t = QFile::symLinkTarget(d.filePath(fd));
        if (!t.isEmpty())
            out << t;
    }
    out.removeDuplicates();
    out.sort();
    return out;
}

QString Sampler::mapsSummary(int pid)
{
    QStringList libs;
    for (const QByteArray &l : readAll(QStringLiteral("/proc/%1/maps").arg(pid)).split('\n')) {
        const int slash = l.indexOf('/');
        if (slash > 0)
            libs << QString::fromLocal8Bit(l.mid(slash));
    }
    libs.removeDuplicates();
    return libs.join(QLatin1Char('\n'));
}

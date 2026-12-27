#pragma once

#include <QHash>
#include <QIcon>
#include <QList>
#include <QObject>
#include <QString>
#include <QVector>

struct ProcInfo {
    int pid = 0;
    int ppid = 0;
    uint uid = 0;
    QString name;
    QString user;
    QString command;
    QString exe;
    char state = 'S';
    double cpu = 0;
    int threads = 0;
    qint64 rss = 0;
    qint64 vsize = 0;
    qint64 shared = 0;
    qint64 priv = 0;
    QString kind;
    qint64 cpuTicks = 0;
    qint64 startTicks = 0;
    int nice = 0;
    qint64 readBytes = 0, writeBytes = 0;
    bool windowed = false;
    bool kernel = false;
};

struct SystemSample {
    double user = 0, system = 0, nice = 0, idle = 100;
    int processes = 0, threads = 0;
    int cpus = 1;
    QVector<double> perCpuUser, perCpuSystem;
    qint64 memTotal = 0, memFree = 0, memAvailable = 0, wired = 0, active = 0, inactive = 0, used = 0, cached = 0;
    qint64 appMem = 0, fileCache = 0, buffers = 0;
    qint64 swapTotal = 0, swapUsed = 0;
    qint64 pageIns = 0, pageOuts = 0, swapIns = 0, swapOuts = 0;
    qint64 readsIn = 0, writesOut = 0, dataRead = 0, dataWritten = 0;
    double readsPerSec = 0, writesPerSec = 0, readBytesPerSec = 0, writeBytesPerSec = 0;
    qint64 packetsIn = 0, packetsOut = 0, dataReceived = 0, dataSent = 0;
    double packetsInPerSec = 0, packetsOutPerSec = 0, bytesInPerSec = 0, bytesOutPerSec = 0;
};

struct DiskInfo {
    QString device, mountPoint, name, fsType;
    qint64 total = 0, free = 0;
};

class Sampler : public QObject {
    Q_OBJECT
public:
    explicit Sampler(QObject *parent = nullptr);

    void sample();
    const QHash<int, ProcInfo> &processes() const { return m_procs; }
    const SystemSample &system() const { return m_sys; }
    static QList<DiskInfo> disks();
    static QIcon iconFor(const ProcInfo &p);
    static QString formatBytes(qint64 bytes, int decimals = 1);
    static QStringList openFiles(int pid);
    static QString mapsSummary(int pid);

signals:
    void sampled();

private:
    void sampleCpu();
    void sampleMemory();
    void sampleDisk(double secs);
    void sampleNetwork(double secs);
    void sampleProcesses(double secs);

    QHash<int, ProcInfo> m_procs;
    SystemSample m_sys;
    QVector<qint64> m_lastCpu;
    QVector<QVector<qint64>> m_lastPerCpu;
    qint64 m_lastTotalTicks = 0;
    qint64 m_lastWall = 0;
    qint64 m_lastDisk[4] = {-1, 0, 0, 0};
    qint64 m_lastNet[4] = {-1, 0, 0, 0};
    QHash<uint, QString> m_users;
    long m_hz = 100;
    long m_page = 4096;
};

#include "FileOps.h"

#include "Alert.h"
#include "Convert.h"
#include "CopyProgress.h"
#include "FileUtil.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLineEdit>
#include <QMimeData>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QProcess>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>

#include <sys/stat.h>

FileJob::FileJob(bool move, const QVector<Item> &items, QObject *parent)
    : QThread(parent)
    , m_move(move)
    , m_items(items)
{
}

QStringList FileJob::destinations() const
{
    QStringList out;
    for (const Item &i : m_items)
        out << i.dest;
    return out;
}

FileJob::Snapshot FileJob::snapshot() const
{
    Snapshot s;
    s.bytesDone = m_bytesDone.loadRelaxed();
    s.bytesTotal = m_bytesTotal.loadRelaxed();
    s.filesDone = m_filesDone.loadRelaxed();
    s.filesTotal = m_filesTotal.loadRelaxed();
    s.itemsDone = m_itemsDone.loadRelaxed();
    s.preparing = m_preparing.loadRelaxed() != 0;
    QMutexLocker lock(&m_mutex);
    s.currentFile = m_current;
    return s;
}

void FileJob::setCurrent(const QString &path)
{
    QMutexLocker lock(&m_mutex);
    m_current = path;
}

void FileJob::count(const QString &path, bool bytes)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) {
        QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
        while (it.hasNext() && !cancelled()) {
            it.next();
            const QFileInfo child = it.fileInfo();
            if (child.isDir() && !child.isSymLink())
                continue;
            m_filesTotal.fetchAndAddRelaxed(1);
            if (bytes && !child.isSymLink())
                m_bytesTotal.fetchAndAddRelaxed(child.size());
        }
        return;
    }
    m_filesTotal.fetchAndAddRelaxed(1);
    if (bytes && !fi.isSymLink())
        m_bytesTotal.fetchAndAddRelaxed(fi.size());
}

bool FileJob::copyFile(const QString &src, const QString &dest)
{
    setCurrent(src);
    const QFileInfo fi(src);
    if (QFileInfo::exists(dest))
        return false;
    QFile in(src), out(dest);
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly))
        return false;
    QByteArray buf(1 << 20, Qt::Uninitialized);
    bool ok = true;
    while (true) {
        if (cancelled()) {
            ok = false;
            break;
        }
        const qint64 n = in.read(buf.data(), buf.size());
        if (n < 0) {
            ok = false;
            break;
        }
        if (n == 0)
            break;
        if (out.write(buf.constData(), n) != n) {
            ok = false;
            break;
        }
        m_bytesDone.fetchAndAddRelaxed(n);
    }
    out.close();
    if (!ok) {
        QFile::remove(dest);
        return false;
    }
    QFile::setPermissions(dest, fi.permissions());
    if (out.open(QIODevice::ReadWrite))
        out.setFileTime(fi.lastModified(), QFileDevice::FileModificationTime);
    m_filesDone.fetchAndAddRelaxed(1);
    return true;
}

static bool makeWay(const QString &dest)
{
    const QFileInfo there(dest);
    if (!there.exists() && !there.isSymLink())
        return true;
    if (QFile::moveToTrash(dest))
        return true;
    const QString dir = there.absolutePath();
    return QDir().rename(dest, QDir(dir).filePath(FileUtil::uniqueName(dir, there.fileName(), false)));
}

bool FileJob::copyTree(const QString &src, const QString &dest, bool merge)
{
    if (cancelled())
        return false;
    const QFileInfo fi(src);
    const QFileInfo there(dest);
    if (fi.isSymLink()) {
        m_filesDone.fetchAndAddRelaxed(1);
        if (merge && !makeWay(dest))
            return false;
        return QFile::link(fi.symLinkTarget(), dest);
    }
    if (fi.isDir()) {
        if (merge && (there.exists() || there.isSymLink()) && !(there.isDir() && !there.isSymLink()) && !makeWay(dest))
            return false;
        const bool existed = there.isDir() && !there.isSymLink();
        if (!QDir().mkpath(dest))
            return false;
        bool ok = true;
        QDirIterator it(src, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        while (it.hasNext() && !cancelled()) {
            const QString child = it.next();
            ok = copyTree(child, dest + QLatin1Char('/') + it.fileName(), merge) && ok;
        }
        if (!(merge && existed))
            QFile::setPermissions(dest, fi.permissions());
        return ok && !cancelled();
    }
    if (merge && !makeWay(dest))
        return false;
    return copyFile(src, dest);
}

bool FileJob::mergeMove(const QString &src, const QString &dest)
{
    if (cancelled())
        return false;
    const QFileInfo fi(src), there(dest);
    const bool srcDir = fi.isDir() && !fi.isSymLink();
    const bool destDir = there.isDir() && !there.isSymLink();
    if (srcDir && destDir) {
        bool ok = true;
        QDirIterator it(src, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        QStringList children;
        while (it.hasNext())
            children << it.next();
        for (const QString &child : children) {
            if (cancelled())
                return false;
            ok = mergeMove(child, dest + QLatin1Char('/') + QFileInfo(child).fileName()) && ok;
        }
        if (ok)
            QDir().rmdir(src);
        return ok;
    }
    setCurrent(src);
    if (!makeWay(dest))
        return false;
    if (!QDir().rename(src, dest))
        return false;
    m_filesDone.fetchAndAddRelaxed(srcDir ? 0 : 1);
    return true;
}

void FileJob::run()
{
    QVector<bool> rename(m_items.size());
    QVector<int> files(m_items.size());
    for (int k = 0; k < m_items.size() && !cancelled(); ++k) {
        const Item &i = m_items[k];
        rename[k] = m_move && FileOps::sameDevice(i.src, QFileInfo(i.dest).absolutePath());
        setCurrent(i.src);
        const int before = m_filesTotal.loadRelaxed();
        count(i.src, !rename[k]);
        files[k] = m_filesTotal.loadRelaxed() - before;
    }
    m_preparing.storeRelaxed(0);

    int done = 0;
    for (int k = 0; k < m_items.size(); ++k) {
        const Item &i = m_items[k];
        if (cancelled())
            break;
        bool ok;
        if (i.merge && rename[k]) {
            ok = mergeMove(i.src, i.dest);
        } else if (i.merge) {
            ok = copyTree(i.src, i.dest, true);
            if (ok && m_move)
                ok = FileOps::removeTree(i.src);
        } else if (rename[k] && QDir().rename(i.src, i.dest)) {
            setCurrent(i.src);
            ok = true;
            m_filesDone.fetchAndAddRelaxed(files[k]);
        } else {
            ok = copyTree(i.src, i.dest);
            if (ok && m_move)
                ok = FileOps::removeTree(i.src);
            if (!ok && cancelled() && !m_move)
                FileOps::removeTree(i.dest);
            else if (!ok && cancelled() && m_move && QFileInfo::exists(i.src))
                FileOps::removeTree(i.dest);
        }
        if (!ok && !cancelled())
            m_errors << QFileInfo(i.src).fileName();
        m_itemsDone.fetchAndAddRelaxed(1);
        emit progress(++done, m_items.size());
    }
    setCurrent(QString());
}

ArchiveJob::ArchiveJob(Kind kind, const QString &program, const QStringList &args, const QString &workDir,
                       const QVector<Item> &items, QObject *parent)
    : FileJob(false, items, parent)
    , m_kind(kind)
    , m_program(program)
    , m_workDir(workDir)
    , m_args(args)
{
    for (const Item &i : items)
        m_topNames << QFileInfo(i.src).fileName();
}

void ArchiveJob::setListing(const QString &program, const QStringList &args)
{
    m_listProgram = program;
    m_listArgs = args;
}

static void listingTotals(const QString &program, const QString &out, qint64 *bytes, int *files)
{
    const QString tool = QFileInfo(program).fileName();
    const QStringList lines = out.split(QLatin1Char('\n'));
    if (tool == QLatin1String("tar") || tool == QLatin1String("bsdtar")) {
        const int field = tool == QLatin1String("tar") ? 2 : 4;
        for (const QString &l : lines) {
            if (!l.startsWith(QLatin1Char('-')))
                continue;
            const QStringList f = l.simplified().split(QLatin1Char(' '));
            if (f.size() > field) {
                *bytes += f[field].toLongLong();
                ++*files;
            }
        }
        return;
    }
    if (tool == QLatin1String("unzip")) {
        int dashes = 0;
        for (const QString &l : lines) {
            if (l.trimmed().startsWith(QLatin1String("---"))) {
                if (++dashes == 2)
                    return;
                continue;
            }
            if (dashes != 1)
                continue;
            const QStringList f = l.simplified().split(QLatin1Char(' '));
            if (f.size() < 4 || l.trimmed().endsWith(QLatin1Char('/')))
                continue;
            *bytes += f[0].toLongLong();
            ++*files;
        }
        return;
    }
    static const QRegularExpression three(QStringLiteral("(\\d+)\\s+(\\d+)\\s+(\\d+)\\s+files?"));
    static const QRegularExpression two(QStringLiteral("(\\d+)\\s+(\\d+)\\s+files?"));
    static const QRegularExpression rar(QStringLiteral("^\\s*(\\d+)\\s+(\\d+)\\s*$"));
    for (int k = lines.size() - 1; k >= 0; --k) {
        const QString &l = lines[k];
        QRegularExpressionMatch m;
        if (tool == QLatin1String("7z") && (m = three.match(l)).hasMatch()) {
            *bytes = m.captured(1).toLongLong();
            *files = m.captured(3).toInt();
            return;
        }
        if (tool != QLatin1String("unrar") && (m = two.match(l)).hasMatch()) {
            *bytes = m.captured(1).toLongLong();
            *files = m.captured(2).toInt();
            return;
        }
        if (tool == QLatin1String("unrar") && (m = rar.match(l)).hasMatch()) {
            *bytes = m.captured(1).toLongLong();
            *files = m.captured(2).toInt();
            return;
        }
    }
}

void ArchiveJob::line(const QString &raw)
{
    QString t = raw.trimmed();
    if (t.isEmpty())
        return;
    static const char *prefixes[] = {"adding: ", "updating: ", "inflating: ", "extracting: ", "creating: ",
                                     "linking: ", "Extracting  ", "Extracting from ", "- ", "x "};
    bool prefixed = false;
    for (const char *p : prefixes) {
        if (t.startsWith(QLatin1String(p))) {
            if (QLatin1String(p) == QLatin1String("Extracting from "))
                return;
            t = t.mid(int(qstrlen(p))).trimmed();
            prefixed = true;
            break;
        }
    }
    const QString tool = QFileInfo(m_program).fileName();
    if (!prefixed && tool != QLatin1String("tar"))
        return;
    static const QRegularExpression tail(QStringLiteral("\\s+(\\((deflated|stored|in=)[^)]*\\)|OK|\\d+%)$"));
    static const QRegularExpression dots(QStringLiteral("\\s+\\.+$"));
    t.remove(tail);
    t.remove(dots);
    if (!t.isEmpty())
        named(t);
}

void ArchiveJob::named(const QString &name)
{
    if (name == m_pending)
        return;
    if (m_kind == Extract) {
        if (name.endsWith(QLatin1Char('/')))
            return;
        m_pending = name;
        setCurrent(name);
        return;
    }
    if (!m_pending.isEmpty()) {
        const QFileInfo done(QDir(m_workDir).filePath(m_pending));
        if (!done.isDir()) {
            m_committed += done.isSymLink() ? 0 : done.size();
            m_filesDone.fetchAndAddRelaxed(1);
        }
        m_bytesDone.storeRelaxed(m_committed);
    }
    m_pending = name;
    const QFileInfo next(QDir(m_workDir).filePath(name));
    m_pendingSize = next.isDir() || next.isSymLink() ? 0 : next.size();
    setCurrent(QDir(m_workDir).filePath(name));
    const int top = m_topNames.indexOf(name.section(QLatin1Char('/'), 0, 0));
    if (top >= 0)
        m_itemsDone.storeRelaxed(top);
}

void ArchiveJob::measure()
{
    const QString folder = items().value(0).dest;
    qint64 bytes = 0;
    int files = 0;
    QDirIterator it(folder, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo fi = it.fileInfo();
        if (fi.isDir() && !fi.isSymLink())
            continue;
        ++files;
        if (!fi.isSymLink())
            bytes += fi.size();
    }
    m_bytesDone.storeRelaxed(bytes);
    m_filesDone.storeRelaxed(files);
}

void ArchiveJob::run()
{
    if (m_kind == Compress) {
        for (const Item &i : items())
            count(i.src, true);
    } else if (!m_listProgram.isEmpty()) {
        QProcess list;
        list.setProcessChannelMode(QProcess::MergedChannels);
        list.start(m_listProgram, m_listArgs);
        list.closeWriteChannel();
        QByteArray out;
        while (list.state() != QProcess::NotRunning && !cancelled()) {
            list.waitForReadyRead(200);
            out += list.readAll();
        }
        out += list.readAll();
        if (list.state() != QProcess::NotRunning)
            list.kill();
        qint64 bytes = 0;
        int files = 0;
        listingTotals(m_listProgram, QString::fromLocal8Bit(out), &bytes, &files);
        m_bytesTotal.storeRelaxed(bytes);
        m_filesTotal.storeRelaxed(files);
    }
    m_preparing.storeRelaxed(0);
    if (cancelled())
        return;

    QProcess proc;
    proc.setWorkingDirectory(m_workDir);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(m_program, m_args);
    proc.closeWriteChannel();
    if (!proc.waitForStarted(5000)) {
        m_startFailed = true;
        return;
    }
    QByteArray buf;
    QElapsedTimer walk;
    walk.start();
    auto take = [&](bool all) {
        buf += proc.readAll();
        int at;
        while ((at = buf.indexOf('\n')) >= 0 || (at = buf.indexOf('\r')) >= 0) {
            const QString text = QString::fromLocal8Bit(buf.left(at));
            buf.remove(0, at + 1);
            m_output += text + QLatin1Char('\n');
            line(text);
        }
        const QString partial = QString::fromLocal8Bit(buf).trimmed();
        if (partial.startsWith(QLatin1String("adding: ")) || all)
            line(partial);
        if (m_kind == Compress && partial.startsWith(QLatin1String("adding: "))) {
            int mb = 0;
            for (int k = partial.size() - 1; k >= 0 && partial[k] == QLatin1Char('.'); --k)
                ++mb;
            m_bytesDone.storeRelaxed(m_committed + qMin(m_pendingSize, qint64(mb) << 20));
        }
        if (m_output.size() > 65536)
            m_output = m_output.right(32768);
    };
    while (proc.state() != QProcess::NotRunning) {
        if (cancelled()) {
            proc.kill();
            proc.waitForFinished(3000);
            return;
        }
        proc.waitForReadyRead(150);
        take(false);
        if (m_kind == Extract && walk.elapsed() > 400) {
            measure();
            walk.restart();
        }
    }
    take(true);
    m_output += QString::fromLocal8Bit(buf);
    m_exitCode = proc.exitCode();
    m_crashed = proc.exitStatus() != QProcess::NormalExit;
    if (m_kind == Extract)
        measure();
    else if (m_exitCode == 0)
        m_bytesDone.storeRelaxed(m_bytesTotal.loadRelaxed());
    setCurrent(QString());
}

QStringList ArchiveJob::complete(QWidget *owner)
{
    if (cancelled()) {
        if (onCancel)
            onCancel();
        return {};
    }
    if (m_startFailed) {
        if (onCancel)
            onCancel();
        if (owner)
            Alerts::warning(owner, QApplication::translate("Finder", "“%1” isn’t installed.").arg(m_program));
        return {};
    }
    if (m_exitCode == 0 && !m_crashed)
        return onSuccess ? onSuccess() : QStringList();
    if (onFailure && onFailure(m_output))
        return {};
    if (owner)
        Alerts::warning(owner, QApplication::translate("Finder", "The operation couldn’t be completed.\n\n%1")
                                 .arg(m_output.trimmed().right(600)));
    return {};
}

RemoveJob::RemoveJob(Mode mode, const QStringList &paths, QObject *parent)
    : FileJob(false, [&] {
        QVector<Item> items;
        for (const QString &p : paths)
            items.append({p, QString()});
        return items;
    }(), parent)
    , m_mode(mode)
{
    setTitle(mode == ToTrash
                 ? (paths.size() == 1 ? QApplication::translate("Finder", "Moving “%1” to the Trash").arg(QFileInfo(paths.first()).fileName())
                                      : QApplication::translate("Finder", "Moving %1 items to the Trash").arg(paths.size()))
                 : (paths.size() == 1 ? QApplication::translate("Finder", "Deleting “%1”").arg(QFileInfo(paths.first()).fileName())
                                      : QApplication::translate("Finder", "Deleting %1 items").arg(paths.size())));
}

bool RemoveJob::removeTree(const QString &path)
{
    if (cancelled())
        return false;
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) {
        bool ok = true;
        const QStringList children = QDir(path).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QString &child : children) {
            if (cancelled())
                return false;
            ok = removeTree(QDir(path).filePath(child)) && ok;
        }
        return QDir().rmdir(path) && ok;
    }
    setCurrent(path);
    const bool ok = QFile::remove(path);
    m_filesDone.fetchAndAddRelaxed(1);
    return ok;
}

void RemoveJob::run()
{
    const QVector<Item> list = items();
    if (m_mode == ToTrash) {
        m_filesTotal.storeRelaxed(list.size());
        m_preparing.storeRelaxed(0);
        for (const Item &i : list) {
            if (cancelled())
                break;
            setCurrent(i.src);
            QString inTrash;
            if (FileUtil::isInTrash(i.src) || !QFile::moveToTrash(i.src, &inTrash))
                m_failed << i.src;
            else
                m_trashed.append({i.src, inTrash});
            m_filesDone.fetchAndAddRelaxed(1);
            m_itemsDone.fetchAndAddRelaxed(1);
        }
        setCurrent(QString());
        return;
    }
    for (const Item &i : list)
        count(i.src, false);
    m_preparing.storeRelaxed(0);
    for (const Item &i : list) {
        if (cancelled())
            break;
        const bool inTrash = FileUtil::isInTrash(i.src);
        if (!removeTree(i.src) && !cancelled())
            m_failed << i.src;
        else if (inTrash)
            QFile::remove(QDir(FileUtil::trashInfoPath()).filePath(QFileInfo(i.src).fileName() + QStringLiteral(".trashinfo")));
        m_itemsDone.fetchAndAddRelaxed(1);
    }
    setCurrent(QString());
}

QStringList RemoveJob::complete(QWidget *owner)
{
    if (m_mode == ToTrash) {
        if (!m_trashed.isEmpty())
            FileOps::recordUndo({FileOps::UndoStep::Trashed, m_trashed});
        if (!m_failed.isEmpty() && !cancelled())
            FileOps::deleteNow(owner, m_failed);
        return {};
    }
    if (!m_failed.isEmpty() && owner)
        Alerts::warning(owner, QApplication::translate("Finder", "Some items couldn’t be deleted."),
                        m_failed.size() <= 5 ? m_failed.join(QLatin1Char('\n'))
                                             : QApplication::translate("Finder", "%1 items").arg(m_failed.size()));
    return {};
}

namespace FileOps {
Notifier &Notifier::instance()
{
    static Notifier *n = new Notifier;
    return *n;
}

bool removeTree(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink())
        return QDir(path).removeRecursively();
    return QFile::remove(path);
}

bool sameDevice(const QString &a, const QString &b)
{
    struct stat sa, sb;
    if (stat(QFile::encodeName(a).constData(), &sa) != 0 || stat(QFile::encodeName(b).constData(), &sb) != 0)
        return false;
    return sa.st_dev == sb.st_dev;
}

void Notifier::tick()
{
    const QList<FileJob *> running = jobs();
    if (running.isEmpty())
        return;
    qint64 done = 0, total = 0, bytesLeft = 0;
    double speed = 0;
    int items = 0, filesDone = 0, filesTotal = 0;
    bool preparing = false;
    for (FileJob *j : running) {
        const FileJob::Snapshot s = j->snapshot();
        done += s.bytesDone;
        total += s.bytesTotal;
        filesDone += s.filesDone;
        filesTotal += s.filesTotal;
        bytesLeft += s.bytesTotal - s.bytesDone;
        items += j->items().size();
        preparing = preparing || s.preparing;
        speed += CopyProgress::speedOf(j);
    }
    const QString verb = running.size() == 1 ? running.first()->verb() : QApplication::translate("Finder", "Copying");
    QString text = items == 1 ? QApplication::translate("Finder", "%1 1 item…").arg(verb)
                              : QApplication::translate("Finder", "%1 %2 items…").arg(verb).arg(items);
    if (running.size() == 1 && items == 1 && qobject_cast<ArchiveJob *>(running.first()))
        text = QApplication::translate("Finder", "%1 “%2”…").arg(verb, QFileInfo(running.first()->items().first().src).fileName());
    if (!preparing && total == 0 && filesTotal > 0) {
        text += QStringLiteral(" %1%").arg(int(qint64(filesDone) * 100 / filesTotal));
    } else if (!preparing && total > 0) {
        text += QStringLiteral(" %1%").arg(int(done * 100 / total));
        if (speed > 0)
            text += QStringLiteral(" — ") + CopyProgress::timeLeft(qint64(bytesLeft / speed));
    }
    emit busy(text);
}

QList<FileJob *> Notifier::jobs() const
{
    QList<FileJob *> out;
    for (const QPointer<FileJob> &j : m_jobs)
        if (j && j->isRunning())
            out << j;
    return out;
}

void startJob(QWidget *parent, FileJob *job, const QString &verb)
{
    Notifier &n = Notifier::instance();
    ++n.m_running;
    job->setVerb(verb);
    n.m_jobs.removeAll(nullptr);
    n.m_jobs << job;
    if (!n.m_tick) {
        n.m_tick = new QTimer(&n);
        n.m_tick->setInterval(500);
        QObject::connect(n.m_tick, &QTimer::timeout, &n, [] { Notifier::instance().tick(); });
    }
    n.m_tick->start();
    const int total = job->destinations().size();
    emit n.busy(total == 1 ? QApplication::translate("Finder", "%1 1 item…").arg(verb)
                           : QApplication::translate("Finder", "%1 %2 items…").arg(verb).arg(total));
    QObject::connect(job, &FileJob::progress, &n, [verb, total](int done, int) {
        emit Notifier::instance().busy(QApplication::translate("Finder", "%1 %2 of %3…").arg(verb).arg(done).arg(total));
    });
    QPointer<QWidget> owner(parent);
    QObject::connect(job, &QThread::finished, &n, [job, parent, owner] {
        Notifier &n = Notifier::instance();
        --n.m_running;
        n.m_jobs.removeAll(job);
        n.m_jobs.removeAll(nullptr);
        if (n.m_jobs.isEmpty() && n.m_tick)
            n.m_tick->stop();
        if (auto *removal = qobject_cast<RemoveJob *>(job)) {
            emit n.finished(removal->complete(owner));
            job->deleteLater();
            return;
        }
        if (auto *conversion = qobject_cast<ConvertJob *>(job)) {
            emit n.finished(conversion->complete(owner));
            job->deleteLater();
            return;
        }
        if (auto *archive = qobject_cast<ArchiveJob *>(job)) {
            const QStringList made = archive->complete(owner);
            emit n.finished(made);
            job->deleteLater();
            return;
        }
        if (!job->errors().isEmpty() && parent)
            Alerts::warning(parent, QApplication::translate("Finder", "Some items couldn’t be copied or moved:\n%1")
                                     .arg(job->errors().join(QLatin1Char('\n'))));
        UndoStep step{job->isMove() ? UndoStep::Moved : UndoStep::Created, {}};
        for (const FileJob::Item &i : job->items())
            if (!i.merge && (QFileInfo::exists(i.dest) || QFileInfo(i.dest).isSymLink()))
                step.pairs.append({job->isMove() ? i.src : i.dest, job->isMove() ? i.dest : QString()});
        recordUndo(step);
        if (job->isMove() && !step.pairs.isEmpty())
            QProcess::startDetached(QStringLiteral("mavernix-sound"), {QStringLiteral("file-move")});
        emit n.finished(job->destinations());
        job->deleteLater();
    });
    job->start();
}

static bool isInside(const QString &child, const QString &parent)
{
    return child == parent || child.startsWith(parent + QLatin1Char('/'));
}

enum class Conflict { KeepBoth, Replace, Merge, Stop };

enum class Verb { Copying, Moving, Extracting };
static Conflict askConflict(QWidget *parent, const QString &incoming, const QString &existing, Verb verb, int more = 0,
                            bool *applyAll = nullptr)
{
    const QFileInfo in(incoming), there(existing);
    const bool folders = in.isDir() && !in.isSymLink() && there.isDir() && !there.isSymLink();
    const QString name = there.fileName();
    const QString doing = verb == Verb::Moving   ? QApplication::translate("Finder", "moving")
                          : verb == Verb::Copying ? QApplication::translate("Finder", "copying")
                                                  : QApplication::translate("Finder", "extracting");
    QString message;
    const QDateTime a = there.lastModified(), b = in.lastModified();
    if (a.isValid() && b.isValid() && a.secsTo(b) > 1)
        message = QApplication::translate("Finder", "An older item named “%1” already exists in this location. "
                                                    "Do you want to replace it with the newer one you’re %2?").arg(name, doing);
    else if (a.isValid() && b.isValid() && b.secsTo(a) > 1)
        message = QApplication::translate("Finder", "A newer item named “%1” already exists in this location. "
                                                    "Do you want to replace it with the older one you’re %2?").arg(name, doing);
    else
        message = QApplication::translate("Finder", "An item named “%1” already exists in this location. "
                                                    "Do you want to replace it with the one you’re %2?").arg(name, doing);
    FinderAlert alert(parent);
    alert.setTitle(verb == Verb::Extracting ? QApplication::translate("Finder", "Extract") : QApplication::translate("Finder", "Copy"));
    alert.setIcon(FileUtil::icon(there));
    alert.setCaution(true);
    alert.setMessage(message);
    if (more > 0)
        alert.setCheckBox(QApplication::translate("Finder", "Apply to All"));
    const int replace = alert.addButton(QApplication::translate("Finder", "Replace"));
    const int merge = folders ? alert.addButton(QApplication::translate("Finder", "Merge"), FinderAlert::Right,
                                                QApplication::translate("Finder", "Keep everything in both folders. Where both have "
                                                                                  "a file with the same name, the one you’re %1 is "
                                                                                  "kept and the other goes to the Trash.").arg(doing))
                              : -1;
    const int stop = alert.addButton(QApplication::translate("Finder", "Stop"));
    const int keep = verb == Verb::Moving ? -1 : alert.addButton(QApplication::translate("Finder", "Keep Both"), FinderAlert::Left);
    alert.setCancelButton(stop);
    const int chosen = alert.run();
    if (applyAll)
        *applyAll = alert.isChecked();
    if (chosen == keep && keep >= 0)
        return Conflict::KeepBoth;
    if (chosen == merge && merge >= 0)
        return Conflict::Merge;
    if (chosen == replace)
        return Conflict::Replace;
    return Conflict::Stop;
}

static bool mergeInto(const QString &src, const QString &dest)
{
    const QFileInfo fi(src), there(dest);
    if (fi.isDir() && !fi.isSymLink() && there.isDir() && !there.isSymLink()) {
        bool ok = true;
        const QStringList children =
            QDir(src).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QString &child : children)
            ok = mergeInto(QDir(src).filePath(child), QDir(dest).filePath(child)) && ok;
        if (ok)
            QDir().rmdir(src);
        return ok;
    }
    return makeWay(dest) && QDir().rename(src, dest);
}

void transfer(QWidget *parent, const QStringList &sources, const QString &destDir, bool move)
{
    QVector<FileJob::Item> items;
    enum Policy { Ask, KeepBoth, Replace, Merge };
    Policy folderPolicy = Ask, filePolicy = Ask;
    int clashes = 0;
    for (const QString &src : sources) {
        const QFileInfo fi(src);
        const QString dest = QDir(destDir).filePath(fi.fileName());
        if (fi.absolutePath() != QDir(destDir).absolutePath() && (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink()))
            ++clashes;
    }
    for (const QString &src : sources) {
        const QFileInfo fi(src);
        const QString name = fi.fileName();
        if (fi.isDir() && isInside(destDir, fi.absoluteFilePath())) {
            Alerts::warning(parent, QApplication::translate("Finder", "“%1” can’t be moved or copied into itself.").arg(name));
            continue;
        }
        const bool sameFolder = fi.absolutePath() == QDir(destDir).absolutePath();
        if (sameFolder && move)
            continue;
        QString dest = QDir(destDir).filePath(name);
        if (sameFolder) {
            dest = QDir(destDir).filePath(FileUtil::uniqueName(destDir, name, true));
        } else if (QFileInfo::exists(dest) || QFileInfo(dest).isSymLink()) {
            const QFileInfo there(dest);
            const bool folders = fi.isDir() && !fi.isSymLink() && there.isDir() && !there.isSymLink();
            Policy &policy = folders ? folderPolicy : filePolicy;
            --clashes;
            Policy choice = policy;
            if (choice == Ask) {
                bool all = false;
                const Conflict c = askConflict(parent, fi.absoluteFilePath(), dest, move ? Verb::Moving : Verb::Copying,
                                               clashes, &all);
                if (c == Conflict::Stop)
                    break;
                choice = c == Conflict::KeepBoth ? KeepBoth : c == Conflict::Merge ? Merge : Replace;
                if (all)
                    policy = choice;
            }
            if (choice == KeepBoth) {
                dest = QDir(destDir).filePath(FileUtil::uniqueName(destDir, name, false));
            } else if (choice == Merge) {
                items.append({fi.absoluteFilePath(), dest, true});
                continue;
            } else if (!QFile::moveToTrash(dest) && !removeTree(dest)) {
                continue;
            }
        }
        items.append({fi.absoluteFilePath(), dest});
    }
    if (items.isEmpty())
        return;
    startJob(parent, new FileJob(move, items), move ? QApplication::translate("Finder", "Moving")
                                                     : QApplication::translate("Finder", "Copying"));
}

void duplicate(QWidget *parent, const QStringList &paths)
{
    QVector<FileJob::Item> items;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        items.append({p, QDir(fi.absolutePath()).filePath(FileUtil::uniqueName(fi.absolutePath(), fi.fileName(), true))});
    }
    if (!items.isEmpty())
        startJob(parent, new FileJob(false, items), QApplication::translate("Finder", "Duplicating"));
}

void makeAlias(QWidget *parent, const QStringList &paths)
{
    QStringList made;
    for (const QString &p : paths) {
        const QFileInfo fi(p);
        const QString dir = fi.absolutePath();
        const QString name =
            FileUtil::uniqueName(dir, fi.fileName() + QApplication::translate("Finder", " alias"), false);
        if (QFile::link(p, QDir(dir).filePath(name)))
            made << QDir(dir).filePath(name);
    }
    if (made.size() != paths.size())
        Alerts::warning(parent, QApplication::translate("Finder", "The alias couldn’t be made."));
    UndoStep step{UndoStep::Created, {}};
    for (const QString &m : made)
        step.pairs.append({m, QString()});
    recordUndo(step);
    emit Notifier::instance().finished(made);
}

void trash(QWidget *parent, const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    bool allInTrash = true;
    for (const QString &p : paths)
        allInTrash = allInTrash && FileUtil::isInTrash(p);
    if (allInTrash) {
        deleteNow(parent, paths);
        return;
    }
    startJob(parent, new RemoveJob(RemoveJob::ToTrash, paths), QApplication::translate("Finder", "Moving to Trash"));
}

void deleteNow(QWidget *parent, const QStringList &paths, bool ask)
{
    if (paths.isEmpty())
        return;
    if (ask) {
        const bool inTrash = FileUtil::isInTrash(paths.first());
        const QString what = paths.size() == 1 ? QFileInfo(paths.first()).fileName()
                                               : QApplication::translate("Finder", "%1 items").arg(paths.size());
        const QString msg = inTrash || paths.size() > 1
                                ? QApplication::translate("Finder", "Are you sure you want to delete “%1” immediately?")
                                : QApplication::translate("Finder", "“%1” can’t be moved to the Trash. Do you want to "
                                                                   "delete it immediately?");
        if (!Alerts::confirm(parent, msg.arg(what), QApplication::translate("Finder", "You can’t undo this action."),
                             QApplication::translate("Finder", "Delete"), true))
            return;
    }
    startJob(parent, new RemoveJob(RemoveJob::Delete, paths), QApplication::translate("Finder", "Deleting"));
}

void putBack(QWidget *parent, const QStringList &paths)
{
    QStringList failed;
    for (const QString &p : paths) {
        const QString name = QFileInfo(p).fileName();
        const QString infoFile = QDir(FileUtil::trashInfoPath()).filePath(name + QStringLiteral(".trashinfo"));
        QSettings info(infoFile, QSettings::IniFormat);
        const QString original =
            QUrl::fromPercentEncoding(info.value(QStringLiteral("Trash Info/Path")).toString().toUtf8());
        if (original.isEmpty() || QFileInfo::exists(original)) {
            failed << name;
            continue;
        }
        QDir().mkpath(QFileInfo(original).absolutePath());
        if (QDir().rename(p, original))
            QFile::remove(infoFile);
        else
            failed << name;
    }
    if (!failed.isEmpty())
        Alerts::warning(parent, QApplication::translate("Finder", "These items couldn’t be put back:\n%1")
                                 .arg(failed.join(QLatin1Char('\n'))));
}

void emptyTrash(QWidget *parent)
{
    if (QSettings().value(QStringLiteral("Advanced/WarnEmptyTrash"), true).toBool() &&
        !Alerts::confirm(parent, QApplication::translate("Finder", "Are you sure you want to permanently erase the items in the Trash?"),
                         QApplication::translate("Finder", "You can’t undo this action."),
                         QApplication::translate("Finder", "Empty Trash"), false,
                         FileUtil::themeIcon(QStringLiteral("user-trash-full"), QStringLiteral("user-trash"))))
        return;
    QStringList all;
    for (const QString &dir : {FileUtil::trashFilesPath(), FileUtil::trashInfoPath()}) {
        QDirIterator it(dir, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        while (it.hasNext())
            all << it.next();
    }
    if (!all.isEmpty())
        deleteNow(parent, all, false);
}

QString newFolder(QWidget *parent, const QString &dir)
{
    const QString name = FileUtil::uniqueName(dir, QApplication::translate("Finder", "untitled folder"), false);
    if (!QDir(dir).mkdir(name)) {
        Alerts::warning(parent, QApplication::translate("Finder", "You don’t have permission to make a folder here."));
        return QString();
    }
    recordUndo({UndoStep::Created, {{QDir(dir).filePath(name), QString()}}});
    return QDir(dir).filePath(name);
}

void copyToClipboard(const QStringList &paths, bool cut)
{
    auto *md = new QMimeData;
    QList<QUrl> urls;
    QByteArray gnome = cut ? "cut" : "copy";
    for (const QString &p : paths) {
        const QUrl u = QUrl::fromLocalFile(p);
        urls << u;
        gnome += '\n' + u.toEncoded();
    }
    md->setUrls(urls);
    md->setData(QStringLiteral("x-special/gnome-copied-files"), gnome);
    md->setData(QStringLiteral("application/x-kde-cutselection"), cut ? "1" : "0");
    md->setText(paths.join(QLatin1Char('\n')));
    QApplication::clipboard()->setMimeData(md);
}

bool clipboardHasFiles()
{
    const QMimeData *md = QApplication::clipboard()->mimeData();
    if (!md || !md->hasUrls())
        return false;
    for (const QUrl &u : md->urls())
        if (u.isLocalFile())
            return true;
    return false;
}

void paste(QWidget *parent, const QString &destDir)
{
    const QMimeData *md = QApplication::clipboard()->mimeData();
    if (!md)
        return;
    QStringList paths;
    for (const QUrl &u : md->urls())
        if (u.isLocalFile())
            paths << u.toLocalFile();
    if (paths.isEmpty())
        return;
    const bool cut = md->data(QStringLiteral("x-special/gnome-copied-files")).startsWith("cut") ||
                     md->data(QStringLiteral("application/x-kde-cutselection")) == "1";
    transfer(parent, paths, destDir, cut);
    if (cut)
        QApplication::clipboard()->clear();
}

static QVector<UndoStep> &undoStack()
{
    static QVector<UndoStep> stack;
    return stack;
}

void recordUndo(const UndoStep &step)
{
    if (step.pairs.isEmpty())
        return;
    undoStack().append(step);
    if (undoStack().size() > 30)
        undoStack().removeFirst();
}

void recordRename(const QString &from, const QString &to)
{
    recordUndo({UndoStep::Renamed, {{from, to}}});
}

QString undoTitle()
{
    if (undoStack().isEmpty())
        return QString();
    const UndoStep &s = undoStack().last();
    const QString name = s.pairs.size() == 1 ? QStringLiteral("“%1”").arg(QFileInfo(s.pairs.first().first).fileName())
                                             : QApplication::translate("Finder", "%1 Items").arg(s.pairs.size());
    switch (s.kind) {
    case UndoStep::Trashed: return QApplication::translate("Finder", "Undo Move of %1 to Trash").arg(name);
    case UndoStep::Moved: return QApplication::translate("Finder", "Undo Move of %1").arg(name);
    case UndoStep::Renamed: return QApplication::translate("Finder", "Undo Rename");
    case UndoStep::Created: return QApplication::translate("Finder", "Undo Creation of %1").arg(name);
    }
    return QString();
}

void undo(QWidget *parent)
{
    if (undoStack().isEmpty())
        return;
    const UndoStep s = undoStack().takeLast();
    QStringList restored, failed;
    for (const auto &pr : s.pairs) {
        bool ok = false;
        switch (s.kind) {
        case UndoStep::Trashed: {
            QDir().mkpath(QFileInfo(pr.first).absolutePath());
            ok = !QFileInfo::exists(pr.first) && QDir().rename(pr.second, pr.first);
            if (ok) {
                const QFileInfo t(pr.second);
                QFile::remove(t.absolutePath() + QStringLiteral("/../info/") + t.fileName() + QStringLiteral(".trashinfo"));
                restored << pr.first;
            }
            break;
        }
        case UndoStep::Moved:
        case UndoStep::Renamed:
            ok = !QFileInfo::exists(pr.first) && QDir().rename(pr.second, pr.first);
            if (!ok && s.kind == UndoStep::Moved && !QFileInfo::exists(pr.first)) {
                startJob(parent, new FileJob(true, {{pr.second, pr.first}}), QApplication::translate("Finder", "Moving"));
                ok = true;
            } else if (ok) {
                restored << pr.first;
            }
            break;
        case UndoStep::Created:
            ok = QFile::moveToTrash(pr.first);
            break;
        }
        if (!ok)
            failed << QFileInfo(pr.first).fileName();
    }
    if (!failed.isEmpty())
        Alerts::warning(parent, QApplication::translate("Finder", "Some items couldn’t be put back:\n%1").arg(failed.join(QLatin1Char('\n'))));
    if (!restored.isEmpty())
        emit Notifier::instance().finished(restored);
}

static QString tool(const char *name)
{
    return QStandardPaths::findExecutable(QString::fromLatin1(name));
}

void compress(QWidget *parent, const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    const QString dir = QFileInfo(paths.first()).absolutePath();
    QStringList names;
    for (const QString &p : paths)
        if (QFileInfo(p).absolutePath() == dir)
            names << QFileInfo(p).fileName();
    const bool zip = !tool("zip").isEmpty();
    const QString base = names.size() == 1 ? names.first() : QApplication::translate("Finder", "Archive");
    const QString archive = FileUtil::uniqueName(dir, base + (zip ? QStringLiteral(".zip") : QStringLiteral(".tar.gz")), false);
    const QString out = QDir(dir).filePath(archive);
    QStringList args = zip ? QStringList{QStringLiteral("-r"), QStringLiteral("-y"), QStringLiteral("-dd"), QStringLiteral("-ds"),
                                         QStringLiteral("1m"), archive}
                           : QStringList{QStringLiteral("-czvf"), archive, QStringLiteral("--")};
    args << names;
    QVector<FileJob::Item> items;
    for (const QString &n : names)
        items.append({QDir(dir).filePath(n), out});
    auto *job = new ArchiveJob(ArchiveJob::Compress, zip ? QStringLiteral("zip") : QStringLiteral("tar"), args, dir, items);
    job->setTitle(names.size() == 1
                      ? QApplication::translate("Finder", "Compressing “%1” into “%2”").arg(names.first(), archive)
                      : QApplication::translate("Finder", "Compressing %1 items into “%2”").arg(names.size()).arg(archive));
    job->onSuccess = [out] {
        recordUndo({UndoStep::Created, {{out, QString()}}});
        return QStringList{out};
    };
    job->onCancel = [out] { QFile::remove(out); };
    job->onFailure = [out](const QString &) {
        QFile::remove(out);
        return false;
    };
    startJob(parent, job, QApplication::translate("Finder", "Compressing"));
}

static const QStringList &archiveSuffixes()
{
    static const QStringList s = {QStringLiteral(".zip"),     QStringLiteral(".tar"),     QStringLiteral(".tar.gz"),
                                  QStringLiteral(".tgz"),     QStringLiteral(".tar.bz2"), QStringLiteral(".tbz2"),
                                  QStringLiteral(".tar.xz"),  QStringLiteral(".txz"),     QStringLiteral(".tar.zst"),
                                  QStringLiteral(".7z"),      QStringLiteral(".rar")};
    return s;
}

bool isArchive(const QString &path)
{
    for (const QString &s : archiveSuffixes())
        if (path.endsWith(s, Qt::CaseInsensitive))
            return QFileInfo(path).isFile();
    return false;
}

static void extractOne(QWidget *parent, const QString &archive, const QString &destDir, const QString &password)
{
    const QFileInfo fi(archive);
    const QString dir = destDir.isEmpty() ? fi.absolutePath() : destDir;
    QString stem = fi.fileName();
    for (const QString &s : archiveSuffixes())
        if (stem.endsWith(s, Qt::CaseInsensitive)) {
            stem.chop(s.size());
            break;
        }
    const QString folder = QDir(dir).filePath(FileUtil::uniqueName(dir, QLatin1Char('.') + stem + QStringLiteral(".extracting"), false));
    if (!QDir().mkpath(folder)) {
        Alerts::warning(parent, QApplication::translate("Finder", "You don’t have permission to extract here."));
        return;
    }
    const QString lower = archive.toLower();
    const bool zip = lower.endsWith(QLatin1String(".zip"));
    const bool rar = lower.endsWith(QLatin1String(".rar"));
    const bool sevenZ = lower.endsWith(QLatin1String(".7z"));
    const bool hasPw = !password.isEmpty();
    QString program;
    QStringList args;
    if (rar && !tool("unrar").isEmpty()) {
        program = QStringLiteral("unrar");
        args = QStringList{QStringLiteral("x"), QStringLiteral("-o+"), hasPw ? QStringLiteral("-p") + password : QStringLiteral("-p-"),
                           archive, folder + QLatin1Char('/')};
    } else if (zip && !hasPw && !tool("unzip").isEmpty()) {
        program = QStringLiteral("unzip");
        args = QStringList{QStringLiteral("-o"), archive, QStringLiteral("-d"), folder};
    } else if ((zip || rar || sevenZ) && !tool("7z").isEmpty()) {
        program = QStringLiteral("7z");
        args = QStringList{QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-bb1"), QStringLiteral("-o") + folder,
                           QStringLiteral("-p") + password, archive};
    } else if (zip && !tool("unzip").isEmpty()) {
        program = QStringLiteral("unzip");
        args = QStringList{QStringLiteral("-o"), QStringLiteral("-P"), password, archive, QStringLiteral("-d"), folder};
    } else if (!tool("bsdtar").isEmpty()) {
        program = QStringLiteral("bsdtar");
        args = QStringList{QStringLiteral("-xvf"), archive, QStringLiteral("-C"), folder};
        if (hasPw)
            args << QStringLiteral("--passphrase") << password;
    } else if (!zip && !rar && !sevenZ) {
        program = QStringLiteral("tar");
        args = QStringList{QStringLiteral("-xvf"), archive, QStringLiteral("-C"), folder};
    } else {
        QDir().rmdir(folder);
        Alerts::warning(parent, QApplication::translate("Finder", "“%1” can’t be extracted: install %2.")
                                 .arg(fi.fileName(), rar ? QStringLiteral("unrar or p7zip-full")
                                                         : zip ? QStringLiteral("unzip") : QStringLiteral("p7zip-full")));
        return;
    }
    QString lister;
    QStringList listArgs;
    if (program == QLatin1String("unrar")) {
        lister = program;
        listArgs = QStringList{QStringLiteral("l"), hasPw ? QStringLiteral("-p") + password : QStringLiteral("-p-"), archive};
    } else if (program == QLatin1String("unzip")) {
        lister = program;
        listArgs = QStringList{QStringLiteral("-l"), archive};
    } else if (program == QLatin1String("7z")) {
        lister = program;
        listArgs = QStringList{QStringLiteral("l"), QStringLiteral("-p") + password, archive};
    } else {
        lister = program;
        listArgs = QStringList{QStringLiteral("-tvf"), archive};
    }
    QPointer<QWidget> owner(parent);
    auto *job = new ArchiveJob(ArchiveJob::Extract, program, args, dir, {{archive, folder}});
    job->setListing(lister, listArgs);
    job->setTitle(QApplication::translate("Finder", "Extracting “%1” to “%2”")
                      .arg(fi.fileName(), dir == QLatin1String("/") ? FileUtil::rootDiskName() : FileUtil::displayName(QFileInfo(dir))));
    job->onCancel = [folder] { removeTree(folder); };
    job->onSuccess = [owner, folder, dir, stem] {
                const QStringList inside =
                    QDir(folder).entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
                const bool single = inside.size() == 1;
                const QString source = single ? QDir(folder).filePath(inside.first()) : folder;
                const QString name = single ? inside.first() : stem;
                QString target = QDir(dir).filePath(name);
                Conflict c = Conflict::KeepBoth;
                const QFileInfo there(target), coming(source);
                if (there.exists() || there.isSymLink()) {
                    c = askConflict(owner, source, target, Verb::Extracting);
                    if (c == Conflict::Stop) {
                        removeTree(folder);
                        return QStringList();
                    }
                    if (c == Conflict::KeepBoth)
                        target = QDir(dir).filePath(FileUtil::uniqueName(dir, name, false));
                    else if (c == Conflict::Replace && !QFile::moveToTrash(target) && !removeTree(target))
                        target = QDir(dir).filePath(FileUtil::uniqueName(dir, name, false));
                }
                bool ok;
                if (c == Conflict::Merge)
                    ok = mergeInto(source, target);
                else
                    ok = QDir().rename(source, target);
                if (single || !ok)
                    QDir().rmdir(folder);
                if (!ok) {
                    if (owner)
                        Alerts::warning(owner, QApplication::translate("Finder", "The extracted items couldn’t be put in place; "
                                                                               "they are in “%1”.").arg(folder));
                    return QStringList{folder};
                }
                if (c != Conflict::Merge)
                    recordUndo({UndoStep::Created, {{target, QString()}}});
                return QStringList{target};
            };
    job->onFailure = [owner, archive, destDir, folder, hasPw](const QString &output) {
                removeTree(folder);
                const QString o = output.toLower();
                const bool locked = o.contains(QLatin1String("password")) || o.contains(QLatin1String("encrypted")) ||
                                    o.contains(QLatin1String("passphrase"));
                if (!locked || !owner)
                    return false;
                bool ok = false;
                const QString pw = Alerts::getText(owner, QApplication::translate("Finder", "Extract"), (hasPw ? QApplication::translate("Finder", "That password didn’t work. ") : QString()) +
                        QApplication::translate("Finder", "Enter the password for “%1”:").arg(QFileInfo(archive).fileName()), QString(), &ok, true);
                if (ok && !pw.isEmpty())
                    extractOne(owner, archive, destDir, pw);
                return true;
            };
    startJob(parent, job, QApplication::translate("Finder", "Extracting"));
}

void extract(QWidget *parent, const QStringList &archives, const QString &destDir)
{
    for (const QString &a : archives)
        if (isArchive(a))
            extractOne(parent, a, destDir, QString());
}

static QString templatesDir()
{
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/user-dirs.dirs"));
    QString dir = QDir::homePath() + QStringLiteral("/Templates");
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&f);
        while (!in.atEnd()) {
            const QString line = in.readLine().trimmed();
            if (!line.startsWith(QLatin1String("XDG_TEMPLATES_DIR=")))
                continue;
            QString v = line.mid(18).remove(QLatin1Char('"'));
            v.replace(QLatin1String("$HOME"), QDir::homePath());
            dir = v;
        }
    }
    return QDir::cleanPath(dir) == QDir::homePath() ? QString() : dir;
}

QVector<DocTemplate> documentTemplates()
{
    QVector<DocTemplate> out = {
        {QApplication::translate("Finder", "Text Document"), QString(), QApplication::translate("Finder", "untitled.txt")},
        {QApplication::translate("Finder", "Empty File"), QString(), QApplication::translate("Finder", "untitled")},
    };
    const QString dir = templatesDir();
    if (!dir.isEmpty()) {
        for (const QFileInfo &fi : QDir(dir).entryInfoList(QDir::Files | QDir::Readable, QDir::Name | QDir::IgnoreCase))
            out.append({fi.completeBaseName(), fi.absoluteFilePath(), fi.fileName()});
    }
    return out;
}

QString newDocument(QWidget *parent, const QString &dir, const DocTemplate &t)
{
    const QString path = QDir(dir).filePath(FileUtil::uniqueName(dir, t.fileName, false));
    bool ok;
    if (t.source.isEmpty()) {
        QFile f(path);
        ok = f.open(QIODevice::WriteOnly | QIODevice::NewOnly);
    } else {
        ok = QFile::copy(t.source, path);
        if (ok)
            QFile::setPermissions(path, QFile::permissions(path) | QFile::WriteOwner);
    }
    if (!ok) {
        Alerts::warning(parent, QApplication::translate("Finder", "You don’t have permission to make a document here."));
        return QString();
    }
    recordUndo({UndoStep::Created, {{path, QString()}}});
    return path;
}

QString newFolderWithSelection(QWidget *parent, const QStringList &paths)
{
    if (paths.isEmpty())
        return QString();
    const QString dir = QFileInfo(paths.first()).absolutePath();
    const QString folder = QDir(dir).filePath(FileUtil::uniqueName(dir, QApplication::translate("Finder", "New Folder With Items"), false));
    if (!QDir().mkdir(folder)) {
        Alerts::warning(parent, QApplication::translate("Finder", "You don’t have permission to make a folder here."));
        return QString();
    }
    UndoStep step{UndoStep::Moved, {}};
    for (const QString &p : paths) {
        const QString dest = QDir(folder).filePath(QFileInfo(p).fileName());
        if (QDir().rename(p, dest))
            step.pairs.append({p, dest});
    }
    recordUndo(step);
    return folder;
}
}

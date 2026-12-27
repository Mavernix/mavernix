#pragma once

#include <QAtomicInt>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QThread>
#include <QTimer>
#include <QVector>

#include <functional>

class QWidget;

class FileJob : public QThread {
    Q_OBJECT
public:
    struct Item {
        QString src, dest;
        bool merge = false;
    };
    struct Snapshot {
        qint64 bytesDone = 0, bytesTotal = 0;
        int filesDone = 0, filesTotal = 0;
        int itemsDone = 0;
        QString currentFile;
        bool preparing = true;
    };
    FileJob(bool move, const QVector<Item> &items, QObject *parent = nullptr);
    QStringList destinations() const;
    QVector<Item> items() const { return m_items; }
    bool isMove() const { return m_move; }
    QStringList errors() const { return m_errors; }
    QString verb() const { return m_verb; }
    void setVerb(const QString &v) { m_verb = v; }
    QString title() const { return m_title; }
    void setTitle(const QString &t) { m_title = t; }
    Snapshot snapshot() const;
    void cancel() { m_cancel.storeRelaxed(1); }
    bool cancelled() const { return m_cancel.loadRelaxed() != 0; }

signals:
    void progress(int done, int total);

protected:
    void run() override;
    void count(const QString &path, bool bytes);
    void setCurrent(const QString &path);
    QAtomicInteger<qint64> m_bytesDone{0}, m_bytesTotal{0};
    QAtomicInt m_filesDone{0}, m_filesTotal{0}, m_itemsDone{0}, m_preparing{1};

private:
    bool copyTree(const QString &src, const QString &dest, bool merge = false);
    bool mergeMove(const QString &src, const QString &dest);
    bool copyFile(const QString &src, const QString &dest);
    QString m_title;
    bool m_move;
    QVector<Item> m_items;
    QStringList m_errors;
    QString m_verb;
    QAtomicInt m_cancel{0};
    mutable QMutex m_mutex;
    QString m_current;
};

class ArchiveJob : public FileJob {
    Q_OBJECT
public:
    enum Kind { Compress, Extract };
    ArchiveJob(Kind kind, const QString &program, const QStringList &args, const QString &workDir,
               const QVector<Item> &items, QObject *parent = nullptr);
    void setListing(const QString &program, const QStringList &args);

    std::function<QStringList()> onSuccess;
    std::function<bool(const QString &output)> onFailure;
    std::function<void()> onCancel;
    QStringList complete(QWidget *owner);

protected:
    void run() override;

private:
    void line(const QString &text);
    void named(const QString &name);
    void measure();
    Kind m_kind;
    QString m_program, m_workDir, m_listProgram;
    QStringList m_args, m_listArgs, m_topNames;
    QString m_pending, m_output;
    qint64 m_committed = 0, m_pendingSize = 0;
    int m_exitCode = -1;
    bool m_crashed = false, m_startFailed = false;
};

class RemoveJob : public FileJob {
    Q_OBJECT
public:
    enum Mode { ToTrash, Delete };
    RemoveJob(Mode mode, const QStringList &paths, QObject *parent = nullptr);
    Mode mode() const { return m_mode; }
    QStringList complete(QWidget *owner);

protected:
    void run() override;

private:
    bool removeTree(const QString &path);
    Mode m_mode;
    QVector<QPair<QString, QString>> m_trashed;
    QStringList m_failed;
};

namespace FileOps {
class Notifier : public QObject {
    Q_OBJECT
public:
    static Notifier &instance();
    int running() const { return m_running; }
    QList<FileJob *> jobs() const;
signals:
    void busy(const QString &text);
    void finished(const QStringList &newPaths);

private:
    friend void startJob(QWidget *, FileJob *, const QString &);
    int m_running = 0;
    QList<QPointer<FileJob>> m_jobs;
    QTimer *m_tick = nullptr;
    void tick();
};

void startJob(QWidget *parent, FileJob *job, const QString &verb);

void transfer(QWidget *parent, const QStringList &sources, const QString &destDir, bool move);
void duplicate(QWidget *parent, const QStringList &paths);
void makeAlias(QWidget *parent, const QStringList &paths);
void trash(QWidget *parent, const QStringList &paths);
void deleteNow(QWidget *parent, const QStringList &paths, bool ask = true);
void putBack(QWidget *parent, const QStringList &paths);
void emptyTrash(QWidget *parent);
QString newFolder(QWidget *parent, const QString &dir);

void copyToClipboard(const QStringList &paths, bool cut);
bool clipboardHasFiles();
void paste(QWidget *parent, const QString &destDir);

void compress(QWidget *parent, const QStringList &paths);
bool isArchive(const QString &path);
void extract(QWidget *parent, const QStringList &archives, const QString &destDir = QString());

struct DocTemplate {
    QString title;
    QString source;
    QString fileName;
};
QVector<DocTemplate> documentTemplates();
QString newDocument(QWidget *parent, const QString &dir, const DocTemplate &t);
QString newFolderWithSelection(QWidget *parent, const QStringList &paths);

struct UndoStep {
    enum Kind { Trashed, Moved, Created, Renamed } kind;
    QVector<QPair<QString, QString>> pairs;
};
void recordUndo(const UndoStep &step);
void recordRename(const QString &from, const QString &to);
QString undoTitle();
void undo(QWidget *parent);

bool sameDevice(const QString &a, const QString &b);
bool removeTree(const QString &path);
}

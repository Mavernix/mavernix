#pragma once

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

struct Note {
    QString id;
    QString folder;
    QDateTime created, modified;
    QString title;
    QString plain;
    bool hasAttachments = false;
};

struct ToDo {
    QString note;
    int line = 0;
    QString text;
    bool done = false;
};

class Store : public QObject {
    Q_OBJECT
public:
    static Store &instance();
    static const QChar Box;
    static const QChar Checked;

    QString dir() const { return m_dir; }
    QString attachmentDir(const QString &id) const;
    QStringList folders() const { return m_folders; }
    QString defaultFolder() const { return m_folders.value(0); }
    QList<Note> notes(const QString &folder = QString()) const;
    const Note *note(const QString &id) const;
    QString html(const QString &id) const;
    QList<ToDo> todos() const;

    QString createNote(const QString &folder, const QString &html = QString(), const QString &plain = QString());
    void saveNote(const QString &id, const QString &html, const QString &plain, bool hasAttachments);
    void moveNote(const QString &id, const QString &folder);
    void removeNote(const QString &id);
    void setToDo(const QString &id, int line, bool done);

    bool addFolder(const QString &name);
    bool renameFolder(const QString &from, const QString &to);
    void removeFolder(const QString &name);

    static QString titleOf(const QString &plain);

signals:
    void changed();
    void noteChanged(const QString &id);

private:
    Store();
    void load();
    void saveIndex() const;
    void watch();
    void reloadFromDisk();
    mutable QByteArray m_written;
    QString path(const QString &id) const;

    QString m_dir;
    QStringList m_folders;
    QList<Note> m_notes;
};

#include "Store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QUrl>
#include <QUuid>

#include <algorithm>

const QChar Store::Box = QChar(0x2610);
const QChar Store::Checked = QChar(0x2611);

Store &Store::instance()
{
    static Store s;
    return s;
}

Store::Store()
{
    m_dir = qEnvironmentVariable("MAVERNIX_NOTES_DIR");
    if (m_dir.isEmpty())
        m_dir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/Mavernix/Notes");
    QDir().mkpath(m_dir);
    load();
    watch();
}

void Store::watch()
{
    auto *w = new QFileSystemWatcher(this);
    w->addPath(m_dir);
    const QString index = m_dir + QStringLiteral("/notes.json");
    if (QFile::exists(index))
        w->addPath(index);
    auto *settle = new QTimer(this);
    settle->setSingleShot(true);
    settle->setInterval(200);
    connect(settle, &QTimer::timeout, this, &Store::reloadFromDisk);
    auto poke = [w, index, settle] {
        if (QFile::exists(index) && !w->files().contains(index))
            w->addPath(index);
        settle->start();
    };
    connect(w, &QFileSystemWatcher::directoryChanged, this, poke);
    connect(w, &QFileSystemWatcher::fileChanged, this, poke);
}

void Store::reloadFromDisk()
{
    QFile f(m_dir + QStringLiteral("/notes.json"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QByteArray now = f.readAll();
    if (now == m_written)
        return;
    m_written = now;
    QHash<QString, QDateTime> before;
    for (const Note &n : m_notes)
        before.insert(n.id, n.modified);
    m_folders.clear();
    m_notes.clear();
    load();
    emit changed();
    for (const Note &n : m_notes)
        if (before.contains(n.id) && before.value(n.id) != n.modified)
            emit noteChanged(n.id);
}

QString Store::path(const QString &id) const
{
    return m_dir + QLatin1Char('/') + id + QStringLiteral(".html");
}

QString Store::attachmentDir(const QString &id) const
{
    return m_dir + QLatin1Char('/') + id;
}

void Store::load()
{
    QFile f(m_dir + QStringLiteral("/notes.json"));
    if (f.open(QIODevice::ReadOnly)) {
        m_written = f.readAll();
        const QJsonObject root = QJsonDocument::fromJson(m_written).object();
        for (const QJsonValue &v : root.value(QStringLiteral("folders")).toArray())
            m_folders << v.toString();
        for (const QJsonValue &v : root.value(QStringLiteral("notes")).toArray()) {
            const QJsonObject o = v.toObject();
            Note n;
            n.id = o.value(QStringLiteral("id")).toString();
            if (n.id.isEmpty() || !QFile::exists(path(n.id)))
                continue;
            n.folder = o.value(QStringLiteral("folder")).toString();
            n.created = QDateTime::fromString(o.value(QStringLiteral("created")).toString(), Qt::ISODate);
            n.modified = QDateTime::fromString(o.value(QStringLiteral("modified")).toString(), Qt::ISODate);
            n.title = o.value(QStringLiteral("title")).toString();
            n.plain = o.value(QStringLiteral("text")).toString();
            n.hasAttachments = o.value(QStringLiteral("attachments")).toBool();
            m_notes << n;
        }
    }
    if (m_folders.isEmpty())
        m_folders << tr("Notes");
    for (Note &n : m_notes)
        if (!m_folders.contains(n.folder))
            n.folder = m_folders.first();
    const QFileInfoList files = QDir(m_dir).entryInfoList({QStringLiteral("*.html")}, QDir::Files);
    bool added = false;
    for (const QFileInfo &fi : files) {
        const QString id = fi.completeBaseName();
        if (note(id))
            continue;
        QFile hf(fi.absoluteFilePath());
        if (!hf.open(QIODevice::ReadOnly))
            continue;
        QTextDocument doc;
        doc.setHtml(QString::fromUtf8(hf.readAll()));
        Note n;
        n.id = id;
        n.folder = m_folders.first();
        n.created = fi.birthTime().isValid() ? fi.birthTime() : fi.lastModified();
        n.modified = fi.lastModified();
        n.plain = doc.toPlainText();
        n.title = titleOf(n.plain);
        m_notes << n;
        added = true;
    }
    if (added)
        saveIndex();
}

void Store::saveIndex() const
{
    QJsonArray folders, notes;
    for (const QString &f : m_folders)
        folders << f;
    for (const Note &n : m_notes) {
        QJsonObject o;
        o.insert(QStringLiteral("id"), n.id);
        o.insert(QStringLiteral("folder"), n.folder);
        o.insert(QStringLiteral("created"), n.created.toString(Qt::ISODate));
        o.insert(QStringLiteral("modified"), n.modified.toString(Qt::ISODate));
        o.insert(QStringLiteral("title"), n.title);
        o.insert(QStringLiteral("text"), n.plain);
        if (n.hasAttachments)
            o.insert(QStringLiteral("attachments"), true);
        notes << o;
    }
    QJsonObject root;
    root.insert(QStringLiteral("folders"), folders);
    root.insert(QStringLiteral("notes"), notes);
    QSaveFile f(m_dir + QStringLiteral("/notes.json"));
    if (f.open(QIODevice::WriteOnly)) {
        m_written = QJsonDocument(root).toJson(QJsonDocument::Indented);
        f.write(m_written);
        f.commit();
    }
}

QString Store::titleOf(const QString &plain)
{
    for (QString l : plain.split(QRegularExpression(QStringLiteral("[\\n\\x{2029}\\x{2028}]")))) {
        l = l.trimmed();
        if (l.startsWith(Box) || l.startsWith(Checked))
            l = l.mid(1).trimmed();
        l.remove(QChar::ObjectReplacementCharacter);
        if (!l.isEmpty())
            return l.left(120);
    }
    return tr("New Note");
}

QList<Note> Store::notes(const QString &folder) const
{
    QList<Note> out;
    for (const Note &n : m_notes)
        if (folder.isEmpty() || n.folder == folder)
            out << n;
    return out;
}

const Note *Store::note(const QString &id) const
{
    for (const Note &n : m_notes)
        if (n.id == id)
            return &n;
    return nullptr;
}

QString Store::html(const QString &id) const
{
    QFile f(path(id));
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

QList<ToDo> Store::todos() const
{
    QList<ToDo> out;
    QList<Note> sorted = m_notes;
    std::sort(sorted.begin(), sorted.end(), [](const Note &a, const Note &b) { return a.created < b.created; });
    for (const Note &n : sorted) {
        const QStringList lines = n.plain.split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i) {
            const QString l = lines[i];
            if (l.startsWith(Box) || l.startsWith(Checked)) {
                ToDo t;
                t.note = n.id;
                t.line = i;
                t.text = l.mid(1).trimmed();
                t.done = l.startsWith(Checked);
                out << t;
            }
        }
    }
    return out;
}

QString Store::createNote(const QString &folder, const QString &html, const QString &plain)
{
    Note n;
    n.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toUpper();
    n.folder = m_folders.contains(folder) ? folder : defaultFolder();
    n.created = n.modified = QDateTime::currentDateTime();
    n.plain = plain;
    n.title = titleOf(plain);
    QSaveFile f(path(n.id));
    if (f.open(QIODevice::WriteOnly)) {
        f.write(html.toUtf8());
        f.commit();
    }
    m_notes << n;
    saveIndex();
    emit changed();
    return n.id;
}

void Store::saveNote(const QString &id, const QString &html, const QString &plain, bool hasAttachments)
{
    for (Note &n : m_notes) {
        if (n.id != id)
            continue;
        if (n.plain == plain && this->html(id) == html)
            return;
        QSaveFile f(path(id));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(html.toUtf8());
            f.commit();
        }
        n.plain = plain;
        n.title = titleOf(plain);
        n.modified = QDateTime::currentDateTime();
        n.hasAttachments = hasAttachments;
        saveIndex();
        emit changed();
        emit noteChanged(id);
        return;
    }
}

void Store::moveNote(const QString &id, const QString &folder)
{
    for (Note &n : m_notes)
        if (n.id == id && m_folders.contains(folder) && n.folder != folder) {
            n.folder = folder;
            saveIndex();
            emit changed();
        }
}

void Store::removeNote(const QString &id)
{
    for (int i = 0; i < m_notes.size(); ++i) {
        if (m_notes[i].id != id)
            continue;
        if (!QFile::moveToTrash(path(id)))
            QFile::remove(path(id));
        if (QFileInfo::exists(attachmentDir(id)) && !QFile::moveToTrash(attachmentDir(id)))
            QDir(attachmentDir(id)).removeRecursively();
        m_notes.removeAt(i);
        saveIndex();
        emit changed();
        return;
    }
}

void Store::setToDo(const QString &id, int line, bool done)
{
    QTextDocument doc;
    doc.setBaseUrl(QUrl::fromLocalFile(attachmentDir(id) + QLatin1Char('/')));
    doc.setHtml(html(id));
    const QTextBlock b = doc.findBlockByNumber(line);
    if (!b.isValid() || b.text().isEmpty() || (b.text().at(0) != Box && b.text().at(0) != Checked))
        return;
    QTextCursor c(b);
    c.movePosition(QTextCursor::NextCharacter, QTextCursor::KeepAnchor);
    const QTextCharFormat boxFmt = c.charFormat();
    c.insertText(QString(done ? Checked : Box), boxFmt);
    QTextCursor rest(b);
    rest.setPosition(b.position() + 1);
    rest.setPosition(b.position() + b.length() - 1, QTextCursor::KeepAnchor);
    QTextCharFormat f;
    f.setFontStrikeOut(done);
    rest.mergeCharFormat(f);
    const Note *n = note(id);
    saveNote(id, doc.toHtml(), doc.toPlainText(), n && n->hasAttachments);
}

bool Store::addFolder(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty() || m_folders.contains(n))
        return false;
    m_folders << n;
    saveIndex();
    emit changed();
    return true;
}

bool Store::renameFolder(const QString &from, const QString &to)
{
    const QString n = to.trimmed();
    const int i = m_folders.indexOf(from);
    if (i < 0 || n.isEmpty() || m_folders.contains(n))
        return false;
    m_folders[i] = n;
    for (Note &note : m_notes)
        if (note.folder == from)
            note.folder = n;
    saveIndex();
    emit changed();
    return true;
}

void Store::removeFolder(const QString &name)
{
    if (m_folders.size() < 2 || !m_folders.contains(name))
        return;
    const QStringList ids = [&] {
        QStringList l;
        for (const Note &n : m_notes)
            if (n.folder == name)
                l << n.id;
        return l;
    }();
    for (const QString &id : ids)
        removeNote(id);
    m_folders.removeAll(name);
    saveIndex();
    emit changed();
}

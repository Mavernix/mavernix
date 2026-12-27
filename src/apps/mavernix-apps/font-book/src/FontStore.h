#pragma once

#include <QFont>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>

struct Face {
    QString family, style, fullName, file, format;
    int index = 0;
    int weight = 80;
    int slant = 0;
    bool mono = false;
    bool user = false;
    bool enabled = true;
    bool duplicate = false;
    QStringList langs;
};

struct Collection {
    QString name;
    QString rule;
    QStringList added, removed;
};

class FontStore : public QObject {
    Q_OBJECT
public:
    static FontStore &instance();

    void reload();
    const QList<Face> &faces() const { return m_faces; }
    QStringList families() const { return m_families; }
    QList<int> facesOf(const QString &family) const { return m_byFamily.value(family); }
    bool familyEnabled(const QString &family) const;
    bool familyHasDuplicates(const QString &family) const;

    static QStringList libraries();
    QStringList familiesIn(const QString &libraryOrCollection) const;

    QStringList collectionNames() const;
    bool isCollection(const QString &name) const;
    bool isSmart(const QString &name) const;
    QString newCollection(const QString &base);
    void renameCollection(const QString &from, const QString &to);
    void deleteCollection(const QString &name);
    void addToCollection(const QString &name, const QStringList &families);
    void removeFromCollection(const QString &name, const QStringList &families);

    void setEnabled(const QStringList &families, bool on);
    QStringList install(const QStringList &files, bool computer, QString *error);
    bool remove(const QStringList &families, QString *error);
    void resolveDuplicates();

    QFont font(const Face &f, qreal px) const;
    QHash<int, QString> names(const Face &f) const;
    QList<uint> repertoire(const Face &f) const;
    static QList<Face> query(const QString &file);

signals:
    void changed();

private:
    FontStore();
    void loadCollections();
    void saveCollections() const;
    void writeRejectFile() const;
    bool matchesRule(const QString &rule, const QString &family) const;

    QList<Face> m_faces;
    QStringList m_families;
    QHash<QString, QList<int>> m_byFamily;
    QSet<QString> m_disabledFiles;
    QList<Collection> m_collections;
    mutable QHash<QString, QString> m_loaded;
    mutable QHash<QString, QList<uint>> m_repertoire;
};

QString styleOrder(const Face &f);

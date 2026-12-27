#pragma once

#include "Alert.h"

#include <QDialog>
#include <QFileInfo>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class SearchJob;

struct SmartQuery {
    QString name;
    QString root;
    QString text;
    QString kind;
    QString tag;
    int modifiedDays = 0;

    bool isEmpty() const { return text.isEmpty() && kind.isEmpty() && tag.isEmpty() && modifiedDays == 0; }
    QString searchRoot() const;
    bool matches(const QString &path, const QFileInfo &fi) const;
    std::function<bool(const QString &, const QFileInfo &)> matcher() const;

    static QString folder();
    static bool isSmartFolder(const QString &path);
    static SmartQuery load(const QString &path);
    QString saveNew() const;
    bool save(const QString &path) const;

    static QList<QPair<QString, QString>> kinds();
};

class SmartFolderDialog : public MacDialog {
    Q_OBJECT
public:
    SmartFolderDialog(const SmartQuery &start, const QString &here, QWidget *parent);
    ~SmartFolderDialog() override;
    void setFile(const QString &path) { m_file = path; }

signals:
    void saved(const QString &path, bool addedToSidebar);

private:
    SmartQuery query() const;
    void recount();
    void save();

    QString m_here, m_file;
    QLineEdit *m_name;
    QComboBox *m_where;
    QLineEdit *m_text;
    QComboBox *m_kind;
    QComboBox *m_tag;
    QComboBox *m_modified;
    QCheckBox *m_sidebar;
    QLabel *m_count;
    QTimer m_delay;
    QPointer<SearchJob> m_job;
    int m_found = 0;
};

#pragma once

#include "AquaWindow.h"

#include <QPointer>
#include <QTextEdit>

class QListView;
class QStandardItemModel;
class QLabel;
class QTimer;
namespace Aqua {
class SearchField;
class SourceList;
class Segmented;
}

class NotePaper : public QWidget {
    Q_OBJECT
public:
    explicit NotePaper(QWidget *parent = nullptr);
    QTextEdit *editor() const { return m_edit; }
    void setDate(const QDateTime &d);
    QWidget *bottomRow() const { return m_bottom; }

protected:
    void paintEvent(QPaintEvent *e) override;

private:
    void applyColors();
    QTextEdit *m_edit;
    QLabel *m_date;
    QWidget *m_bottom;
};

class NotesWindow : public Aqua::Window {
    Q_OBJECT
public:
    static NotesWindow *instance();
    void newNote();
    void selectNote(const QString &id);
    Q_INVOKABLE void devShow(const QString &what);

protected:
    void closeEvent(QCloseEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    NotesWindow();
    void buildToolbar();
    void buildMenus();
    void fillFolders();
    void fillList();
    void showNote(const QString &id);
    void saveNow();
    void deleteNote();
    void newFolder();
    void renameFolder();
    void deleteFolder();
    void setFoldersShown(bool on);
    void insertChecklist();
    void insertTable();
    void insertPicture();
    void shareMenu(const QPoint &at);
    void printNote();
    void formatHeading();
    QString currentFolder() const;

    bool m_moj = false;
    int m_design = 0;
    Aqua::SourceList *m_folders;
    QWidget *m_folderPane;
    QListView *m_list;
    QStandardItemModel *m_model;
    Aqua::SearchField *m_search;
    NotePaper *m_paper = nullptr;
    void alignToolbar();
    class QSplitter *m_split = nullptr;
    QWidget *m_listPane = nullptr;
    QWidget *m_tbLead = nullptr, *m_tbGap = nullptr, *m_tbFirst = nullptr, *m_tbMid = nullptr;
    QString m_folder;
    QString m_note;
    QTimer *m_save;
    bool m_loading = false;
    bool m_filling = false;
};

#pragma once

#include "AquaWindow.h"

#include <QHash>
#include <QPointer>
#include <functional>

class QAction;
class QStandardItem;
class QMenuBar;
class QSplitter;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;
class QTextBrowser;
class Paper;
class Account;
class MessageView;
struct MessageInfo;
namespace Aqua {
class SearchField;
class SourceList;
class ToolItem;
}

class MailWindow : public Aqua::Window {
    Q_OBJECT
public:
    struct Ref {
        QString account;
        QByteArray mailbox;
        quint32 uid = 0;
    };
    static MailWindow *instance();
    Q_INVOKABLE void devShow(const QString &what);
    void newNote(const QString &html = QString(), const QString &plain = QString());
    void importFiles(const QStringList &files);
    void openInWindow(const QString &id);
    void selectNote(const QString &id);
    void newMessage();
    void getMail();
    void showAccounts();

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    MailWindow();
    void buildToolbar();
    void addSearch(QHBoxLayout *tl, const QString &label, int width);
    void buildToolbarMavericks();
    void fillFavorites();
    void selectSource(const QString &id);
    void setSidebarShown(bool on);
    void buildMenus();
    void fillSources();
    void fillList();
    void fillToDos();
    void showSelected();
    void updateStatus();
    QString currentSource() const;
    QString currentFolder() const;
    QStringList selectedNotes() const;
    void deleteSelected();
    void newFolder();
    void renameFolder();
    void deleteFolder();
    void listContextMenu(const QPoint &pos);

    void buildMailPage();
    void fillMailSources(QStandardItem *&current);
    void fillMessages();
    void showMessage();
    QList<Ref> selectedMessages() const;
    QList<QPair<Account *, QByteArray>> sourceMailboxes() const;
    bool mailSource() const;
    void deleteMessages();
    void junkMessages();
    void archiveMessages();
    void fillMoveMenu(QMenu *menu);
    void reply(int how);
    void markMessages(const QByteArray &flag, int on);
    void moveMessages(const QString &account, const QByteArray &target);
    void mailContextMenu(const QPoint &pos);
    void newMailbox();
    void deleteMailbox();
    void eraseDeleted();
    void updateMailStatus();
    void saveAttachments();

    QTreeWidget *m_mail = nullptr;
    class FavoritesBar *m_favorites = nullptr;
    bool m_mav = false;
    MessageView *m_viewer = nullptr;
    QSplitter *m_mailSplit = nullptr;
    QTimer *m_check = nullptr;
    Ref m_shown;
    bool m_mailBusy = false;

    Aqua::SourceList *m_sources;
    QStackedWidget *m_stack;
    QSplitter *m_split, *m_vsplit;
    QTreeWidget *m_list, *m_todos;
    Paper *m_paper;
    Aqua::SearchField *m_search;
    QHash<QString, Aqua::ToolItem *> m_tools;
    QString m_source = QStringLiteral("all");
    bool m_filling = false;
    int m_sortColumn = 2;
    Qt::SortOrder m_sortOrder = Qt::DescendingOrder;
};

class NoteWindow : public Aqua::Window {
    Q_OBJECT
public:
    static NoteWindow *open(const QString &id);
    QString noteId() const;

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    explicit NoteWindow(const QString &id);
    Paper *m_paper;
};

namespace NotesUi {
QIcon icon(const QString &name);
QIcon mailIcon(const QString &name);
Aqua::ToolItem *toolButton(const QIcon &icon, const QString &label, QObject *context, const std::function<void()> &fn);
Aqua::ToolItem *toolGroup(const QStringList &icons, const QStringList &labels, QObject *context,
                          const QList<std::function<void()>> &fns);
void addEditFormatMenus(QMenuBar *bar, QWidget *window, const std::function<Paper *()> &paper);
void sendByMail(Paper *paper, QWidget *window);
void print(Paper *paper, QWidget *window);
void exportNote(Paper *paper, QWidget *window);
void showFonts();
void showColors();
QString helpHtml();
QString shortTime(const QTime &t);
}

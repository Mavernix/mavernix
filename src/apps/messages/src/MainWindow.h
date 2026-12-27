#pragma once

#include <QPointer>
#include <QWidget>

class TitleBar;
class Sidebar;
class ChatView;
class Composer;
class DetailsPanel;
class SignInSheet;
class Notifier;
class BuddyList;
class QMenuBar;
class QSplitter;
class QListWidget;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    struct Options {
        bool shadow = true;
        bool systemFrame = false;
    };
    explicit MainWindow(const Options &opts, QWidget *parent = nullptr);
    void openChannel(const QString &channelId);
    void showSignIn(bool show);
    void startDemo();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void changeEvent(QEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void closeEvent(QCloseEvent *) override;

private:
    void buildMenus();
    void updateTitle();
    void updateHeader();
    void applyMargins();
    void showProfile(const QString &userId, const QPoint &at);
    void newMessage();
    void runSearch();
    void incoming(const QString &channelId, const QString &messageId, bool mentioned);
    Qt::Edges edgesAt(const QPoint &p) const;

    Options m_opts;
    QWidget *m_frame;
    TitleBar *m_title;
    QSplitter *m_split;
    Sidebar *m_sidebar;
    QWidget *m_right;
    ChatView *m_chat;
    Composer *m_composer;
    DetailsPanel *m_details;
    SignInSheet *m_signIn;
    Notifier *m_notifier;
    QMenuBar *m_menuBar = nullptr;
    QPointer<BuddyList> m_buddies;
    QListWidget *m_results = nullptr;
    QString m_channel;
};

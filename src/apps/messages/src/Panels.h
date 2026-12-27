#pragma once

#include "Types.h"

#include <QAbstractScrollArea>
#include <QDialog>
#include <QWidget>

class QLineEdit;
class QLabel;
class QPushButton;
class QCheckBox;
class Segmented;

class DetailsPanel : public QWidget {
    Q_OBJECT
public:
    enum Tab { Members, Pins };
    explicit DetailsPanel(QWidget *parent = nullptr);
    void setChannel(const QString &channelId);
    void setTab(Tab t);
    Tab tab() const { return m_tab; }

signals:
    void userClicked(const QString &userId, const QPoint &globalPos);
    void pinClicked(const QString &messageId);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    class List;
    void reload();
    Segmented *m_tabs;
    List *m_list;
    QString m_channel;
    Tab m_tab = Members;
    QVector<Message> m_pins;
};

class ProfileCard : public QWidget {
    Q_OBJECT
public:
    ProfileCard(const QString &userId, const QString &guildId, QWidget *parent = nullptr);
    void popup(const QPoint &at);

signals:
    void messageRequested(const QString &userId);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QString m_user, m_guild;
    QLabel *m_bio;
};

class BuddyList : public QWidget {
    Q_OBJECT
public:
    explicit BuddyList(QWidget *parent = nullptr);

signals:
    void messageRequested(const QString &userId);

protected:
    void paintEvent(QPaintEvent *) override;

private:
    class View;
    View *m_view;
    QLineEdit *m_add;
};

class ImageViewer : public QWidget {
    Q_OBJECT
public:
    ImageViewer(const QString &preview, const QString &original, QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;

private:
    QString m_preview, m_original;
};

class SignInSheet : public QWidget {
    Q_OBJECT
public:
    explicit SignInSheet(QWidget *parent = nullptr);
    void showError(const QString &text);
    void reset();

signals:
    void signedIn(const QString &token, bool remember);
    void demoRequested();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    void place();
    void setTokenMode(bool on);
    void submit();
    QWidget *m_panel;
    QLineEdit *m_login, *m_password, *m_token, *m_code;
    QLabel *m_error, *m_title, *m_note;
    QPushButton *m_go, *m_switch;
    QCheckBox *m_remember;
    QString m_ticket;
    bool m_tokenMode = false;
};

class PreferencesDialog : public QDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(QWidget *parent = nullptr);
};

namespace Prefs {
bool notifications();
bool sounds();
bool linkPreviews();
}

#pragma once

#include "AquaWindow.h"
#include "Mime.h"
#include "OAuth.h"

#include <QHash>
#include <QTextBrowser>
#include <QUrl>

class QComboBox;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QTextEdit;
class QLabel;
class Account;

class MessageView : public QTextBrowser {
    Q_OBJECT
public:
    explicit MessageView(QWidget *parent = nullptr);
    void showMessage(const Mime::Message &m, bool sentMailbox = false);
    void showText(const QString &text);
    void clearMessage();
    const Mime::Message &message() const { return m_msg; }
    bool hasMessage() const { return m_has; }
    void saveAttachment(int i);
    void saveAll();

protected:
    QVariant loadResource(int type, const QUrl &name) override;

private:
    void render();
    void loadRemote();

    Mime::Message m_msg;
    bool m_has = false;
    bool m_sent = false;
    bool m_remoteAllowed = false;
    bool m_hasRemote = false;
    QHash<QUrl, QByteArray> m_remote;
    QNetworkAccessManager *m_net = nullptr;
};

class ComposeWindow : public Aqua::Window {
    Q_OBJECT
public:
    struct Draft {
        QString to, cc, bcc, subject, body;
        QList<Mime::Attachment> attachments;
        QByteArray inReplyTo, references;
        QString account;
        bool quoteHtml = false;
        QString html;
    };
    static ComposeWindow *open(const Draft &d);

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    explicit ComposeWindow(const Draft &d);
    void send();
    void saveDraft(bool quiet = false);
    void attach(const QStringList &files);
    void refreshAttachments();
    Mime::Outgoing outgoing(QString *error) const;
    Account *account() const;
    void updateTitle();

    QComboBox *m_from;
    QLineEdit *m_to, *m_cc, *m_bcc, *m_subject;
    QWidget *m_bccRow;
    QTextEdit *m_body;
    QListWidget *m_attachList;
    QList<Mime::Attachment> m_attachments;
    QByteArray m_inReplyTo, m_references;
    bool m_sent = false;
    bool m_dirty = false;
    QString m_html;
};

struct AccountInfo;

class AccountsWindow : public Aqua::Window {
    Q_OBJECT
public:
    static AccountsWindow *instance();
    void startNew();

private:
    AccountsWindow();
    void chooseProvider();
    void signInOnline(const QStringList &providers, const QString &name);
    void addOnline(const OAuth::OnlineAccount &oa);
    void simpleSignIn(const QString &provider);
    void addChecked(const AccountInfo &info);
    void selectId(const QString &id);
    void clearForm();
    void fill();
    void load(int row);
    void store();

    QListWidget *m_list;
    QWidget *m_form;
    QLineEdit *m_desc, *m_name, *m_email;
    QLineEdit *m_imapHost, *m_imapUser, *m_imapPass, *m_imapPort;
    QComboBox *m_imapSec;
    QLineEdit *m_smtpHost, *m_smtpUser, *m_smtpPass, *m_smtpPort;
    QComboBox *m_smtpSec;
    QLabel *m_note;
    QString m_id;
    bool m_loading = false;
};

#pragma once

#include <QHash>
#include <QPlainTextEdit>
#include <QWidget>

class QListWidget;
class ComposerEdit;

class Composer : public QWidget {
    Q_OBJECT
public:
    explicit Composer(QWidget *parent = nullptr);
    void setChannel(const QString &channelId);
    void startReply(const QString &messageId);
    void startEdit(const QString &messageId);
    void attachFiles(const QStringList &paths);
    void wrapSelection(const QString &marker);
    void focusField();
    QPlainTextEdit *field() const;

signals:
    void heightChanged();
    void editLastRequested();
    void escapePressed();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    friend class ComposerEdit;
    void relayout();
    void send();
    void cancelBanner();
    void updateCompletion();
    void acceptCompletion();
    QString expandMentions(const QString &text) const;
    QRect fieldRect() const;
    QRect smileyRect() const;
    QRect clipRect() const;
    QRect bannerRect() const;
    QRect bannerClose() const;
    QRect chipRect(int i) const;
    int bannerHeight() const;
    int chipsHeight() const;

    ComposerEdit *m_edit;
    QListWidget *m_popup;
    QString m_channel;
    QString m_replyTo, m_editing;
    bool m_mentionReply = true;
    QStringList m_files;
    QHash<QString, QString> m_drafts;
    QHash<QString, QString> m_names;
    int m_completeStart = -1;
    bool m_canSend = true;
};

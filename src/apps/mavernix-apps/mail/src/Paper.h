#pragma once

#include <QPointer>
#include <QTextEdit>
#include <QTimer>

class Paper : public QTextEdit {
    Q_OBJECT
public:
    explicit Paper(QWidget *parent = nullptr);
    ~Paper() override;

    static Paper *active();
    static QString handFamily();
    static QColor paperColor();
    static QColor ruleColor();
    static QColor paperBottomColor();
    static QColor marginColor();
    static QColor inkColor();

    void setNote(const QString &id);
    QString noteId() const { return m_id; }
    void save();

    void toggleToDo();
    void attachFiles(const QStringList &files);
    void changeSize(int delta);
    void setTextColor(const QColor &c);
    void setFamily(const QString &family, const QString &style = QString());
    void setPointSize(qreal px);
    QString mailText() const;

signals:
    void activated(Paper *p);
    void formatChanged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    bool canInsertFromMimeData(const QMimeData *source) const override;
    void insertFromMimeData(const QMimeData *source) override;
    QVariant loadResource(int type, const QUrl &name) override;

private:
    void normalize();
    void setToDo(const QTextBlock &b, bool on);
    void setDone(const QTextBlock &b, bool done);
    QRectF boxRect(const QTextBlock &b) const;
    bool isToDo(const QTextBlock &b) const;
    QString addAttachment(const QString &file, bool *isImage);
    void insertImage(const QImage &img, const QString &name);
    void applyTheme();

    QString m_id;
    QTimer m_saveTimer;
    bool m_loading = false;
    bool m_normalizing = false;
    bool m_saving = false;
    QString m_pressAnchor;
};

#pragma once

#include "AquaWindow.h"

#include <QList>
#include <QPointer>
#include <QTimer>

class QTextEdit;
class StickyBody;

class Sticky : public Aqua::Window {
    Q_OBJECT
public:
    explicit Sticky(const QString &id = QString());
    static int colorCount();
    static QString colorName(int i);
    static QColor bodyColor(int i);
    static QColor barColor(int i);
    static QIcon colorIcon(int i, int size = 16);

    QString id() const { return m_id; }
    QTextEdit *editor() const { return m_edit; }
    int color() const { return m_color; }
    void setColor(int c);
    bool floating() const { return m_floating; }
    void setFloating(bool on);
    bool translucent() const { return m_translucent; }
    void setTranslucent(bool on);
    bool collapsed() const { return m_collapsed; }
    void setCollapsed(bool on);
    void zoom();
    QString firstLine() const;
    QRect noteGeometry() const;
    void setNoteGeometry(const QRect &r);
    void closeNote();

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void contextMenuEvent(QContextMenuEvent *e) override;

private:
    friend class StickyBody;
    void buildMenus();
    void updateMenus();
    QMenu *contextMenu();

    QString m_id;
    StickyBody *m_body;
    QTextEdit *m_edit;
    int m_color = 0;
    bool m_floating = false;
    bool m_translucent = false;
    bool m_collapsed = false;
    QRect m_unzoomed;
    int m_expandedHeight = 0;
    bool m_closing = false;
    QList<QAction *> m_colorActions;
    QAction *m_floatAction = nullptr;
    QAction *m_translucentAction = nullptr;
};

class Stickies : public QObject {
    Q_OBJECT
public:
    static Stickies &instance();
    void load();
    void save();
    void scheduleSave();
    Sticky *newNote(const QString &html = QString(), const QString &plain = QString());
    void remove(Sticky *s);
    void importFile(const QString &path);
    void bringAllForward();
    QList<Sticky *> notes() const;
    int defaultColor() const;
    void useAsDefault(Sticky *s);

private:
    Stickies();
    QList<QPointer<Sticky>> m_notes;
    QTimer m_saveTimer;
    bool m_loading = false;
};

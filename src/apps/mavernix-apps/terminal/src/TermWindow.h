#pragma once

#include "AquaWindow.h"
#include "Profiles.h"

#include <QHash>
#include <QPointer>

class QAction;
class QStackedWidget;
class TermView;

class TabStrip : public QWidget {
    Q_OBJECT
public:
    explicit TabStrip(QWidget *parent = nullptr);
    void setTabs(const QStringList &titles, int current, const QList<bool> &bells);
    QSize sizeHint() const override { return {200, 23}; }

signals:
    void activated(int index);
    void closeRequested(int index);
    void newTabRequested();

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QRectF tabRect(int i) const;
    QRectF closeRect(int i) const;
    QRectF plusRect() const;
    QStringList m_titles;
    QList<bool> m_bells;
    int m_current = 0;
    int m_hover = -1;
    bool m_hoverClose = false;
    int m_pressClose = -1;
};

class TermWindow : public Aqua::Window {
    Q_OBJECT
public:
    explicit TermWindow(const QString &profile = QString(), const QString &dir = QString(), const QString &command = QString());
    ~TermWindow() override;

    static TermWindow *active();
    static QList<TermWindow *> all();

    TermView *current() const;
    QList<TermView *> views() const;
    TermView *addTab(const QString &profile = QString(), const QString &dir = QString(), const QString &command = QString());
    void closeTab(TermView *v, bool ask = true);
    void selectTab(int index);
    void showTabBar(bool on);
    void fitToGrid();

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    void buildMenus();
    void updateTitle();
    void updateTabs();
    void updateMenus();
    bool confirmTerminate(const QList<TermView *> &views, const QString &what);
    void moveTabToNewWindow();
    void mergeAllWindows();
    void saveText();
    void printText();
    void editTitle();
    void newCommand();
    void newRemoteConnection();

    TabStrip *m_tabs;
    QStackedWidget *m_stack;
    bool m_tabBarForced = false;
    QHash<QString, QAction *> m_act;
};

class Inspector : public Aqua::Panel {
    Q_OBJECT
public:
    static Inspector *instance();
    void follow(TermWindow *w);

private:
    Inspector();
    void refresh();
    QPointer<TermWindow> m_window;
    class QLineEdit *m_title;
    class QListWidget *m_procs;
    class QSpinBox *m_cols, *m_rows;
    class QListWidget *m_profiles;
    class QTabWidget *m_tabsWidget;
    class QTimer *m_timer;
};

class TermFindPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static TermFindPanel *instance();
    void showPanel();
    void findNext(bool backwards);
    void useSelection();

private:
    TermFindPanel();
    class QLineEdit *m_field;
    class QCheckBox *m_case;
    class QLabel *m_status;
};

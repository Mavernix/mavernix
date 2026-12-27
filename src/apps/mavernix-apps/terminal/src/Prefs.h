#pragma once

#include "AquaWindow.h"
#include "Profiles.h"

#include <QPointer>

class QListWidget;
class QStackedWidget;
namespace Aqua {
class ToolItem;
}

namespace Prefs {
bool newTabsSameSettings();
bool newTabsSameDirectory();
int promptOnClose();
}

class ColorWell : public QWidget {
    Q_OBJECT
public:
    explicit ColorWell(QWidget *parent = nullptr);
    void setColor(const QColor &c);
    QColor color() const { return m_color; }
    QSize sizeHint() const override { return {44, 23}; }

signals:
    void colorChanged(const QColor &c);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;

private:
    QColor m_color;
};

class PrefsWindow : public Aqua::Window {
    Q_OBJECT
public:
    static void showPrefs();

private:
    PrefsWindow();
    QWidget *startupPane();
    QWidget *settingsPane();
    QWidget *groupsPane();
    QWidget *encodingsPane();
    void selectPane(int i);
    void loadProfile(const QString &name);
    void store();
    void refreshList();

    QStackedWidget *m_panes;
    QList<Aqua::ToolItem *> m_items;
    QListWidget *m_list;
    Profile m_edit;
    bool m_loading = false;
    std::function<void()> m_fill;
};

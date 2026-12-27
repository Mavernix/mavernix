#pragma once

#include "AquaWindow.h"
#include "PageView.h"

#include <QHash>
#include <QPointer>

class QAction;
class QLabel;
class QListWidget;
class QStackedWidget;
namespace Aqua {
class Segmented;
class SearchField;
class ToolItem;
}

class PreviewWindow : public Aqua::Window {
    Q_OBJECT
public:
    static PreviewWindow *open(const QStringList &paths, QWidget *alertParent = nullptr);
    static PreviewWindow *active();
    static QList<PreviewWindow *> all();
    static void showOpenPanel(QWidget *parent);
    ~PreviewWindow() override;

    PageView *view() const { return m_view; }
    Document *document() const { return m_doc; }
    Q_INVOKABLE void devShow(const QString &what);

protected:
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;

private:
    explicit PreviewWindow(Document *doc);
    void buildToolbar();
    void buildToolbarMavericks();
    void buildMenus();
    void buildSidebar();
    void refreshThumbnails();
    void updateTitle();
    void updateMenus();
    void search(const QString &text);
    void saveAs();
    bool saveImages();
    void print();
    void copy();
    void crop();
    void adjustSize();
    void adjustColor();
    void showInspector();
    void slideshow();
    void goToPageDialog();
    void toggleSidebar();

    Document *m_doc;
    PageView *m_view;
    QWidget *m_sidebar;
    QStackedWidget *m_sideStack;
    QListWidget *m_thumbs;
    QListWidget *m_results;
    QLabel *m_resultCount;
    Aqua::Segmented *m_nav, *m_zoom, *m_tools;
    Aqua::SearchField *m_search = nullptr;
    Aqua::ToolItem *m_searchItem = nullptr;
    QList<QPair<int, QRectF>> m_hits;
    int m_hit = -1;
    QHash<QString, QAction *> m_act;
};

class InspectorPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static InspectorPanel *instance();
    void follow(PreviewWindow *w);

private:
    InspectorPanel();
    QPointer<PreviewWindow> m_window;
    QWidget *m_body;
};

class Slideshow : public QWidget {
    Q_OBJECT
public:
    Slideshow(Document *doc, int start);

protected:
    void paintEvent(QPaintEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;

private:
    void go(int i);
    QPointer<Document> m_doc;
    int m_index;
    QImage m_image;
};

#pragma once

#include "AquaWindow.h"
#include "FontStore.h"

#include <QHash>
#include <QPointer>
#include <QWidget>

#include <memory>

class QAction;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QScrollArea;
class QSlider;
class QStackedWidget;
class QTextLayout;
class QTreeWidget;
class QTreeWidgetItem;
class QSplitter;
namespace Aqua {
class SearchField;
class Segmented;
class GradientButton;
class PopUp;
}

class SampleView : public QWidget {
    Q_OBJECT
public:
    enum Mode { Sample, Repertoire, Custom };
    explicit SampleView(QWidget *parent = nullptr);
    void setFaces(const QList<Face> &faces);
    void setMode(Mode m);
    void setPixelSize(qreal px);
    void setShowInfo(bool on);
    void setMarkOff(bool on) { m_markOff = on; }
    void setViewportSize(const QSize &s);
    qreal effectiveSize() const { return m_used; }
    void paintTo(QPainter &p, int width, bool forPrint);
    int contentHeight(int width);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    struct Block {
        Face face;
        QFont font;
        QString label;
        QList<std::shared_ptr<QTextLayout>> lines;
        QList<QPair<QString, QString>> info;
        qreal top = 0, height = 0, infoTop = 0;
    };
    void relayout(int width);
    QString sampleFor(const Face &f) const;

    QList<Face> m_faces;
    QList<Block> m_blocks;
    Mode m_mode = Sample;
    qreal m_px = 0, m_used = 24;
    bool m_info = false;
    bool m_markOff = true;
    QSize m_viewport;
    int m_laidWidth = -1;
    QList<uint> m_chars;
    int m_cell = 48, m_cols = 1;
};

class FontBook : public Aqua::Window {
    Q_OBJECT
public:
    static FontBook *instance();
    void selectFamily(const QString &family);
    void showInstallPanel();
    void validate(const QStringList &files, bool forInstall);
    Q_INVOKABLE void devShow(const QString &what);

protected:
    void closeEvent(QCloseEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    FontBook();
    void buildMenus();
    void fillCollections();
    void fillFonts();
    void updatePreview();
    void updateMenus();
    void updateBottomSpacer();
    QStringList selectedFamilies() const;
    QString currentCollection() const;
    void toggleEnabled();
    void removeSelected();
    void newCollection();
    void exportCollection();
    void print();
    void setSize(const QString &text);
    void setMode(SampleView::Mode m);
    void showInFileManager();
    void showPrefs();
    void fontContextMenu(const QPoint &pos);
    void collectionContextMenu(const QPoint &pos);

    QSplitter *m_split;
    QTreeWidget *m_collections;
    QTreeWidget *m_fonts;
    QStackedWidget *m_previewStack;
    QScrollArea *m_scroll;
    SampleView *m_sample;
    QPlainTextEdit *m_custom;
    QSlider *m_slider;
    QComboBox *m_size;
    Aqua::SearchField *m_search;
    QWidget *m_spacer;
    Aqua::GradientButton *m_addColl, *m_addFont, *m_enable;
    QHash<QString, QAction *> m_act;
    QLabel *m_faceStatus = nullptr;
    QLabel *m_count = nullptr;
    QLabel *m_faceLock = nullptr;
    SampleView::Mode m_mode = SampleView::Sample;
    Aqua::Segmented *m_modeSeg = nullptr;
    bool m_info = false;
};

class InstallWindow : public Aqua::Window {
    Q_OBJECT
public:
    explicit InstallWindow(const QString &file);

private:
    void showFace(int i);
    QString m_file;
    QList<Face> m_faces;
    SampleView *m_sample;
    QLabel *m_status;
};

class ValidationWindow : public Aqua::Window {
    Q_OBJECT
public:
    ValidationWindow(const QStringList &files, bool forInstall);

private:
    void run();
    void refilter();
    QStringList m_files;
    QTreeWidget *m_list;
    Aqua::PopUp *m_filter;
    QLabel *m_summary;
};

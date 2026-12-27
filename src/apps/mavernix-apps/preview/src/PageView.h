#pragma once

#include <QAbstractScrollArea>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QThreadPool>

#include <functional>
#include <memory>

class QMovie;

namespace Poppler {
class Document;
}

class Document : public QObject {
    Q_OBJECT
public:
    enum Kind { Pdf, Images };
    ~Document() override;

    static Document *open(const QStringList &paths, QString *error, const std::function<QString()> &password = {});

    Kind kind() const { return m_kind; }
    int count() const;
    QString path(int page = 0) const;
    QStringList paths() const { return m_paths; }
    QString displayName() const;
    QSizeF pageSize(int i) const;
    QImage render(int i, qreal scale) const;
    QString pageLabel(int i) const;
    int rotation(int i) const { return m_rotation.value(i); }

    QImage image(int i) const { return m_images.value(i); }
    void setImage(int i, const QImage &img);
    bool isModified(int i) const { return m_modified.contains(i); }
    bool isModified() const { return !m_modified.isEmpty(); }
    void setSaved(int i) { m_modified.remove(i); emit changed(i); }
    void rotate(int i, int degrees);
    void flip(int i, bool horizontal);
    void crop(int i, const QRectF &rect);
    void removePage(int i);
    void addImages(const QStringList &paths);

    struct Word {
        QRectF box;
        QString text;
        bool spaceAfter = true;
    };
    QList<Word> words(int page) const;
    QList<QRectF> search(int page, const QString &text, bool caseSensitive) const;
    QString pageText(int page) const;
    QHash<QString, QString> info() const;
    Poppler::Document *pdf() const { return m_pdf.get(); }

signals:
    void changed(int page);
    void pagesChanged();
    void frameChanged(int page);

private:
    Document() = default;
    Kind m_kind = Images;
    QStringList m_paths;
    std::unique_ptr<Poppler::Document> m_pdf;
    QList<QImage> m_images;
    QList<QMovie *> m_movies;
    void stopMovie(int i);
    QHash<int, int> m_rotation;
    QSet<int> m_modified;
    mutable QHash<int, QList<Word>> m_words;
};

class PageView : public QAbstractScrollArea {
    Q_OBJECT
public:
    enum Tool { Move, Text, Select };
    enum Display { Continuous, SinglePage, TwoPages };

    explicit PageView(QWidget *parent = nullptr);
    void setDocument(Document *doc);
    Document *document() const { return m_doc; }

    qreal scale() const { return m_scale; }
    void setScale(qreal s);
    void zoomIn();
    void zoomOut();
    void zoomToFit();
    void actualSize();
    void zoomToSelection();
    bool autoFit() const { return m_fit; }

    void setTool(Tool t);
    Tool tool() const { return m_tool; }
    void setDisplay(Display d);
    Display display() const { return m_display; }

    int currentPage() const { return m_current; }
    void goToPage(int i);

    bool hasRectSelection() const { return m_selPage >= 0 && !m_selRect.isEmpty(); }
    int selectionPage() const { return m_selPage; }
    QRectF selectionRect() const { return m_selRect; }
    void clearSelection();
    void selectAll();
    QString selectedText() const;
    QImage selectedImage() const;
    bool hasTextSelection() const { return !m_selWords.isEmpty(); }

    void setHighlights(const QList<QPair<int, QRectF>> &hits, int current);
    void invalidate(int page = -1);

signals:
    void currentPageChanged(int page);
    void scaleChanged(qreal scale);
    void selectionChanged();

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void scrollContentsBy(int dx, int dy) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;

private:
    void relayout();
    QRectF pageRect(int i) const;
    QList<int> visiblePages() const;
    int pageAt(const QPoint &viewportPos, QPointF *pagePos = nullptr) const;
    QPointF toPage(int page, const QPointF &viewportPos) const;
    QRectF fromPage(int page, const QRectF &r) const;
    QRectF rotatedRect(int page, const QRectF &unrotated) const;
    void requestRender(int page);
    void updateCurrent();
    void updateCursor();
    void selectWords(int page, const QPointF &from, const QPointF &to);

    QPointer<Document> m_doc;
    qreal m_scale = 1;
    bool m_fit = true;
    Tool m_tool = Move;
    Display m_display = Continuous;
    QList<QRectF> m_layout;
    QSize m_contentSize;
    int m_current = 0;
    qreal m_dpr = 1;

    QHash<int, QImage> m_cache;
    QHash<int, qreal> m_cacheScale;
    QSet<int> m_pending;
    QThreadPool m_pool;
    int m_generation = 0;

    QPoint m_dragStart;
    QPoint m_scrollStart;
    bool m_dragging = false;
    int m_selPage = -1;
    QRectF m_selRect;
    QPointF m_selAnchor;
    QList<QRectF> m_selWords;
    QString m_selText;
    QList<QPair<int, QRectF>> m_hits;
    int m_hitCurrent = -1;
    int m_wheelAccum = 0;
};

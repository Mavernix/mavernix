#include "PageView.h"

#include "AquaTheme.h"

#include <QApplication>
#include <QFileInfo>
#include <QImageReader>
#include <QMovie>
#include <QKeyEvent>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QTimer>
#include <QTransform>
#include <QWheelEvent>
#include <QtConcurrent/QtConcurrentRun>

#include <poppler-qt6.h>

#include <cmath>

static QMutex &popplerLock()
{
    static QMutex m;
    return m;
}

static qreal screenPtScale()
{
    const QScreen *s = QGuiApplication::primaryScreen();
    return (s ? s->logicalDotsPerInchX() : 96.0) / 72.0;
}

Document::~Document()
{
    QMutexLocker l(&popplerLock());
    m_pdf.reset();
}

Document *Document::open(const QStringList &paths, QString *error, const std::function<QString()> &password)
{
    if (paths.isEmpty())
        return nullptr;
    auto *d = new Document;
    QFile head(paths.first());
    const bool pdf = head.open(QIODevice::ReadOnly) && head.read(5) == "%PDF-";
    if (pdf) {
        d->m_kind = Pdf;
        d->m_paths = {paths.first()};
        d->m_pdf = Poppler::Document::load(paths.first());
        if (!d->m_pdf) {
            if (error)
                *error = tr("The file “%1” could not be opened.").arg(QFileInfo(paths.first()).fileName());
            delete d;
            return nullptr;
        }
        while (d->m_pdf->isLocked()) {
            const QString pw = password ? password() : QString();
            if (pw.isEmpty()) {
                delete d;
                return nullptr;
            }
            d->m_pdf = Poppler::Document::load(paths.first(), pw.toUtf8(), pw.toUtf8());
            if (!d->m_pdf) {
                delete d;
                return nullptr;
            }
        }
        d->m_pdf->setRenderHint(Poppler::Document::Antialiasing);
        d->m_pdf->setRenderHint(Poppler::Document::TextAntialiasing);
        d->m_pdf->setRenderHint(Poppler::Document::TextHinting);
        d->m_pdf->setRenderHint(Poppler::Document::ThinLineSolid);
        return d;
    }
    d->m_kind = Images;
    d->addImages(paths);
    if (d->m_images.isEmpty()) {
        if (error)
            *error = tr("The file “%1” could not be opened.").arg(QFileInfo(paths.first()).fileName());
        delete d;
        return nullptr;
    }
    return d;
}

void Document::addImages(const QStringList &paths)
{
    for (const QString &p : paths) {
        QImageReader r(p);
        r.setAutoTransform(true);
        const bool animated = r.supportsAnimation() && r.imageCount() != 1;
        QImage img = r.read();
        if (img.isNull())
            continue;
        m_paths << p;
        m_images << img;
        QMovie *movie = nullptr;
        if (animated) {
            movie = new QMovie(p, QByteArray(), this);
            if (movie->isValid() && movie->frameCount() != 1) {
                connect(movie, &QMovie::frameChanged, this, [this, movie] {
                    const int i = int(m_movies.indexOf(movie));
                    if (i < 0 || i >= m_images.size())
                        return;
                    const QImage frame = movie->currentImage();
                    if (frame.isNull())
                        return;
                    m_images[i] = frame.convertToFormat(m_images[i].format());
                    emit frameChanged(i);
                });
                movie->start();
            } else {
                delete movie;
                movie = nullptr;
            }
        }
        m_movies << movie;
    }
    emit pagesChanged();
}

int Document::count() const
{
    if (m_kind == Pdf) {
        QMutexLocker l(&popplerLock());
        return m_pdf ? m_pdf->numPages() : 0;
    }
    return int(m_images.size());
}

QString Document::path(int page) const
{
    return m_kind == Pdf ? m_paths.value(0) : m_paths.value(page);
}

QString Document::displayName() const
{
    if (m_kind == Images && m_paths.size() > 1)
        return tr("%1 (%2 documents)").arg(QFileInfo(m_paths.first()).fileName()).arg(m_paths.size());
    return QFileInfo(m_paths.value(0)).fileName();
}

QSizeF Document::pageSize(int i) const
{
    if (m_kind == Images)
        return m_images.value(i).size();
    QMutexLocker l(&popplerLock());
    std::unique_ptr<Poppler::Page> p(m_pdf ? m_pdf->page(i) : nullptr);
    if (!p)
        return {612, 792};
    QSizeF s = p->pageSizeF();
    if (m_rotation.value(i) % 180)
        s.transpose();
    return s;
}

QImage Document::render(int i, qreal pxPerUnit) const
{
    if (m_kind == Images)
        return m_images.value(i);
    QMutexLocker l(&popplerLock());
    std::unique_ptr<Poppler::Page> p(m_pdf ? m_pdf->page(i) : nullptr);
    if (!p)
        return {};
    const int r = m_rotation.value(i);
    const Poppler::Page::Rotation rot = r == 90 ? Poppler::Page::Rotate90 : r == 180 ? Poppler::Page::Rotate180
                                        : r == 270 ? Poppler::Page::Rotate270 : Poppler::Page::Rotate0;
    return p->renderToImage(72 * pxPerUnit, 72 * pxPerUnit, -1, -1, -1, -1, rot);
}

QString Document::pageLabel(int i) const
{
    if (m_kind == Images)
        return QFileInfo(m_paths.value(i)).fileName();
    QMutexLocker l(&popplerLock());
    std::unique_ptr<Poppler::Page> p(m_pdf ? m_pdf->page(i) : nullptr);
    const QString label = p ? p->label() : QString();
    return label.isEmpty() ? QString::number(i + 1) : label;
}

void Document::stopMovie(int i)
{
    if (i < 0 || i >= m_movies.size() || !m_movies[i])
        return;
    m_movies[i]->stop();
    m_movies[i]->deleteLater();
    m_movies[i] = nullptr;
}

void Document::setImage(int i, const QImage &img)
{
    if (i < 0 || i >= m_images.size())
        return;
    stopMovie(i);
    m_images[i] = img;
    m_modified.insert(i);
    emit changed(i);
}

void Document::rotate(int i, int degrees)
{
    if (m_kind == Pdf) {
        m_rotation[i] = ((m_rotation.value(i) + degrees) % 360 + 360) % 360;
        emit changed(i);
        return;
    }
    QTransform t;
    t.rotate(degrees);
    setImage(i, m_images.value(i).transformed(t, Qt::SmoothTransformation));
}

void Document::flip(int i, bool horizontal)
{
    if (m_kind != Images)
        return;
    setImage(i, m_images.value(i).mirrored(horizontal, !horizontal));
}

void Document::crop(int i, const QRectF &rect)
{
    if (m_kind != Images)
        return;
    const QRect r = rect.toAlignedRect().intersected(m_images.value(i).rect());
    if (!r.isEmpty())
        setImage(i, m_images.value(i).copy(r));
}

void Document::removePage(int i)
{
    if (m_kind != Images || i < 0 || i >= m_images.size() || m_images.size() == 1)
        return;
    stopMovie(i);
    m_images.removeAt(i);
    m_paths.removeAt(i);
    if (i < m_movies.size())
        m_movies.removeAt(i);
    QSet<int> mod;
    for (int k : m_modified)
        if (k != i)
            mod.insert(k > i ? k - 1 : k);
    m_modified = mod;
    emit pagesChanged();
}

QList<Document::Word> Document::words(int page) const
{
    if (m_kind != Pdf)
        return {};
    auto it = m_words.constFind(page);
    if (it != m_words.constEnd())
        return *it;
    QList<Word> out;
    {
        QMutexLocker l(&popplerLock());
        std::unique_ptr<Poppler::Page> p(m_pdf ? m_pdf->page(page) : nullptr);
        if (p) {
            const auto boxes = p->textList();
            for (const auto &b : boxes)
                out << Word{b->boundingBox(), b->text(), b->hasSpaceAfter()};
        }
    }
    m_words.insert(page, out);
    return out;
}

QList<QRectF> Document::search(int page, const QString &text, bool caseSensitive) const
{
    if (m_kind != Pdf || text.isEmpty())
        return {};
    QMutexLocker l(&popplerLock());
    std::unique_ptr<Poppler::Page> p(m_pdf ? m_pdf->page(page) : nullptr);
    if (!p)
        return {};
    return p->search(text, caseSensitive ? Poppler::Page::SearchFlags() : Poppler::Page::IgnoreCase);
}

QString Document::pageText(int page) const
{
    QString s;
    for (const Word &w : words(page))
        s += w.text + (w.spaceAfter ? QStringLiteral(" ") : QString());
    return s;
}

QHash<QString, QString> Document::info() const
{
    QHash<QString, QString> out;
    if (m_kind != Pdf)
        return out;
    QMutexLocker l(&popplerLock());
    for (const QString &k : m_pdf->infoKeys())
        out.insert(k, m_pdf->info(k));
    int major = 0, minor = 0;
    const auto v = m_pdf->getPdfVersion();
    major = v.major;
    minor = v.minor;
    out.insert(QStringLiteral("Version"), QStringLiteral("%1.%2").arg(major).arg(minor));
    out.insert(QStringLiteral("Encrypted"), m_pdf->isEncrypted() ? tr("Yes") : tr("No"));
    out.insert(QStringLiteral("Pages"), QString::number(m_pdf->numPages()));
    return out;
}

PageView::PageView(QWidget *parent)
    : QAbstractScrollArea(parent)
{
    m_pool.setMaxThreadCount(1);
    setFrameShape(QFrame::NoFrame);
    viewport()->setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    horizontalScrollBar()->setSingleStep(20);
    verticalScrollBar()->setSingleStep(20);
    m_dpr = devicePixelRatioF();
    connect(&Aqua::Theme::instance(), &Aqua::Theme::changed, viewport(), qOverload<>(&QWidget::update));
}

void PageView::setDocument(Document *doc)
{
    m_doc = doc;
    m_cache.clear();
    m_cacheScale.clear();
    ++m_generation;
    m_current = 0;
    clearSelection();
    m_hits.clear();
    if (doc) {
        connect(doc, &Document::changed, this, [this](int p) {
            invalidate(p);
            relayout();
        });
        connect(doc, &Document::pagesChanged, this, [this] {
            invalidate();
            relayout();
        });
        connect(doc, &Document::frameChanged, this, [this](int p) { invalidate(p); });
    }
    m_fit = true;
    relayout();
    zoomToFit();
    updateCursor();
}

void PageView::invalidate(int page)
{
    ++m_generation;
    if (page < 0) {
        m_cache.clear();
        m_cacheScale.clear();
    } else {
        m_cache.remove(page);
        m_cacheScale.remove(page);
    }
    m_pending.clear();
    viewport()->update();
}

static qreal unitScale(const Document *d)
{
    return d && d->kind() == Document::Pdf ? screenPtScale() : 1.0;
}

void PageView::relayout()
{
    m_layout.clear();
    if (!m_doc) {
        m_contentSize = QSize();
        viewport()->update();
        return;
    }
    const int n = m_doc->count();
    const qreal u = unitScale(m_doc) * m_scale;
    const int gap = m_doc->kind() == Document::Pdf ? 12 : 0;
    const int margin = m_doc->kind() == Document::Pdf ? 12 : 0;
    qreal y = margin, maxW = 0;
    QList<QSizeF> sizes;
    for (int i = 0; i < n; ++i)
        sizes << m_doc->pageSize(i) * u;
    if (m_display == TwoPages && n > 1) {
        for (int i = 0; i < n; i += 2) {
            const QSizeF a = sizes[i];
            const QSizeF b = i + 1 < n ? sizes[i + 1] : QSizeF();
            const qreal rowH = qMax(a.height(), b.height());
            m_layout << QRectF(0, y, a.width(), a.height());
            if (i + 1 < n)
                m_layout << QRectF(a.width() + gap, y, b.width(), b.height());
            maxW = qMax(maxW, a.width() + gap + b.width());
            y += rowH + gap;
        }
    } else {
        for (int i = 0; i < n; ++i) {
            const bool shown = m_display != SinglePage || i == m_current || m_doc->kind() == Document::Images;
            if (m_doc->kind() == Document::Images && i != m_current) {
                m_layout << QRectF();
                continue;
            }
            if (!shown) {
                m_layout << QRectF();
                continue;
            }
            m_layout << QRectF(0, y, sizes[i].width(), sizes[i].height());
            maxW = qMax(maxW, sizes[i].width());
            y += sizes[i].height() + gap;
        }
    }
    const qreal contentW = maxW + 2 * margin;
    const qreal contentH = y - gap + margin;
    const qreal vw = viewport()->width(), vh = viewport()->height();
    const qreal offX = qMax<qreal>(margin, (qMax(vw, contentW) - maxW) / 2);
    const qreal offY = qMax<qreal>(0, (vh - contentH) / 2);
    for (int i = 0; i < m_layout.size(); ++i) {
        if (m_layout[i].isNull())
            continue;
        QRectF r = m_layout[i];
        if (m_display == TwoPages && n > 1) {
            r.translate(offX, offY);
        } else {
            r.moveLeft(offX + (maxW - r.width()) / 2);
            r.translate(0, offY);
        }
        m_layout[i] = r;
    }
    m_contentSize = QSize(qCeil(qMax(contentW, vw)), qCeil(qMax(contentH, vh)));
    horizontalScrollBar()->setRange(0, qMax(0, m_contentSize.width() - int(vw)));
    verticalScrollBar()->setRange(0, qMax(0, m_contentSize.height() - int(vh)));
    horizontalScrollBar()->setPageStep(int(vw));
    verticalScrollBar()->setPageStep(int(vh));
    viewport()->update();
}

QRectF PageView::pageRect(int i) const
{
    return m_layout.value(i);
}

QList<int> PageView::visiblePages() const
{
    QList<int> out;
    const QRectF view(horizontalScrollBar()->value(), verticalScrollBar()->value(), viewport()->width(), viewport()->height());
    for (int i = 0; i < m_layout.size(); ++i)
        if (!m_layout[i].isNull() && m_layout[i].intersects(view))
            out << i;
    return out;
}

void PageView::setScale(qreal s)
{
    s = qBound(0.05, s, 16.0);
    if (qFuzzyCompare(s, m_scale))
        return;
    const QPointF center(horizontalScrollBar()->value() + viewport()->width() / 2.0, verticalScrollBar()->value() + viewport()->height() / 2.0);
    const QSizeF before = m_contentSize;
    m_scale = s;
    relayout();
    if (before.width() > 0 && before.height() > 0) {
        horizontalScrollBar()->setValue(int(center.x() * m_contentSize.width() / before.width() - viewport()->width() / 2.0));
        verticalScrollBar()->setValue(int(center.y() * m_contentSize.height() / before.height() - viewport()->height() / 2.0));
    }
    emit scaleChanged(m_scale);
}

void PageView::zoomIn()
{
    m_fit = false;
    setScale(m_scale * 1.25);
}

void PageView::zoomOut()
{
    m_fit = false;
    setScale(m_scale / 1.25);
}

void PageView::actualSize()
{
    m_fit = false;
    setScale(1.0);
}

void PageView::zoomToFit()
{
    if (!m_doc || m_doc->count() == 0)
        return;
    m_fit = true;
    const qreal u = unitScale(m_doc);
    const QSizeF page = m_doc->pageSize(m_current) * u;
    const qreal vw = viewport()->width() - (m_doc->kind() == Document::Pdf ? 24 + verticalScrollBar()->sizeHint().width() : 0);
    const qreal vh = viewport()->height() - (m_doc->kind() == Document::Pdf ? 24 : 0);
    if (page.isEmpty() || vw <= 0 || vh <= 0)
        return;
    qreal s;
    if (m_doc->kind() == Document::Images) {
        s = qMin(1.0, qMin(vw / page.width(), vh / page.height()));
    } else if (m_display == SinglePage) {
        s = qMin(vw / page.width(), vh / page.height());
    } else if (m_display == TwoPages) {
        s = vw / (page.width() * 2 + 12);
    } else {
        s = vw / page.width();
    }
    const bool keep = m_fit;
    setScale(s);
    m_fit = keep;
}

void PageView::zoomToSelection()
{
    if (!hasRectSelection())
        return;
    const QRectF r = m_selRect;
    const qreal u = unitScale(m_doc);
    const qreal s = qMin(viewport()->width() / (r.width() * u), viewport()->height() / (r.height() * u)) * 0.95;
    m_fit = false;
    setScale(s);
    const QRectF v = fromPage(m_selPage, r);
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() + int(v.center().x() - viewport()->width() / 2.0));
    verticalScrollBar()->setValue(verticalScrollBar()->value() + int(v.center().y() - viewport()->height() / 2.0));
}

void PageView::setTool(Tool t)
{
    m_tool = t;
    updateCursor();
}

void PageView::setDisplay(Display d)
{
    m_display = d;
    relayout();
    if (m_fit)
        zoomToFit();
    goToPage(m_current);
}

void PageView::goToPage(int i)
{
    if (!m_doc || i < 0 || i >= m_doc->count())
        return;
    const bool changed = i != m_current;
    m_current = i;
    if (m_doc->kind() == Document::Images || m_display == SinglePage) {
        clearSelection();
        relayout();
        if (m_fit)
            zoomToFit();
    }
    const QRectF r = pageRect(i);
    if (!r.isNull())
        verticalScrollBar()->setValue(int(r.top()) - (m_doc->kind() == Document::Pdf ? 12 : 0));
    if (changed)
        emit currentPageChanged(i);
    viewport()->update();
}

void PageView::updateCurrent()
{
    if (!m_doc || m_doc->kind() == Document::Images || m_display == SinglePage)
        return;
    const QRectF view(horizontalScrollBar()->value(), verticalScrollBar()->value(), viewport()->width(), viewport()->height());
    int best = m_current;
    qreal bestArea = -1;
    for (int i : visiblePages()) {
        const QRectF in = m_layout[i].intersected(view);
        const qreal a = in.width() * in.height();
        if (a > bestArea) {
            bestArea = a;
            best = i;
        }
    }
    if (best != m_current) {
        m_current = best;
        emit currentPageChanged(best);
    }
}

void PageView::scrollContentsBy(int, int)
{
    updateCurrent();
    viewport()->update();
}

void PageView::resizeEvent(QResizeEvent *)
{
    relayout();
    if (m_fit)
        zoomToFit();
}

void PageView::requestRender(int page)
{
    if (!m_doc || m_doc->kind() != Document::Pdf || m_pending.contains(page))
        return;
    m_pending.insert(page);
    const qreal pxPerUnit = unitScale(m_doc) * m_scale * m_dpr;
    const int gen = m_generation;
    QPointer<Document> doc = m_doc;
    QPointer<PageView> self = this;
    (void)QtConcurrent::run(&m_pool, [doc, self, page, pxPerUnit, gen] {
        if (!doc)
            return;
        QImage img = doc->render(page, pxPerUnit);
        QMetaObject::invokeMethod(qApp, [self, page, img, pxPerUnit, gen] {
            if (!self)
                return;
            self->m_pending.remove(page);
            if (gen != self->m_generation)
                return;
            self->m_cache.insert(page, img);
            self->m_cacheScale.insert(page, pxPerUnit);
            if (self->m_cache.size() > 24) {
                const QList<int> vis = self->visiblePages();
                for (auto it = self->m_cache.begin(); it != self->m_cache.end();) {
                    if (!vis.contains(it.key()) && qAbs(it.key() - page) > 6) {
                        self->m_cacheScale.remove(it.key());
                        it = self->m_cache.erase(it);
                    } else {
                        ++it;
                    }
                }
            }
            self->viewport()->update();
        });
    });
}

QRectF PageView::rotatedRect(int page, const QRectF &r) const
{
    const int rot = m_doc ? m_doc->rotation(page) : 0;
    if (!rot)
        return r;
    QSizeF s = m_doc->pageSize(page);
    if (rot % 180)
        s.transpose();
    const qreal W = s.width(), H = s.height();
    switch (rot) {
    case 90:
        return QRectF(H - r.bottom(), r.left(), r.height(), r.width());
    case 180:
        return QRectF(W - r.right(), H - r.bottom(), r.width(), r.height());
    case 270:
        return QRectF(r.top(), W - r.right(), r.height(), r.width());
    }
    return r;
}

QRectF PageView::fromPage(int page, const QRectF &r) const
{
    const qreal u = unitScale(m_doc) * m_scale;
    const QRectF pr = pageRect(page);
    return QRectF(pr.left() + r.left() * u - horizontalScrollBar()->value(), pr.top() + r.top() * u - verticalScrollBar()->value(),
                  r.width() * u, r.height() * u);
}

QPointF PageView::toPage(int page, const QPointF &vp) const
{
    const qreal u = unitScale(m_doc) * m_scale;
    const QRectF pr = pageRect(page);
    return QPointF((vp.x() + horizontalScrollBar()->value() - pr.left()) / u, (vp.y() + verticalScrollBar()->value() - pr.top()) / u);
}

int PageView::pageAt(const QPoint &vp, QPointF *pagePos) const
{
    const QPointF c(vp.x() + horizontalScrollBar()->value(), vp.y() + verticalScrollBar()->value());
    for (int i = 0; i < m_layout.size(); ++i)
        if (!m_layout[i].isNull() && m_layout[i].adjusted(-6, -6, 6, 6).contains(c)) {
            if (pagePos)
                *pagePos = toPage(i, vp);
            return i;
        }
    return -1;
}

void PageView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    const bool pdf = m_doc && m_doc->kind() == Document::Pdf;
    const Aqua::Colors &c = Aqua::Theme::c();
    p.fillRect(viewport()->rect(), pdf ? (c.dark ? QColor(48, 48, 48) : QColor(128, 128, 128)) : (c.dark ? QColor(30, 30, 30) : c.window));
    if (!m_doc)
        return;
    const qreal u = unitScale(m_doc) * m_scale;
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    for (int i : visiblePages()) {
        const QRectF r = pageRect(i).translated(-horizontalScrollBar()->value(), -verticalScrollBar()->value());
        if (pdf) {
            for (int k = 1; k <= 4; ++k)
                p.fillRect(r.translated(0, k).adjusted(-k / 2.0, 0, k / 2.0, 0), QColor(0, 0, 0, 22 - k * 4));
            p.fillRect(r, Qt::white);
            const QImage img = m_cache.value(i);
            if (!img.isNull())
                p.drawImage(r, img);
            if (img.isNull() || !qFuzzyCompare(m_cacheScale.value(i), unitScale(m_doc) * m_scale * m_dpr))
                requestRender(i);
        } else {
            const QImage img = m_doc->image(i);
            if (m_scale < 1) {
                const QSize want = (QSizeF(img.size()) * m_scale * m_dpr).toSize();
                QImage scaled = m_cache.value(i);
                if (scaled.size() != want || !qFuzzyCompare(m_cacheScale.value(i), m_scale)) {
                    scaled = img.scaled(want, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                    m_cache.insert(i, scaled);
                    m_cacheScale.insert(i, m_scale);
                }
                p.drawImage(r, scaled);
            } else {
                p.setRenderHint(QPainter::SmoothPixmapTransform, m_scale < 2);
                p.drawImage(r, img);
            }
        }
        for (int h = 0; h < m_hits.size(); ++h) {
            if (m_hits[h].first != i)
                continue;
            const QRectF hr = fromPage(i, rotatedRect(i, m_hits[h].second)).adjusted(-1, -1, 1, 1);
            if (h == m_hitCurrent) {
                p.fillRect(hr, QColor(255, 230, 0, 150));
                p.setPen(QPen(QColor(220, 160, 0), 1));
                p.drawRect(hr);
            } else {
                p.fillRect(hr, QColor(255, 255, 0, 70));
            }
        }
        if (i == m_selPage) {
            QColor sel = c.listSel;
            sel.setAlpha(90);
            for (const QRectF &w : m_selWords)
                p.fillRect(fromPage(i, rotatedRect(i, w)), sel);
        }
    }
    if (hasRectSelection()) {
        const QRectF r = fromPage(m_selPage, m_selRect);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.fillRect(r, QColor(255, 255, 255, 30));
        p.setPen(QPen(Qt::white, 1));
        p.drawRect(r);
        QPen dash(Qt::black, 1, Qt::CustomDashLine);
        dash.setDashPattern({4, 4});
        p.setPen(dash);
        p.drawRect(r);
        if (m_dragging) {
            const QString t = QStringLiteral("%1 × %2").arg(qRound(m_selRect.width())).arg(qRound(m_selRect.height()));
            p.setFont(Aqua::Theme::font(11));
            const QRectF tr(r.right() - 90, r.bottom() + 4, 90, 18);
            p.fillRect(tr, QColor(0, 0, 0, 160));
            p.setPen(Qt::white);
            p.drawText(tr, Qt::AlignCenter, t);
        }
    }
    Q_UNUSED(u);
}

void PageView::updateCursor()
{
    if (m_tool == Move)
        viewport()->setCursor(Qt::OpenHandCursor);
    else if (m_tool == Text)
        viewport()->setCursor(Qt::IBeamCursor);
    else
        viewport()->setCursor(Qt::CrossCursor);
}

void PageView::clearSelection()
{
    const bool had = hasRectSelection() || !m_selWords.isEmpty();
    m_selPage = -1;
    m_selRect = QRectF();
    m_selWords.clear();
    m_selText.clear();
    if (had)
        emit selectionChanged();
    viewport()->update();
}

void PageView::selectAll()
{
    if (!m_doc)
        return;
    if (m_doc->kind() == Document::Pdf && m_tool == Text) {
        m_selPage = m_current;
        m_selWords.clear();
        for (const Document::Word &w : m_doc->words(m_current))
            m_selWords << w.box;
        m_selText = m_doc->pageText(m_current);
    } else {
        m_selPage = m_current;
        m_selRect = QRectF(QPointF(0, 0), m_doc->pageSize(m_current));
    }
    emit selectionChanged();
    viewport()->update();
}

void PageView::selectWords(int page, const QPointF &from, const QPointF &to)
{
    auto unrotate = [this, page](QPointF pt) {
        const int rot = m_doc->rotation(page);
        QSizeF s = m_doc->pageSize(page);
        if (rot % 180)
            s.transpose();
        const qreal W = s.width(), H = s.height();
        switch (rot) {
        case 90:
            return QPointF(pt.y(), H - pt.x());
        case 180:
            return QPointF(W - pt.x(), H - pt.y());
        case 270:
            return QPointF(W - pt.y(), pt.x());
        }
        return pt;
    };
    const QPointF a = unrotate(from), b = unrotate(to);
    const QList<Document::Word> words = m_doc->words(page);
    auto nearest = [&](const QPointF &pt) {
        int best = -1;
        qreal bestD = 1e18;
        for (int i = 0; i < words.size(); ++i) {
            const QRectF &r = words[i].box;
            const qreal dx = pt.x() < r.left() ? r.left() - pt.x() : pt.x() > r.right() ? pt.x() - r.right() : 0;
            const qreal dy = pt.y() < r.top() ? r.top() - pt.y() : pt.y() > r.bottom() ? pt.y() - r.bottom() : 0;
            const qreal d = dy * 4 + dx;
            if (d < bestD) {
                bestD = d;
                best = i;
            }
        }
        return best;
    };
    int i0 = nearest(a), i1 = nearest(b);
    m_selWords.clear();
    m_selText.clear();
    if (i0 < 0 || i1 < 0)
        return;
    if (i0 > i1)
        std::swap(i0, i1);
    qreal lastY = words[i0].box.center().y();
    for (int i = i0; i <= i1; ++i) {
        m_selWords << words[i].box;
        if (i > i0 && qAbs(words[i].box.center().y() - lastY) > words[i].box.height() * 0.6)
            m_selText += QLatin1Char('\n');
        lastY = words[i].box.center().y();
        m_selText += words[i].text;
        if (words[i].spaceAfter && i < i1)
            m_selText += QLatin1Char(' ');
    }
    m_selText.replace(QStringLiteral(" \n"), QStringLiteral("\n"));
}

QString PageView::selectedText() const
{
    return m_selText;
}

QImage PageView::selectedImage() const
{
    if (!m_doc || !hasRectSelection())
        return {};
    if (m_doc->kind() == Document::Images)
        return m_doc->image(m_selPage).copy(m_selRect.toAlignedRect());
    const qreal px = unitScale(m_doc) * 2;
    const QImage page = m_doc->render(m_selPage, px);
    return page.copy(QRectF(m_selRect.topLeft() * px, m_selRect.size() * px).toAlignedRect());
}

void PageView::setHighlights(const QList<QPair<int, QRectF>> &hits, int current)
{
    m_hits = hits;
    m_hitCurrent = current;
    if (current >= 0 && current < hits.size()) {
        const int page = hits[current].first;
        if (m_display == SinglePage && page != m_current)
            goToPage(page);
        const QRectF r = fromPage(page, rotatedRect(page, hits[current].second));
        if (!viewport()->rect().contains(r.toRect()))
            verticalScrollBar()->setValue(verticalScrollBar()->value() + int(r.center().y() - viewport()->height() / 2.0));
    }
    viewport()->update();
}

void PageView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    m_dragStart = e->position().toPoint();
    m_scrollStart = QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
    m_dragging = true;
    const bool hand = m_tool == Move || e->button() == Qt::MiddleButton || (e->modifiers() & Qt::AltModifier && m_tool != Move);
    if (hand) {
        viewport()->setCursor(Qt::ClosedHandCursor);
        setProperty("hand", true);
        return;
    }
    setProperty("hand", false);
    QPointF pp;
    const int page = pageAt(e->position().toPoint(), &pp);
    if (page < 0) {
        clearSelection();
        return;
    }
    const QSizeF ps = m_doc->pageSize(page);
    pp = QPointF(qBound(0.0, pp.x(), ps.width()), qBound(0.0, pp.y(), ps.height()));
    if (m_tool == Select && hasRectSelection() && page == m_selPage && m_selRect.contains(pp)) {
        setProperty("moving", true);
        m_selAnchor = pp - m_selRect.topLeft();
        return;
    }
    setProperty("moving", false);
    clearSelection();
    m_selPage = page;
    m_selAnchor = pp;
    if (m_tool == Text && m_doc->kind() == Document::Pdf)
        selectWords(page, pp, pp);
}

void PageView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_dragging || !(e->buttons() & (Qt::LeftButton | Qt::MiddleButton)))
        return;
    if (property("hand").toBool()) {
        const QPoint d = e->position().toPoint() - m_dragStart;
        horizontalScrollBar()->setValue(m_scrollStart.x() - d.x());
        verticalScrollBar()->setValue(m_scrollStart.y() - d.y());
        return;
    }
    if (m_selPage < 0)
        return;
    QPointF pp = toPage(m_selPage, e->position());
    const QSizeF ps = m_doc->pageSize(m_selPage);
    pp = QPointF(qBound(0.0, pp.x(), ps.width()), qBound(0.0, pp.y(), ps.height()));
    if (m_tool == Select) {
        if (property("moving").toBool()) {
            QRectF r = m_selRect;
            r.moveTopLeft(pp - m_selAnchor);
            r.moveLeft(qBound(0.0, r.left(), ps.width() - r.width()));
            r.moveTop(qBound(0.0, r.top(), ps.height() - r.height()));
            m_selRect = r;
        } else {
            QRectF r = QRectF(m_selAnchor, pp).normalized();
            if (e->modifiers() & Qt::ShiftModifier) {
                const qreal side = qMax(r.width(), r.height());
                r.setSize(QSizeF(side, side));
            }
            m_selRect = r;
        }
    } else if (m_tool == Text && m_doc->kind() == Document::Pdf) {
        selectWords(m_selPage, m_selAnchor, pp);
    }
    const QPoint vp = e->position().toPoint();
    if (vp.y() < 0)
        verticalScrollBar()->setValue(verticalScrollBar()->value() - 12);
    else if (vp.y() > viewport()->height())
        verticalScrollBar()->setValue(verticalScrollBar()->value() + 12);
    viewport()->update();
}

void PageView::mouseReleaseEvent(QMouseEvent *)
{
    m_dragging = false;
    updateCursor();
    if (m_tool == Select && m_selRect.width() < 2 && m_selRect.height() < 2)
        m_selRect = QRectF();
    emit selectionChanged();
    viewport()->update();
}

void PageView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (m_tool != Text || !m_doc || m_doc->kind() != Document::Pdf)
        return;
    QPointF pp;
    const int page = pageAt(e->position().toPoint(), &pp);
    if (page < 0)
        return;
    m_selPage = page;
    selectWords(page, pp, pp);
    emit selectionChanged();
    viewport()->update();
}

void PageView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        if (e->angleDelta().y() > 0)
            zoomIn();
        else if (e->angleDelta().y() < 0)
            zoomOut();
        return;
    }
    if (m_doc && (m_doc->kind() == Document::Images || m_display == SinglePage)) {
        QScrollBar *v = verticalScrollBar();
        if (e->angleDelta().y() < 0 && v->value() >= v->maximum() && m_current + 1 < m_doc->count()) {
            if (++m_wheelAccum > 2) {
                m_wheelAccum = 0;
                goToPage(m_current + 1);
            }
            return;
        }
        if (e->angleDelta().y() > 0 && v->value() <= v->minimum() && m_current > 0) {
            if (++m_wheelAccum > 2) {
                m_wheelAccum = 0;
                goToPage(m_current - 1);
            }
            return;
        }
        m_wheelAccum = 0;
    }
    QAbstractScrollArea::wheelEvent(e);
}

void PageView::keyPressEvent(QKeyEvent *e)
{
    if (!m_doc)
        return;
    const bool paged = m_doc->kind() == Document::Images || m_display == SinglePage;
    switch (e->key()) {
    case Qt::Key_Left:
        if (paged || horizontalScrollBar()->maximum() == 0) {
            goToPage(m_current - 1);
            return;
        }
        break;
    case Qt::Key_Right:
        if (paged || horizontalScrollBar()->maximum() == 0) {
            goToPage(m_current + 1);
            return;
        }
        break;
    case Qt::Key_PageDown:
    case Qt::Key_Space:
        if (paged && verticalScrollBar()->value() >= verticalScrollBar()->maximum()) {
            goToPage(m_current + 1);
            return;
        }
        verticalScrollBar()->setValue(verticalScrollBar()->value() + viewport()->height() - 20);
        return;
    case Qt::Key_PageUp:
        if (paged && verticalScrollBar()->value() <= 0) {
            goToPage(m_current - 1);
            return;
        }
        verticalScrollBar()->setValue(verticalScrollBar()->value() - viewport()->height() + 20);
        return;
    case Qt::Key_Home:
        goToPage(0);
        return;
    case Qt::Key_End:
        goToPage(m_doc->count() - 1);
        return;
    case Qt::Key_Escape:
        clearSelection();
        return;
    default:
        break;
    }
    QAbstractScrollArea::keyPressEvent(e);
}

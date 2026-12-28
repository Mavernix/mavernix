#include "ITunes.h"
#include "AquaFileDialog.h"
#include "Cider.h"
#include "DeviceSync.h"
#include "Display.h"
#include "Library.h"
#include "Lyrics.h"
#include "Player.h"
#include "StorePage.h"
#include "Views.h"

#include "AquaApp.h"
#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QListView>
#include <QScrollBar>
#include <QClipboard>
#include <QRegularExpression>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMouseEvent>
#include <QPointer>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>

using namespace Aqua;

static const int IdRole = Qt::UserRole;

class UpNextPopup : public QWidget {
public:
    explicit UpNextPopup(QWidget *parent)
        : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
    {
        setAttribute(Qt::WA_TranslucentBackground);
        setAttribute(Qt::WA_DeleteOnClose);
        setMouseTracking(true);
        m_ids = Player::instance().upNext();
        const int rows = qBound(1, int(m_ids.size()), kVisible);
        setFixedSize(kWidth, kArrow + kHeader + rows * kRow + 8);
        connect(&Player::instance(), &Player::upNextChanged, this, [this] { refresh(); });
        connect(&Player::instance(), &Player::currentChanged, this, [this] { refresh(); });
    }
    void popUpBelow(const QPoint &g)
    {
        move(g.x() - width() / 2, g.y() + 2);
        show();
    }

protected:
    static constexpr int kWidth = 340, kRow = 44, kHeader = 30, kArrow = 10, kVisible = 9;

    void refresh()
    {
        m_ids = Player::instance().upNext();
        m_top = qBound(0, m_top, qMax(0, int(m_ids.size()) - kVisible));
        update();
    }
    QRect body() const { return QRect(0, kArrow, width(), height() - kArrow); }
    QRect clearRect() const { return QRect(width() - 60, kArrow + 6, 50, 18); }
    int rowAt(const QPoint &p) const
    {
        const int y = p.y() - kArrow - kHeader;
        if (y < 0 || p.x() < 0 || p.x() > width())
            return -1;
        const int k = m_top + y / kRow;
        return k < m_ids.size() && y / kRow < kVisible ? k : -1;
    }
    QRect removeRect(int k) const
    {
        const int y = kArrow + kHeader + (k - m_top) * kRow;
        return QRect(width() - 30, y + kRow / 2 - 9, 18, 18);
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = Theme::dark();
        const QColor bg = dark ? QColor(46, 46, 48) : QColor(250, 250, 250);
        const QColor line = dark ? QColor(20, 20, 20) : QColor(178, 178, 178);
        QPainterPath path;
        const QRectF b = QRectF(body()).adjusted(0.5, 0.5, -0.5, -0.5);
        path.addRoundedRect(b, 6, 6);
        QPainterPath arrow;
        const qreal cx = width() / 2.0;
        arrow.moveTo(cx - kArrow, b.top() + 0.5);
        arrow.lineTo(cx, 0.5);
        arrow.lineTo(cx + kArrow, b.top() + 0.5);
        arrow.closeSubpath();
        path = path.united(arrow);
        p.setPen(QPen(line, 1));
        p.setBrush(bg);
        p.drawPath(path);

        const QColor text = dark ? QColor(236, 236, 236) : QColor(30, 30, 30);
        const QColor grey = dark ? QColor(150, 150, 154) : QColor(118, 118, 118);
        p.setPen(text);
        p.setFont(Theme::font(13, true));
        p.drawText(QRect(12, kArrow, width() - 80, kHeader), Qt::AlignVCenter | Qt::AlignLeft, tr("Up Next"));
        p.setFont(Theme::font(12));
        p.setPen(m_ids.isEmpty() ? grey : (dark ? QColor(110, 166, 255) : QColor(20, 100, 220)));
        p.drawText(clearRect(), Qt::AlignVCenter | Qt::AlignRight, tr("Clear"));
        p.setPen(QPen(dark ? QColor(70, 70, 72) : QColor(222, 222, 222), 1));
        p.drawLine(QPointF(0, kArrow + kHeader - 0.5), QPointF(width(), kArrow + kHeader - 0.5));

        if (m_ids.isEmpty()) {
            p.setPen(grey);
            p.setFont(Theme::font(12));
            p.drawText(QRect(0, kArrow + kHeader, width(), kRow), Qt::AlignCenter, tr("No songs are up next."));
            return;
        }
        p.setClipRect(QRect(0, kArrow + kHeader, width(), kVisible * kRow));
        for (int k = m_top; k < m_ids.size() && k < m_top + kVisible; ++k) {
            const Track *t = Library::instance().track(m_ids[k]);
            if (!t)
                continue;
            const int y = kArrow + kHeader + (k - m_top) * kRow;
            if (k == m_hover)
                p.fillRect(QRect(1, y, width() - 2, kRow), dark ? QColor(62, 62, 66) : QColor(234, 238, 245));
            const QRect art(10, y + 5, kRow - 10, kRow - 10);
            p.drawPixmap(art, Library::instance().artwork(*t, art.width() * 2));
            const int x = art.right() + 10, w = width() - x - 38;
            p.setFont(Theme::font(12));
            p.setPen(text);
            p.drawText(QRect(x, y + 5, w, 17), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(t->title, Qt::ElideRight, w));
            p.setFont(Theme::font(11));
            p.setPen(grey);
            const QString sub = t->album.isEmpty() ? t->artist : t->artist + QStringLiteral(" — ") + t->album;
            p.drawText(QRect(x, y + 22, w, 16), Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(sub, Qt::ElideRight, w));
            if (k == m_hover) {
                const QRectF rr = QRectF(removeRect(k)).adjusted(2, 2, -2, -2);
                p.setPen(Qt::NoPen);
                p.setBrush(dark ? QColor(120, 120, 124) : QColor(160, 160, 160));
                p.drawEllipse(rr);
                p.setPen(QPen(bg, 1.6, Qt::SolidLine, Qt::RoundCap));
                const QPointF m = rr.center();
                p.drawLine(m + QPointF(-3, -3), m + QPointF(3, 3));
                p.drawLine(m + QPointF(3, -3), m + QPointF(-3, 3));
            }
            if (k + 1 < m_ids.size() && k != m_hover) {
                p.setPen(QPen(dark ? QColor(60, 60, 62) : QColor(232, 232, 232), 1));
                p.drawLine(QPointF(x, y + kRow - 0.5), QPointF(width() - 8, y + kRow - 0.5));
            }
        }
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const int h = rowAt(e->position().toPoint());
        if (h != m_hover) {
            m_hover = h;
            update();
        }
    }
    void leaveEvent(QEvent *) override
    {
        m_hover = -1;
        update();
    }
    void wheelEvent(QWheelEvent *e) override
    {
        m_top = qBound(0, m_top - e->angleDelta().y() / 40, qMax(0, int(m_ids.size()) - kVisible));
        update();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        const QPoint pos = e->position().toPoint();
        if (!rect().contains(pos)) {
            close();
            return;
        }
        if (clearRect().contains(pos)) {
            Player::instance().clearUpNext();
            return;
        }
        const int k = rowAt(pos);
        if (k >= 0 && removeRect(k).contains(pos))
            Player::instance().removeFromUpNext(k);
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override
    {
        const int k = rowAt(e->position().toPoint());
        if (k >= 0 && !removeRect(k).contains(e->position().toPoint()))
            Player::instance().playFromUpNext(k);
    }

private:
    QVector<int> m_ids;
    int m_top = 0, m_hover = -1;
};

static void showUpNext(QWidget *parent, const QPoint &globalBelow)
{
    auto *pop = new UpNextPopup(parent);
    pop->popUpBelow(globalBelow);
}

static QIcon glyph(const std::function<void(QPainter &, const QColor &)> &draw)
{
    QIcon ic;
    for (int mode = 0; mode < 2; ++mode) {
        QPixmap pm(36, 36);
        pm.fill(Qt::transparent);
        QPainter p(&pm);
        p.setRenderHint(QPainter::Antialiasing);
        p.scale(2.25, 2.25);
        draw(p, mode == 0 ? (Theme::dark() ? QColor(185, 188, 194) : QColor(98, 104, 114)) : Qt::white);
        p.end();
        pm.setDevicePixelRatio(2);
        ic.addPixmap(pm, mode == 0 ? QIcon::Normal : QIcon::Selected);
    }
    return ic;
}

static void noteGlyph(QPainter &p, const QColor &c, qreal x, qreal y, qreal s)
{
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawEllipse(QRectF(x, y + 9 * s, 4.6 * s, 3.6 * s));
    p.drawEllipse(QRectF(x + 6.5 * s, y + 7.6 * s, 4.6 * s, 3.6 * s));
    p.drawRect(QRectF(x + 3.4 * s, y + 1.8 * s, 1.2 * s, 8.6 * s));
    p.drawRect(QRectF(x + 9.9 * s, y + 0.4 * s, 1.2 * s, 8.8 * s));
    QPainterPath beam;
    beam.moveTo(x + 3.4 * s, y + 1.8 * s);
    beam.lineTo(x + 11.1 * s, y + 0.4 * s);
    beam.lineTo(x + 11.1 * s, y + 2.8 * s);
    beam.lineTo(x + 3.4 * s, y + 4.2 * s);
    beam.closeSubpath();
    p.drawPath(beam);
}

static QIcon musicIcon()
{
    return glyph([](QPainter &p, const QColor &c) { noteGlyph(p, c, 2.2, 1.6, 1.0); });
}

static QIcon playlistIcon();
static QIcon smartIcon();

static QIcon mojIcon(const QString &name)
{
    const QColor tint = Theme::dark() ? QColor(223, 223, 225) : QColor(118, 118, 117);
    const QImage img = itunesTemplate(QStringLiteral("side-") + name, tint);
    if (!img.isNull())
        return QIcon(QPixmap::fromImage(img));
    if (name == QLatin1String("playlist"))
        return playlistIcon();
    if (name == QLatin1String("smart"))
        return smartIcon();
    if (name == QLatin1String("songs"))
        return musicIcon();
    return glyph([name](QPainter &p, const QColor &c) {
        p.setPen(QPen(c, 1.15, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        if (name == QLatin1String("recent")) {
            p.drawEllipse(QRectF(2.0, 2.0, 12.0, 12.0));
            p.drawLine(QPointF(8.0, 4.4), QPointF(8.0, 8.2));
            p.drawLine(QPointF(8.0, 8.2), QPointF(10.8, 9.8));
        } else if (name == QLatin1String("artists")) {
            p.drawRoundedRect(QRectF(5.6, 1.8, 4.8, 7.6), 2.4, 2.4);
            p.drawArc(QRectF(3.4, 4.8, 9.2, 6.4), 180 * 16, 180 * 16);
            p.drawLine(QPointF(8.0, 11.2), QPointF(8.0, 14.0));
            p.drawLine(QPointF(5.5, 14.0), QPointF(10.5, 14.0));
        } else if (name == QLatin1String("albums")) {
            // Layered album sleeves matching iTunes 12's stacked Albums icon.
            p.drawLine(QPointF(4.6, 2.2), QPointF(11.4, 2.2));
            p.drawLine(QPointF(3.3, 3.9), QPointF(12.7, 3.9));
            p.drawRoundedRect(QRectF(2.1, 5.6, 11.8, 8.4), 1.3, 1.3);
        } else if (name == QLatin1String("genres")) {
            QPainterPath tag;
            tag.moveTo(2.2, 8.2);
            tag.lineTo(8.2, 2.2);
            tag.lineTo(13.4, 2.2);
            tag.lineTo(13.4, 7.4);
            tag.lineTo(7.4, 13.4);
            tag.closeSubpath();
            p.drawPath(tag);
            p.drawEllipse(QPointF(10.7, 4.9), 0.9, 0.9);
        } else if (name == QLatin1String("genius")) {
            p.drawEllipse(QRectF(5.9, 2.0, 4.2, 12.0));
            p.save();
            p.translate(8, 8);
            p.rotate(60);
            p.drawEllipse(QRectF(-2.1, -6.0, 4.2, 12.0));
            p.rotate(60);
            p.drawEllipse(QRectF(-2.1, -6.0, 4.2, 12.0));
            p.restore();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawEllipse(QPointF(8, 8), 1.2, 1.2);
        } else {
            noteGlyph(p, c, 2.4, 1.8, 0.96);
        }
    });
}

static QIcon playlistIcon()
{
    return glyph([](QPainter &p, const QColor &c) {
        p.setPen(QPen(c, 1.05));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(2.1, 1.7, 11.8, 12.6), 1.8, 1.8);
        noteGlyph(p, c, 4.5, 3.8, 0.60);
    });
}

static QIcon smartIcon()
{
    return glyph([](QPainter &p, const QColor &c) {
        p.setPen(QPen(c, 1.05));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(2.1, 1.7, 11.8, 12.6), 1.8, 1.8);
        const QPointF ctr(8, 8);
        QPainterPath gear;
        for (int i = 0; i < 16; ++i) {
            const qreal a = i * M_PI / 8;
            const qreal r = i % 2 ? 2.5 : 3.7;
            const QPointF pt = ctr + QPointF(std::cos(a) * r, std::sin(a) * r);
            if (i == 0)
                gear.moveTo(pt);
            else
                gear.lineTo(pt);
        }
        gear.closeSubpath();
        gear.addEllipse(ctr, 1.15, 1.15);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(gear);
    });
}

static GradientButton::Glyph shuffleGlyph(const bool *on)
{
    return [on](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QColor col = *on ? QColor(40, 120, 230) : c;
        const QPointF o(r.center().x() - 7, r.center().y() - 5);
        QPainterPath a, b;
        a.moveTo(o + QPointF(0, 0));
        a.cubicTo(o + QPointF(5, 0), o + QPointF(6, 10), o + QPointF(11, 10));
        b.moveTo(o + QPointF(0, 10));
        b.cubicTo(o + QPointF(5, 10), o + QPointF(6, 0), o + QPointF(11, 0));
        p.setPen(QPen(col, 1.4));
        p.setBrush(Qt::NoBrush);
        p.drawPath(a);
        p.drawPath(b);
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        for (qreal y : {0.0, 10.0}) {
            QPainterPath t;
            t.moveTo(o + QPointF(11, y - 2.8));
            t.lineTo(o + QPointF(14.5, y));
            t.lineTo(o + QPointF(11, y + 2.8));
            t.closeSubpath();
            p.drawPath(t);
        }
        p.restore();
    };
}

static GradientButton::Glyph repeatGlyph(const Player::Repeat *mode)
{
    return [mode](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QColor col = *mode != Player::RepeatOff ? QColor(40, 120, 230) : c;
        const QRectF loop(r.center().x() - 6.5, r.center().y() - 4.5, 13, 9);
        p.setPen(QPen(col, 1.4));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(loop, 3.5, 3.5);
        p.setPen(Qt::NoPen);
        p.setBrush(col);
        QPainterPath t;
        t.moveTo(loop.center().x() + 1, loop.top() - 3);
        t.lineTo(loop.center().x() + 4.5, loop.top());
        t.lineTo(loop.center().x() + 1, loop.top() + 3);
        t.closeSubpath();
        p.drawPath(t);
        if (*mode == Player::RepeatOne) {
            p.setBrush(col);
            p.drawEllipse(QPointF(loop.right(), loop.top()), 3.6, 3.6);
            p.setPen(Qt::white);
            QFont f = Theme::font(6, true);
            p.setFont(f);
            p.drawText(QRectF(loop.right() - 3.6, loop.top() - 3.8, 7.2, 7.2), Qt::AlignCenter, QStringLiteral("1"));
        }
        p.restore();
    };
}

static void lyricsGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF b(r.center().x() - 6.5, r.center().y() - 5.5, 13, 9);
    QPainterPath bubble;
    bubble.addRoundedRect(b, 2.5, 2.5);
    QPainterPath tail;
    tail.moveTo(b.left() + 3, b.bottom() - 1);
    tail.lineTo(b.left() + 2, b.bottom() + 3);
    tail.lineTo(b.left() + 6, b.bottom() - 1);
    tail.closeSubpath();
    QPainterPath quotes;
    for (qreal x : {b.center().x() - 2.6, b.center().x() + 0.6}) {
        quotes.addEllipse(QPointF(x + 1, b.center().y() - 0.6), 1.15, 1.15);
        QPainterPath tick;
        tick.moveTo(x + 2.1, b.center().y() - 0.4);
        tick.lineTo(x + 0.6, b.center().y() + 2.2);
        tick.lineTo(x + 0.1, b.center().y() + 2.0);
        tick.lineTo(x + 0.9, b.center().y() - 0.4);
        tick.closeSubpath();
        quotes.addPath(tick);
    }
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(bubble.united(tail).subtracted(quotes));
    p.restore();
}

static void artGlyph(QPainter &p, const QRectF &r, const QColor &c)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF b(r.center().x() - 6, r.center().y() - 5, 12, 10);
    p.setPen(QPen(c, 1.1));
    p.setBrush(Qt::NoBrush);
    p.drawRect(b);
    QPainterPath m;
    m.moveTo(b.left() + 1.5, b.bottom() - 1.5);
    m.lineTo(b.left() + 5, b.top() + 4);
    m.lineTo(b.left() + 7.5, b.bottom() - 3.5);
    m.lineTo(b.left() + 9, b.top() + 5.5);
    m.lineTo(b.right() - 1.5, b.bottom() - 1.5);
    m.closeSubpath();
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPath(m);
    p.restore();
}

ArtworkPane::ArtworkPane(QWidget *parent)
    : QWidget(parent)
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    connect(&Library::instance(), &Library::trackChanged, this, qOverload<>(&QWidget::update));
}

QSize ArtworkPane::sizeHint() const
{
    return QSize(180, 200);
}

void ArtworkPane::setSelected(int id)
{
    m_selected = id;
    update();
}

void ArtworkPane::setPlaying(int id)
{
    m_playing = id;
    update();
}

void ArtworkPane::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    const QRect head(0, 0, width(), 20);
    Paint::vgradient(p, head, c.headerTop, c.headerBottom);
    p.fillRect(QRect(0, 0, width(), 1), c.headerLine);
    p.fillRect(QRect(0, 19, width(), 1), c.headerLine);
    p.setFont(Theme::font(11, true));
    p.setPen(c.headerText);
    const int id = m_showPlaying ? m_playing : (m_selected ? m_selected : m_playing);
    p.drawText(head.adjusted(8, 0, -20, 0), Qt::AlignLeft | Qt::AlignVCenter,
               m_showPlaying || (!m_selected && m_playing) ? tr("Now Playing") : tr("Selected Item"));
    Paint::triangle(p, QPointF(width() - 12, 10), 7, m_showPlaying ? Qt::LeftArrow : Qt::RightArrow, c.secondaryText);
    const QRect art(0, 20, width(), height() - 20);
    p.fillRect(art, c.sideBg);
    const Track *t = Library::instance().track(id);
    if (!t) {
        p.setFont(Theme::font(12));
        p.setPen(c.secondaryText);
        p.drawText(art, Qt::AlignCenter | Qt::TextWordWrap, tr("Nothing\nSelected"));
        return;
    }
    const int s = qMin(art.width(), art.height());
    p.drawPixmap(QRect(art.left() + (art.width() - s) / 2, art.top(), s, s), Library::instance().artwork(*t, int(s * devicePixelRatioF())));
}

void ArtworkPane::mousePressEvent(QMouseEvent *e)
{
    if (e->position().y() < 20) {
        m_showPlaying = !m_showPlaying;
        update();
    }
}

class NavBar : public QWidget {
public:
    QStringList tabs;
    int current = 0;
    QString source;
    bool store = false;
    bool mojave = false;
    std::function<void(int)> tabClicked;
    std::function<void(const QPoint &)> sourceClicked;
    std::function<void()> storeClicked;

    explicit NavBar(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(31);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = Theme::dark();
        auto g = [](int v) { return QColor(v, v, v); };
        if (mojave) {
            paintMojave(p);
            return;
        }
        if (dark) {
            p.fillRect(rect(), g(52));
        } else {
            QLinearGradient bg(0, 0, 0, height());
            bg.setColorAt(0, g(250));
            bg.setColorAt(1, g(239));
            p.fillRect(rect(), bg);
        }
        p.fillRect(QRect(0, height() - 1, width(), 1), dark ? g(24) : g(187));
        p.setRenderHint(QPainter::Antialiasing);
        auto button = [&](const QRectF &r) {
            p.setPen(QPen(dark ? g(30) : g(184), 1));
            QLinearGradient lg(r.topLeft(), r.bottomLeft());
            lg.setColorAt(0, dark ? g(84) : g(253));
            lg.setColorAt(1, dark ? g(70) : g(240));
            p.setBrush(lg);
            p.drawRoundedRect(r, 3, 3);
        };
        const QColor text = dark ? g(220) : g(74);
        QFont bf = Theme::helvetica(13, true);
        const qreal sw = QFontMetricsF(bf).horizontalAdvance(source) + 52;
        m_source = QRectF(2.5, 5.5, sw + 3, 22);
        button(m_source);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(50, 120, 230));
        const QPointF n(m_source.left() + 14, m_source.center().y());
        p.drawEllipse(QRectF(n.x() - 4.5, n.y() + 1, 5.5, 4.5));
        p.drawEllipse(QRectF(n.x() + 3, n.y() - 1, 5.5, 4.5));
        p.drawPolygon(QPolygonF{n + QPointF(-0.2, 3), n + QPointF(-0.2, -6.5), n + QPointF(8.5, -8.5), n + QPointF(8.5, 1), n + QPointF(7.3, 1),
                                n + QPointF(7.3, -5.4), n + QPointF(1, -4), n + QPointF(1, 3)});
        p.setFont(bf);
        p.setPen(text);
        p.drawText(QRectF(m_source.left() + 28, m_source.top(), sw - 40, m_source.height() - 1), Qt::AlignLeft | Qt::AlignVCenter, source);
        p.setPen(Qt::NoPen);
        p.setBrush(text);
        const QPointF a(m_source.right() - 10, m_source.center().y());
        p.drawPolygon(QPolygonF{a + QPointF(-2.5, -1.5), a + QPointF(2.5, -1.5), a + QPointF(0, -5)});
        p.drawPolygon(QPolygonF{a + QPointF(-2.5, 1.5), a + QPointF(2.5, 1.5), a + QPointF(0, 5)});
        QFont sf = Theme::helvetica(13, true);
        const QString st = tr("%1 Store").arg(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-itunes"), QStringLiteral("Music")));
        const qreal stw = QFontMetricsF(sf).horizontalAdvance(st) + 22;
        m_store = QRectF(width() - stw - 5.5, 5.5, stw, 22);
        button(m_store);
        p.setFont(sf);
        p.setPen(text);
        p.drawText(m_store.adjusted(0, 0, 0, -1), Qt::AlignCenter, st);
        m_list = QRectF(m_store.left() - 6.5 - 29, 5.5, 29, 22);
        button(m_list);
        p.setPen(Qt::NoPen);
        p.setBrush(text);
        for (int i = 0; i < 3; ++i)
            p.drawRect(QRectF(m_list.center().x() - 6.5, m_list.center().y() - 5 + i * 4, 13, 2));
        QFont tf = Theme::helvetica(12, true);
        const QFontMetricsF fm(tf);
        qreal total = 0;
        for (const QString &t : tabs)
            total += fm.horizontalAdvance(t) + 27;
        qreal x = (width() - total) / 2;
        m_tabs.clear();
        p.setFont(tf);
        for (int i = 0; i < tabs.size(); ++i) {
            const qreal w = fm.horizontalAdvance(tabs[i]) + 27;
            const QRectF r(x + 3, 6.5, w - 6, 19);
            m_tabs << r;
            if (i == current) {
                p.setPen(QPen(dark ? g(30) : g(168), 1));
                QLinearGradient pg(r.topLeft(), r.bottomLeft());
                pg.setColorAt(0, dark ? g(90) : g(214));
                pg.setColorAt(1, dark ? g(80) : g(228));
                p.setBrush(pg);
                p.drawRoundedRect(r, 9.5, 9.5);
            }
            p.setPen(text);
            p.drawText(r.adjusted(0, 0, 0, -1), Qt::AlignCenter, tabs[i]);
            x += w;
        }
    }
    void paintMojave(QPainter &p)
    {
        const Colors &c = Theme::c();
        const bool dk = c.dark;
        p.fillRect(rect(), dk ? QColor(31, 32, 34) : QColor(255, 255, 255));
        p.fillRect(QRect(0, height() - 1, width(), 1), dk ? c.barLine : QColor(222, 222, 222));
        p.setRenderHint(QPainter::Antialiasing);
        const QColor text = dk ? QColor(223, 223, 225) : QColor(38, 38, 38);
        const QPen hair(dk ? QColor(0, 0, 0, 0) : QColor(200, 200, 200), 1);
        m_back = QRectF(8.5, 4.5, 26, 22);
        m_fwd = QRectF(35.5, 4.5, 26, 22);
        for (const QRectF &r : {m_back, m_fwd}) {
            p.setPen(dk ? QPen(Qt::NoPen) : hair);
            p.setBrush(dk ? QColor(255, 255, 255, 28) : QColor(255, 255, 255));
            p.drawRoundedRect(r, 4, 4);
        }
        p.setPen(QPen(dk ? QColor(150, 150, 154) : QColor(110, 110, 110), 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF b = m_back.center(), f = m_fwd.center();
        p.drawPolyline(QPolygonF{b + QPointF(2, -5), b + QPointF(-2.5, 0), b + QPointF(2, 5)});
        p.drawPolyline(QPolygonF{f + QPointF(-2, -5), f + QPointF(2.5, 0), f + QPointF(-2, 5)});
        const QFont bf = Theme::font(14);
        m_source = QRectF(71.5, 5.5, 124, 20);
        p.setPen(dk ? QPen(Qt::NoPen) : hair);
        p.setBrush(dk ? QColor(106, 107, 109) : QColor(255, 255, 255));
        p.drawRoundedRect(m_source, 4, 4);
        p.setPen(QPen(text, 1.3));
        const QPointF n(m_source.left() + 14, m_source.center().y() + 4);
        p.setBrush(text);
        p.drawEllipse(n, 2.6, 2.1);
        p.drawLine(n + QPointF(2.3, 0), n + QPointF(2.3, -10));
        p.drawLine(n + QPointF(2.3, -10), n + QPointF(6, -7.5));
        p.setFont(bf);
        p.setPen(text);
        p.drawText(m_source.adjusted(30, 0, -20, -1), Qt::AlignLeft | Qt::AlignVCenter, source);
        p.setPen(QPen(text, 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        const QPointF a(m_source.right() - 11, m_source.center().y());
        p.drawPolyline(QPolygonF{a + QPointF(-3, -2), a + QPointF(0, -5), a + QPointF(3, -2)});
        p.drawPolyline(QPolygonF{a + QPointF(-3, 2), a + QPointF(0, 5), a + QPointF(3, 2)});
        m_store = QRectF();
        const QFont tf = Theme::font(14);
        const QFontMetricsF fm(tf);
        qreal total = 0;
        for (const QString &t : tabs)
            total += fm.horizontalAdvance(t) + 22;
        qreal x = (width() - total) / 2;
        m_tabs.clear();
        p.setFont(tf);
        for (int i = 0; i < tabs.size(); ++i) {
            const qreal w = fm.horizontalAdvance(tabs[i]) + 22;
            const QRectF r(x, 4.5, w - 4, 22);
            m_tabs << r;
            if (i == current) {
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(33, 121, 246));
                p.drawRoundedRect(r, 4, 4);
            }
            p.setPen(i == current ? QColor(Qt::white) : text);
            p.drawText(r.adjusted(0, 0, 0, -1), Qt::AlignCenter, tabs[i]);
            x += w;
        }
    }

public:
    std::function<void()> backClicked, forwardClicked;

protected:
    void mousePressEvent(QMouseEvent *e) override
    {
        const QPointF pos = e->position();
        if (mojave && m_back.contains(pos) && backClicked)
            backClicked();
        if (mojave && m_fwd.contains(pos) && forwardClicked)
            forwardClicked();
        if (m_source.contains(pos) && sourceClicked)
            sourceClicked(mapToGlobal(QPoint(int(m_source.left()), int(m_source.bottom()) + 2)));
        else if (m_store.contains(pos) && store && storeClicked)
            storeClicked();
        for (int i = 0; i < m_tabs.size(); ++i)
            if (m_tabs[i].contains(pos) && tabClicked)
                tabClicked(i);
    }

private:
    QRectF m_source, m_store, m_back, m_fwd, m_list;
    QList<QRectF> m_tabs;
};

ITunesWindow *ITunesWindow::instance()
{
    static QPointer<ITunesWindow> w;
    if (!w)
        w = new ITunesWindow;
    return w;
}

ITunesWindow::ITunesWindow()
{
    m_mav = Theme::mavericks();
    m_moj = Theme::mojave();
    setTitle(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-itunes"), QStringLiteral("Music")));
    setAcceptDrops(true);
    titleBar()->setVerticalLights(false);
    buildToolbar();

    m_sources = new SourceList;
    m_sources->setMinimumWidth(150);
    if (!m_mav) {
        if (!Theme::dark()) {
            m_sources->setBackground(QColor(230, 234, 239));
            m_sources->setGroupTitleColor(QColor(112, 126, 139));
            m_sources->setSelectionColors(QColor(96, 162, 216), QColor(126, 186, 228), QColor(58, 127, 198));
        }
        m_sources->setItemInset(18);
    }
    if (m_moj) {
        if (!Theme::dark())
            m_sources->setBackground(QColor(236, 235, 234));
        m_sources->setGroupTitleColor(Theme::dark() ? QColor(160, 160, 161) : QColor(118, 118, 117));
        m_sources->setGroupTitleX(12);
        m_sources->setGroupHeights(24, 31);
        m_sources->setItemHeight(24);
        m_sources->setItemInset(18);
        m_sources->setIconSize(18);
        m_sources->setIconGap(27);
        m_sources->setFontSize(13);
        m_sources->setFlatSelection(QColor(217, 217, 217));
    }
    m_sources->setContextMenuPolicy(Qt::CustomContextMenu);
    m_sources->setAcceptDrops(true);
    m_sources->viewport()->setAcceptDrops(true);
    m_sources->viewport()->installEventFilter(this);
    m_art = new ArtworkPane;
    auto *side = m_side = new QWidget;
    auto *sv = new QVBoxLayout(side);
    sv->setContentsMargins(0, 0, 0, 0);
    sv->setSpacing(0);
    sv->addWidget(m_sources, 1);
    sv->addWidget(m_art);
    m_art->setVisible(QSettings().value(QStringLiteral("ShowArtwork"), false).toBool());

    m_model = new TrackModel(this);
    m_view = new TrackView(m_model);
    m_view->setContextMenuPolicy(Qt::CustomContextMenu);
    m_flow = new CoverFlow;
    m_flowSplit = new QSplitter(Qt::Vertical);
    m_flowSplit->setHandleWidth(1);
    m_flowSplit->addWidget(m_flow);
    m_flowSplit->addWidget(m_view);
    m_flowSplit->setCollapsible(1, false);
    m_flowSplit->setSizes({320, 260});
    m_grid = new GridView;
    m_stack = new QStackedWidget;
    m_stack->addWidget(m_flowSplit);
    {
        auto *gridBox = new QWidget;
        auto *gv = new QVBoxLayout(gridBox);
        gv->setContentsMargins(0, 0, 0, 0);
        gv->setSpacing(0);
        if (m_mav)
            m_grid->setBarVisible(false);
        m_album = new AlbumPanel;
        m_album->setLight(!m_mav);
        m_album->hide();
        gv->addWidget(m_grid, 1);
        gv->addWidget(m_album);
        m_stack->addWidget(gridBox);
        connect(m_grid, &GridView::albumClicked, this, [this](const QVector<int> &ids) {
            if (m_mav && m_tab != 1)
                return;
            m_album->setAlbum(ids);
            m_album->show();
        });
        connect(m_album, &AlbumPanel::closed, m_album, &QWidget::hide);
        connect(m_album, &AlbumPanel::play, this, [](const QVector<int> &ids, int i) { Player::instance().play(ids, i); });
    }

    m_storePage = new StorePage;
    m_stack->addWidget(m_storePage);
    {
        m_matchPage = new QWidget;
        m_matchPage->setAutoFillBackground(true);
        QPalette mp = m_matchPage->palette();
        mp.setColor(QPalette::Window, QColor(247, 247, 247));
        m_matchPage->setPalette(mp);
        auto *mv = new QVBoxLayout(m_matchPage);
        mv->addStretch(2);
        auto *title = new QLabel(tr("Cloud Match"));
        QFont tf = Theme::font(26);
        tf.setFamily(Theme::helveticaFamily());
        title->setFont(tf);
        title->setAlignment(Qt::AlignCenter);
        title->setStyleSheet(QStringLiteral("color: #333;"));
        auto *body = new QLabel(tr("Store all your music in iCloud and listen to it on all your devices.\n"
                                   "iTunes Match is not available in this iTunes."));
        QFont bf = Theme::font(13);
        bf.setFamily(Theme::helveticaFamily());
        body->setFont(bf);
        body->setAlignment(Qt::AlignCenter);
        body->setStyleSheet(QStringLiteral("color: #777;"));
        mv->addWidget(title);
        mv->addSpacing(10);
        mv->addWidget(body);
        mv->addStretch(3);
        m_stack->addWidget(m_matchPage);
    }
    m_devicePage = new DevicePage;
    m_stack->addWidget(m_devicePage);
    connect(m_devicePage, &DevicePage::ejectRequested, this, [this](const QString &id) {
        DeviceManager::instance().eject(id);
        if (m_source == QLatin1String("device:") + id) {
            m_source = QStringLiteral("music");
            fillSources();
            showSource();
        }
    });
    connect(&DeviceManager::instance(), &DeviceManager::devicesChanged, this, [this] {
        fillSources();
        if (m_source.startsWith(QLatin1String("device:"))) {
            const QString id = m_source.mid(7);
            if (DeviceManager::instance().device(id).id.isEmpty()) {
                m_source = QStringLiteral("music");
                showSource();
            }
        }
    });
    m_browse = new SourceList;
    if (m_moj)
        m_browse->setFlatSelection(QColor(217, 217, 217));
    m_browse->setMinimumWidth(170);
    m_browse->hide();
    m_split = new QSplitter;
    m_split->setHandleWidth(1);
    m_lyrics = new LyricsView;
    m_split->addWidget(side);
    m_split->addWidget(m_browse);
    m_split->addWidget(m_stack);
    m_split->addWidget(m_lyrics);
    m_split->setStretchFactor(2, 1);
    m_split->setCollapsible(2, false);
    m_lyrics->hide();
    if (m_mav) {
        auto *central = new QWidget;
        auto *v = new QVBoxLayout(central);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        m_nav = new NavBar;
        m_nav->mojave = m_moj;
        if (m_moj) {
            m_nav->tabs = {tr("Library"), tr("For You"), tr("Browse"), tr("Radio"), tr("Store")};
            m_nav->tabClicked = [this](int i) { setPage(i); };
            m_nav->backClicked = [this] {
                if (m_histPos > 0) {
                    m_walking = true;
                    setTab(m_history.at(--m_histPos));
                    m_walking = false;
                }
            };
            m_nav->forwardClicked = [this] {
                if (m_histPos + 1 < m_history.size()) {
                    m_walking = true;
                    setTab(m_history.at(++m_histPos));
                    m_walking = false;
                }
            };
        } else {
            m_nav->tabs = {tr("Songs"), tr("Albums"), tr("Artists"), tr("Genres"), tr("Playlists")};
            if (!m_moj)
                m_nav->tabs << tr("Match");
            m_nav->tabClicked = [this](int i) {
                if (i < 5) {
                    setTab(i);
                    return;
                }
                m_nav->current = i;
                m_nav->update();
                m_album->hide();
                m_browse->hide();
                m_side->hide();
                m_stack->setCurrentWidget(m_matchPage);
            };
        }
        m_nav->source = tr("Music");
        m_nav->sourceClicked = [this](const QPoint &at) {
            QMenu menu(this);
            menu.addAction(tr("Music"), this, [this] { chooseSource(QStringLiteral("music")); });
            if (Cider::enabled() || Cider::instance().isConnected())
                menu.addAction(tr("Apple Music"), this, [this] { chooseSource(QStringLiteral("am:songs")); });
            menu.addSeparator();
            for (const IDeviceInfo &d : DeviceManager::instance().devices())
                menu.addAction(d.name, this, [this, id = QStringLiteral("device:") + d.id] { chooseSource(id); });
            menu.addSeparator();
            for (const Playlist &pl : Library::instance().playlists())
                menu.addAction(pl.name, this, [this, id = pl.id] { chooseSource(id); });
            menu.exec(at);
        };
        m_nav->store = Cider::enabled() || Cider::instance().isConnected();
        m_nav->storeClicked = [this] { chooseSource(QStringLiteral("am:songs")); };
        v->addWidget(m_nav);
        v->addWidget(m_split, 1);
        setCentralWidget(central);
    } else {
        setCentralWidget(m_split);
    }
    buildBottomBar();
    if (m_mav)
        bottomBar(24)->hide();
    buildMenus();
    publishMenus();
    restoreFrame(QStringLiteral("Window"), QSize(1020, 660));
    m_split->setSizes({m_mav ? 180 : 200, 200, 840, 280});
    m_view->restoreColumns(QStringLiteral("Columns"));

    Player &player = Player::instance();
    m_volume->setValue(player.volume());
    connect(m_transport, &Transport::playPause, this, &ITunesWindow::playPause);
    connect(m_transport, &Transport::next, &player, &Player::next);
    connect(m_transport, &Transport::previous, &player, &Player::previous);
    connect(m_volume, &VolumeSlider::changed, &player, &Player::setVolume);
    connect(m_lcd, &Lcd::seek, &player, &Player::seek);
    connect(m_lcd, &Lcd::clicked, this, &ITunesWindow::goToCurrent);
    connect(m_lcd, &Lcd::upNextClicked, this, [this](const QPoint &g) { showUpNext(this, g); });
    connect(&player, &Player::stateChanged, m_transport, &Transport::setPlaying);
    connect(&player, &Player::currentChanged, m_transport, qOverload<>(&QWidget::update));
    connect(&player, &Player::stateChanged, m_view->viewport(), qOverload<>(&QWidget::update));
    connect(&player, &Player::positionChanged, m_lcd, &Lcd::setPosition);
    connect(&player, &Player::positionChanged, m_lyrics, &LyricsView::setPosition);
    connect(m_lyrics, &LyricsView::seek, &player, &Player::seek);
    connect(&player, &Player::durationChanged, m_lcd, &Lcd::setDuration);
    connect(&player, &Player::currentChanged, this, [this](int id) {
        m_lcd->setTrack(id);
        m_lcd->setDuration(Player::instance().duration());
        m_art->setPlaying(id);
        if (m_lyrics->isVisible())
            m_lyrics->setTrack(id);
        if (const Track *t = Library::instance().track(id))
            setTitle(t->displayTitle());
        else
            setTitle(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-itunes"), QStringLiteral("Music")));
    });
    connect(&player, &Player::modesChanged, this, &ITunesWindow::updateModes);
    connect(&player, &Player::failed, this, [this](const QString &msg) {
        const Track *t = Library::instance().track(Player::instance().current());
        if (t && !QFileInfo::exists(t->path))
            alert(this, tr("The song “%1” could not be used because the original file could not be found.").arg(t->displayTitle()),
                  tr("It may have been moved or deleted."), {tr("OK")});
        else
            m_lcd->setMessage(msg);
    });

    Library &lib = Library::instance();
    connect(&lib, &Library::changed, this, [this] {
        static bool queued = false;
        if (queued)
            return;
        queued = true;
        QTimer::singleShot(250, this, [this] {
            queued = false;
            fillSources();
            if (m_browse && m_browse->isVisible())
                fillBrowse();
            showSource();
        });
    });
    connect(&lib, &Library::importProgress, m_lcd, &Lcd::setImport);
    connect(&lib, &Library::artworkReady, this, [this] {
        m_view->viewport()->update();
        m_grid->update();
        m_grid->findChild<QListView *>()->viewport()->update();
        m_flow->update();
        m_art->update();
    });
    Cider &cider = Cider::instance();
    connect(&cider, &Cider::status, m_lcd, &Lcd::setMessage);
    connect(&cider, &Cider::libraryProgress, this, [this](int n) {
        if (Library::instance().remoteIds().isEmpty())
            m_lcd->setMessage(tr("Loading your Apple Music library: %1 songs").arg(n));
    });
    connect(&cider, &Cider::connectedChanged, this, [this] { fillSources(); });
    connect(&lib, &Library::importFinished, this, [this] { m_lcd->setImport(QString(), 0, 0); });

    connect(m_sources->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &idx) {
        if (m_filling || !idx.data(IdRole).isValid())
            return;
        const QString id = idx.data(IdRole).toString();
        if (id.startsWith(QLatin1String("view:"))) {
            if (m_source != QLatin1String("music") && m_source != QLatin1String("am:songs"))
                m_source = QStringLiteral("music");
            m_search->edit()->clear();
            QTimer::singleShot(0, this, [this, t = id.mid(5).toInt()] { setTab(t); });
            return;
        }
        m_source = id;
        leaveCatalog();
        m_search->edit()->clear();
        if (id.startsWith(QLatin1String("device:"))) {
            showSource();
            return;
        }
        if (m_moj) {
            const bool list = Library::instance().playlist(id) != nullptr;
            QTimer::singleShot(0, this, [this, list] { setTab(list ? 4 : 0); });
            return;
        }
        showSource();
    });
    connect(m_browse->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &idx) {
        if (m_fillingBrowse || !idx.data(IdRole).isValid())
            return;
        m_browseValue = idx.data(IdRole).toString();
        showSource();
        m_view->scrollToTop();
    });
    connect(m_sources, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_sources->indexAt(pos);
        const QString id = idx.data(IdRole).toString();
        QMenu menu(this);
        const Playlist *pl = Library::instance().playlist(id);
        if (pl) {
            menu.addAction(tr("Play"), this, [this, id] {
                const QVector<int> ids = Library::instance().playlistTracks(id);
                if (!ids.isEmpty())
                    Player::instance().play(ids, 0);
            });
            if (pl->kind == Playlist::Remote) {
                menu.exec(m_sources->viewport()->mapToGlobal(pos));
                return;
            }
            menu.addSeparator();
            menu.addAction(tr("Rename"), this, [this, id] { renamePlaylist(id); });
            menu.addAction(tr("Delete"), this, [this, id] {
                if (alert(this, tr("Are you sure you want to delete this playlist?"), QString(), {tr("Delete"), tr("Cancel")}, 1) == 0) {
                    Library::instance().removePlaylist(id);
                    m_source = QStringLiteral("music");
                }
            });
        }
        menu.addSeparator();
        menu.addAction(tr("New Playlist"), this, [this] { newPlaylist({}); });
        menu.exec(m_sources->viewport()->mapToGlobal(pos));
    });
    connect(m_view, &TrackView::activatedId, this, &ITunesWindow::playId);
    connect(m_view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
        const QVector<int> sel = m_view->selectedIds();
        m_art->setSelected(sel.value(0));
        if (m_mode == Flow && !sel.isEmpty())
            m_flow->showTrack(sel.first());
    });
    connect(m_view, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        if (m_view->selectedIds().isEmpty())
            return;
        QMenu menu(this);
        menu.addAction(tr("Play Next"), this, [this] { Player::instance().playNext(selectedIds()); });
        menu.addAction(Theme::mojave() ? tr("Play Later") : tr("Add to Up Next"), this, [this] { Player::instance().addToUpNext(selectedIds()); });
        menu.addSeparator();
        menu.addAction(tr("Get Info"), this, &ITunesWindow::getInfo);
        QMenu *rate = menu.addMenu(tr("Rating"));
        for (int i = 0; i <= 5; ++i)
            rate->addAction(i == 0 ? tr("None") : QString(i, QChar(0x2605)), this, [this, i] {
                for (int id : selectedIds())
                    Library::instance().setRating(id, i * 20);
            });
        menu.addSeparator();
        menu.addAction(tr("Show in Folder"), this, &ITunesWindow::showInFolder);
        QMenu *add = menu.addMenu(tr("Add to Playlist"));
        for (const Playlist &p : Library::instance().playlists())
            if (p.kind == Playlist::User)
                add->addAction(p.name, this, [this, id = p.id] { Library::instance().addToPlaylist(id, selectedIds()); });
        add->addSeparator();
        add->addAction(tr("New Playlist from Selection"), this, [this] { newPlaylist(selectedIds()); });
        menu.addSeparator();
        menu.addAction(tr("Uncheck Selection"), this, [this] {
            for (int id : selectedIds())
                Library::instance().setChecked(id, false);
        });
        menu.addAction(tr("Check Selection"), this, [this] {
            for (int id : selectedIds())
                Library::instance().setChecked(id, true);
        });
        menu.addSeparator();
        menu.addAction(Library::instance().playlist(m_source) ? tr("Remove from Playlist") : tr("Delete"), this, &ITunesWindow::deleteSelected);
        menu.exec(m_view->viewport()->mapToGlobal(pos));
    });
    auto *storeSearch = new QTimer(this);
    storeSearch->setSingleShot(true);
    storeSearch->setInterval(450);
    connect(storeSearch, &QTimer::timeout, this, [this] { m_storePage->search(m_search->edit()->text()); });
    connect(m_search, &SearchField::textChanged, this, [this, storeSearch](const QString &t) {
        if (m_catalog) {
            showCatalogSearch();
            storeSearch->start();
            return;
        }
        if (m_moj && m_page != 0) {
            if (m_page != 4)
                setPage(4);
            storeSearch->start();
            return;
        }
        m_model->setFilter(t);
        if (m_mode == Grid)
            m_grid->setTracks(m_model->ids());
        if (m_mode == Flow)
            m_flow->setTracks(m_model->ids());
        updateStatus();
    });
    connect(m_grid, &GridView::play, this, [](const QVector<int> &ids) {
        if (!ids.isEmpty())
            Player::instance().play(ids, 0);
    });
    connect(m_flow, &CoverFlow::albumClicked, this, [this](int id) { m_view->selectId(id); });
    connect(m_flow, &CoverFlow::albumActivated, this, &ITunesWindow::playId);
    connect(m_model, &QAbstractItemModel::modelReset, this, [this] {
        if (m_mode == Flow)
            m_flow->setTracks(m_model->ids());
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { fillSources(); });

    fillSources();
    const ViewMode savedMode = ViewMode(QSettings().value(QStringLiteral("ViewMode"), int(List)).toInt());
    setViewMode(savedMode);
    setLyricsVisible(QSettings().value(QStringLiteral("ShowLyrics"), false).toBool());
    showSource();
    updateModes();
    if (m_mav) {
        m_modes->hide();
        m_search->setPlaceholder(tr("Search Library"));
        setTab(QSettings().value(QStringLiteral("Tab"), 1).toInt());
        if (savedMode == Flow)
            setViewMode(Flow);
    }
    m_view->setFocus();

    setProperty("builtDesign", int(Theme::design()));
    connect(&Theme::instance(), &Theme::designChanged, this, [this] {
        if (property("builtDesign").toInt() == int(Theme::design()))
            return;
        const bool shown = isVisible();
        m_rebuilding = true;
        close();
        QPointer<ITunesWindow> old(this);
        QTimer::singleShot(0, qApp, [old, shown] {
            if (old)
                delete old.data();
            if (shown)
                ITunesWindow::instance()->show();
        });
    });
}

void ITunesWindow::setTab(int tab)
{
    leaveCatalog();
    m_tab = qBound(0, tab, m_moj ? 5 : 4);
    if (m_moj && !m_walking && (m_history.isEmpty() || m_history.value(m_histPos) != m_tab)) {
        m_history = m_history.mid(0, m_histPos + 1);
        m_history << m_tab;
        m_histPos = int(m_history.size()) - 1;
    }
    if (m_moj) {
        m_page = 0;
        m_nav->current = 0;
    } else {
        m_nav->current = m_tab;
    }
    m_nav->update();
    QSettings().setValue(QStringLiteral("Tab"), m_tab);
    m_album->hide();
    m_side->setVisible(m_moj || m_tab == 4);
    if (m_tab != 4 && Library::instance().playlist(m_source)) {
        m_source = QStringLiteral("music");
        if (m_nav) {
            m_nav->source = tr("Music");
            m_nav->update();
        }
    }
    if (m_tab == 4 && !Library::instance().playlist(m_source)) {
        for (const Playlist &pl : Library::instance().playlists()) {
            m_source = pl.id;
            break;
        }
    }
    const bool browse = m_tab == 2 || m_tab == 3;
    m_browse->setVisible(browse);
    if (browse)
        fillBrowse();
    else
        m_browseValue.clear();
    m_grid->setNewestFirst(m_tab == 5);
    static const GridView::Group groups[] = {GridView::Albums, GridView::Albums, GridView::Artists,
                                             GridView::Genres, GridView::Albums, GridView::Albums};
    m_grid->setGroup(groups[m_tab]);
    fillSources();
    showSource();
    setViewMode(m_tab == 1 || m_tab == 5 ? Grid : browse ? AlbumList : List);
    const int w = qMax(600, m_split->width());
    const int side = !m_side->isHidden() ? (m_moj ? 200 : 180) : 0, br = browse ? 200 : 0;
    const int ly = !m_lyrics->isHidden() ? 280 : 0;
    m_split->setSizes({side, br, w - side - br - ly, ly});
    m_search->setPlaceholder(m_moj ? tr("Search") : tr("Search Library"));
}

void ITunesWindow::showCatalogSearch()
{
    m_album->hide();
    m_browse->hide();
    m_flow->hide();
    m_stack->setCurrentIndex(2);
    if (m_search->edit()->text().trimmed().isEmpty())
        m_storePage->showPage(StorePage::Store);
}

void ITunesWindow::showLibrarySearch()
{
    if (m_stack->currentIndex() != 2 || (m_moj && m_page != 0))
        return;
    setViewMode(m_mode);
    m_browse->setVisible(m_mav && (m_tab == 2 || m_tab == 3));
    m_model->setFilter(m_search->edit()->text());
    if (m_mode == Grid)
        m_grid->setTracks(m_model->ids());
    updateStatus();
}

void ITunesWindow::leaveCatalog()
{
    if (!m_catalog)
        return;
    m_catalog = false;
    if (m_searchAll)
        m_searchAll->setChecked(true);
    if (m_stack->currentIndex() == 2 && !(m_moj && m_page != 0))
        setViewMode(m_mode);
}

void ITunesWindow::setPage(int page)
{
    if (!m_moj || !m_storePage)
        return;
    leaveCatalog();
    if (page == 0) {
        setTab(m_tab);
        return;
    }
    m_page = page;
    m_nav->current = page;
    m_nav->update();
    m_album->hide();
    m_browse->hide();
    m_stack->setCurrentIndex(2);
    m_storePage->showPage(StorePage::Page(page));
    m_search->setPlaceholder(tr("Search Apple Music"));
}

QVector<int> ITunesWindow::baseIds() const
{
    const Library &lib = Library::instance();
    if (lib.playlist(m_source))
        return lib.playlistTracks(m_source);
    return m_source == QLatin1String("am:songs") ? lib.remoteIds() : lib.allIds() + lib.remoteIds();
}

void ITunesWindow::fillBrowse()
{
    const bool genres = m_tab == 3;
    const Library &lib = Library::instance();
    QMap<QString, QPair<QString, int>> names;
    for (int id : baseIds()) {
        const Track *t = lib.track(id);
        if (!t)
            continue;
        QString n = genres ? t->genre : t->displayArtist();
        if (n.isEmpty())
            n = genres ? tr("Unknown Genre") : tr("Unknown Artist");
        auto &e = names[n.toLower()];
        e.first = n;
        ++e.second;
    }
    m_fillingBrowse = true;
    m_browse->model()->clear();
    QStandardItem *group = m_browse->addGroup(genres ? tr("Genres") : tr("Artists"));
    QStandardItem *current = nullptr;
    const QString keep = m_browseValue;
    for (auto it = names.cbegin(); it != names.cend(); ++it) {
        QStandardItem *item = m_browse->addItem(group, QIcon(), it->first, it.key());
        item->setData(QString::number(it->second), SourceList::BadgeRole);
        if (it.key() == keep || !current)
            current = item;
    }
    m_browse->expandAll();
    if (current) {
        m_browseValue = current->data(IdRole).toString();
        m_browse->setCurrentIndex(current->index());
    } else {
        m_browseValue.clear();
    }
    m_fillingBrowse = false;
}

void ITunesWindow::chooseSource(const QString &id)
{
    m_source = id;
    fillSources();
    showSource();
    if (m_nav) {
        const Playlist *pl = Library::instance().playlist(id);
        m_nav->source = pl ? pl->name : id == QLatin1String("am:songs") ? tr("Apple Music") : tr("Music");
        m_nav->update();
    }
}

void ITunesWindow::closeEvent(QCloseEvent *e)
{
    saveFrame(QStringLiteral("Window"));
    m_view->saveColumns(QStringLiteral("Columns"));
    QSettings().setValue(QStringLiteral("ViewMode"), int(m_mode));
    Window::closeEvent(e);
    if (e->isAccepted() && !m_rebuilding) {
        Player::instance().stop();
        if (Cider::instance().isConnected() || Cider::enabled())
            Cider::instance().shutdown();
        QTimer::singleShot(0, qApp, &QApplication::quit);
    }
}

void ITunesWindow::buildToolbar()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->setSpacing(4);
    m_transport = new Transport;
    m_volume = new VolumeSlider;
    const bool v10 = !m_mav;
    if (v10) {
        titleBar()->setFullScreenCorner(true);
        tl->addSpacing(27);
        const QMargins m = tl->contentsMargins();
        tl->setContentsMargins(m.left(), m.top(), m.right(), m.bottom() + 8);
    }
    const bool v11 = m_mav && !Theme::mojave();
    if (v11) {
        tl->setSpacing(0);
        tl->setContentsMargins(8, 0, 8, 4);
    }
    auto centreLcd = [this](QSpacerItem *lead, int start, int reserve, int most) {
        struct Centre : QObject {
            QSpacerItem *lead;
            Lcd *lcd;
            QWidget *bar;
            int start, reserve, most;
            Centre(QSpacerItem *l, Lcd *d, QWidget *b, int s0, int r, int m)
                : QObject(b), lead(l), lcd(d), bar(b), start(s0), reserve(r), most(m) {}
            bool eventFilter(QObject *, QEvent *e) override
            {
                if (e->type() == QEvent::Resize) {
                    const int W = bar->window()->width();
                    const int s0 = bar->mapTo(bar->window(), QPoint(0, 0)).x() + start;
                    const int room = W - reserve - s0 - 10;
                    const int lw = qBound(200, room, most);
                    const int lx = qBound(10, W / 2 - lw / 2 - s0, qMax(10, room + 10 - lw));
                    lcd->setFixedWidth(lw);
                    lead->changeSize(lx, 1, QSizePolicy::Fixed, QSizePolicy::Minimum);
                    bar->layout()->invalidate();
                }
                return false;
            }
        };
        titleBar()->toolbar()->installEventFilter(new Centre(lead, m_lcd, titleBar()->toolbar(), start, reserve, most));
    };
    const bool v12 = Theme::mojave();
    if (v12) {
        tl->setSpacing(0);
        tl->setContentsMargins(8, 0, 10, 0);
        tl->addSpacing(5);
    }
    tl->addWidget(m_transport);
    tl->addSpacing(v10 ? 18 : v11 ? 16 : v12 ? 10 : 4);
    tl->addWidget(m_volume);
    m_lcd = new Lcd;
    if (v10)
        m_lcd->setFixedHeight(43);
    if (v11) {
        m_volume->setFixedWidth(94);
        tl->addSpacing(14);
        auto *airplay = new AirPlayButton;
        airplay->setFixedWidth(21);
        airplay->setToolTip(tr("AirPlay"));
        tl->addWidget(airplay);
        auto *lead = new QSpacerItem(10, 1, QSizePolicy::Fixed, QSizePolicy::Minimum);
        tl->addSpacerItem(lead);
        tl->addWidget(m_lcd);
        tl->addStretch(1);
        centreLcd(lead, 8 + 114 + 16 + 94 + 14 + 21, 45 + 166 + 10, 437);
    } else if (v10) {
        m_volume->setFixedWidth(140);
        tl->addSpacing(25);
        tl->addWidget(m_lcd, 1);
        tl->addSpacing(25);
    } else if (v12) {
        m_volume->setFixedWidth(81);
        tl->addSpacing(4);
        auto *airplay = new Segmented(Segmented::Momentary);
        airplay->addSegment(
            [](QPainter &p, const QRectF &r, const QColor &c) {
                const QImage img = itunesTemplate(QStringLiteral("airplay"), c);
                if (!img.isNull()) {
                    p.drawImage(QPointF(qRound(r.center().x() - 9.0), qRound(r.center().y() - 8.0)), img);
                    return;
                }
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                const QPointF ctr = r.center();
                p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                p.setBrush(Qt::NoBrush);
                QPainterPath screen;
                screen.moveTo(ctr.x() - 4.4, ctr.y() + 3.6);
                screen.lineTo(ctr.x() - 7.4, ctr.y() + 3.6);
                screen.lineTo(ctr.x() - 7.4, ctr.y() - 5.6);
                screen.lineTo(ctr.x() + 7.4, ctr.y() - 5.6);
                screen.lineTo(ctr.x() + 7.4, ctr.y() + 3.6);
                screen.lineTo(ctr.x() + 4.4, ctr.y() + 3.6);
                p.drawPath(screen);
                QPainterPath tri;
                tri.moveTo(ctr.x(), ctr.y() + 1.0);
                tri.lineTo(ctr.x() - 3.9, ctr.y() + 6.2);
                tri.lineTo(ctr.x() + 3.9, ctr.y() + 6.2);
                tri.closeSubpath();
                p.setPen(Qt::NoPen);
                p.setBrush(c);
                p.drawPath(tri);
                p.restore();
            },
            39);
        airplay->setSegmentToolTip(0, tr("AirPlay"));
        tl->addWidget(airplay);
        auto *lead = new QSpacerItem(10, 1, QSizePolicy::Fixed, QSizePolicy::Minimum);
        tl->addSpacerItem(lead);
        tl->addWidget(m_lcd);
        tl->addSpacing(13);
        auto *upNext = new Segmented(Segmented::Momentary);
        upNext->addSegment(
            [](QPainter &p, const QRectF &r, const QColor &c) {
                const QImage img = itunesTemplate(QStringLiteral("upnext"), c);
                if (!img.isNull()) {
                    const QSizeF sz = QSizeF(img.size()) / 2;
                    p.drawImage(QPointF(qRound(r.center().x() - sz.width() / 2), qRound(r.center().y() - sz.height() / 2)), img);
                    return;
                }
                p.save();
                p.setRenderHint(QPainter::Antialiasing);
                const QPointF ctr = r.center();
                for (int i = -1; i <= 1; ++i) {
                    const qreal y = ctr.y() + i * 4.2;
                    p.setPen(Qt::NoPen);
                    p.setBrush(c);
                    p.drawEllipse(QPointF(ctr.x() - 6.6, y), 1.0, 1.0);
                    p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::RoundCap));
                    p.drawLine(QPointF(ctr.x() - 3.6, y), QPointF(ctr.x() + 7.2, y));
                }
                p.restore();
            },
            40);
        upNext->setSegmentToolTip(0, tr("Up Next"));
        connect(upNext, &Segmented::clicked, this, [this, upNext] {
            showUpNext(this, upNext->mapToGlobal(QPoint(upNext->width() / 2, upNext->height())));
        });
        tl->addWidget(upNext);
        tl->addStretch(1);
        centreLcd(lead, 8 + 5 + 104 + 10 + 81 + 4 + 39, 10 + 206 + 20 + 40 + 13, 438);
    } else {
        tl->addSpacing(12);
        tl->addStretch(1);
        tl->addWidget(m_lcd, 6);
        tl->addStretch(1);
        tl->addSpacing(12);
    }
    m_lyricsButton = new Segmented(Segmented::SelectAny);
    m_lyricsButton->addSegment(
        [](QPainter &p, const QRectF &r, const QColor &c) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            const QRectF b(r.center().x() - 8, r.center().y() - 6.5, 16, 11);
            QPainterPath bubble;
            bubble.addRoundedRect(b, 3, 3);
            QPainterPath tail;
            tail.moveTo(b.left() + 3.5, b.bottom() - 1);
            tail.lineTo(b.left() + 2.5, b.bottom() + 3.5);
            tail.lineTo(b.left() + 7, b.bottom() - 1);
            tail.closeSubpath();
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            p.drawPath(bubble.united(tail));
            QFont f = Theme::font(11, true);
            p.setFont(f);
            p.setPen(Theme::dark() ? QColor(40, 40, 40) : QColor(235, 235, 235));
            p.drawText(b.translated(0, 2.5), Qt::AlignCenter, QStringLiteral("\u201C\u201D"));
            p.restore();
        },
        32);
    m_lyricsButton->setSegmentToolTip(0, tr("Show or Hide Lyrics"));
    connect(m_lyricsButton, &Segmented::clicked, this, [this] { setLyricsVisible(m_lyricsButton->isSelected(0)); });
    tl->addWidget(m_lyricsButton);
    if (!v11)
        tl->addSpacing(8);
    if (!m_mav)
        m_lyricsButton->hide();
    m_modes = new Segmented(Segmented::SelectOne);
    auto listGlyph = [](QPainter &p, const QRectF &r, const QColor &c) {
        for (int i = 0; i < 4; ++i)
            p.fillRect(QRectF(r.center().x() - 7, r.center().y() - 5.5 + i * 3.4, 14, 1.6), c);
    };
    auto albumGlyph = [](QPainter &p, const QRectF &r, const QColor &c) {
        p.fillRect(QRectF(r.center().x() - 7, r.center().y() - 5.5, 5, 5), c);
        for (int i = 0; i < 4; ++i)
            p.fillRect(QRectF(r.center().x() - 0.5, r.center().y() - 5.5 + i * 3.4, 7.5, 1.6), c);
        p.fillRect(QRectF(r.center().x() - 7, r.center().y() + 1.5, 5, 1.6), c);
    };
    auto gridGlyph = [](QPainter &p, const QRectF &r, const QColor &c) {
        for (int i = 0; i < 2; ++i)
            for (int j = 0; j < 2; ++j)
                p.fillRect(QRectF(r.center().x() - 6.5 + i * 7, r.center().y() - 5.5 + j * 6, 5.5, 4.8), c);
    };
    auto flowGlyph = [](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        const QPointF o = r.center();
        p.drawRect(QRectF(o.x() - 3, o.y() - 5, 6, 7));
        QPolygonF l, rr;
        l << QPointF(o.x() - 8, o.y() - 3.5) << QPointF(o.x() - 4.5, o.y() - 5) << QPointF(o.x() - 4.5, o.y() + 2) << QPointF(o.x() - 8, o.y() + 1);
        rr << QPointF(o.x() + 4.5, o.y() - 5) << QPointF(o.x() + 8, o.y() - 3.5) << QPointF(o.x() + 8, o.y() + 1) << QPointF(o.x() + 4.5, o.y() + 2);
        p.drawPolygon(l);
        p.drawPolygon(rr);
        p.fillRect(QRectF(o.x() - 6, o.y() + 4, 12, 1.4), c);
        p.restore();
    };
    auto list10 = [](QPainter &p, const QRectF &r, const QColor &c) {
        for (int i = 0; i < 5; ++i)
            p.fillRect(QRectF(r.center().x() - 6.5, r.center().y() - 4.5 + i * 2.25, 13, 0.9), c);
    };
    auto album10 = [](QPainter &p, const QRectF &r, const QColor &c) {
        p.fillRect(QRectF(r.center().x() - 6.5, r.center().y() - 4.5, 4.5, 2.5), c);
        p.fillRect(QRectF(r.center().x() - 6.5, r.center().y() - 1, 4.5, 2.5), c);
        for (int i = 0; i < 5; ++i)
            p.fillRect(QRectF(r.center().x() - 1, r.center().y() - 4.5 + i * 2.25, 7.5, 0.9), c);
    };
    auto grid10 = [](QPainter &p, const QRectF &r, const QColor &c) {
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j)
                p.fillRect(QRectF(r.center().x() - 5.25 + i * 3.75, r.center().y() - 3.25 + j * 3.75, 2.75, 2.75), c);
    };
    auto flow10 = [](QPainter &p, const QRectF &r, const QColor &c) {
        const QPointF o = r.center();
        p.fillRect(QRectF(o.x() - 6.5, o.y() - 4.5, 0.9, 9), c);
        p.fillRect(QRectF(o.x() + 5.6, o.y() - 4.5, 0.9, 9), c);
        p.fillRect(QRectF(o.x() - 4.5, o.y() - 4, 9, 8), c);
        p.fillRect(QRectF(o.x() - 2.75, o.y() - 2.8, 0.6, 5.6), QColor(255, 255, 255, 120));
        p.fillRect(QRectF(o.x() + 2.15, o.y() - 2.8, 0.6, 5.6), QColor(255, 255, 255, 120));
    };
    const QList<Segmented::Glyph> glyphs = v10 ? QList<Segmented::Glyph>{list10, album10, grid10, flow10}
                                               : QList<Segmented::Glyph>{listGlyph, albumGlyph, gridGlyph, flowGlyph};
    for (const Segmented::Glyph &g : glyphs)
        m_modes->addSegment(g, v10 ? 25 : 28);
    m_modes->setSegmentToolTip(0, tr("List"));
    m_modes->setSegmentToolTip(1, tr("Album List"));
    m_modes->setSegmentToolTip(2, tr("Grid"));
    m_modes->setSegmentToolTip(3, tr("Cover Flow"));
    connect(m_modes, &Segmented::clicked, this, [this](int s) { setViewMode(ViewMode(s)); });
    tl->addWidget(m_modes);
    if (!v11)
        tl->addSpacing(v10 ? 33 : 8);
    m_search = new SearchField;
    m_search->setPlaceholder(tr("Search Music"));
    m_search->setPreferredWidth(v10 ? 135 : 160);
    if (v10) {
        m_search->setProperty("aquaGlass", QColor(54, 54, 54));
        m_search->setProperty("aquaGlassScale", 1.12);
        m_search->setProperty("aquaTextLeft", 26);
    }
    if (v10 || v11 || v12) {
        auto *menu = new QMenu(this);
        QActionGroup *g = new QActionGroup(menu);
        const QStringList choices = v11 ? QStringList{tr("Search Entire Library")} : QStringList{tr("All"), tr("Artists"), tr("Albums"), tr("Composers"), tr("Songs")};
        int field = 0;
        for (const QString &t : choices) {
            QAction *a = menu->addAction(t);
            a->setCheckable(true);
            a->setChecked(t == choices.first());
            if (t == choices.first())
                m_searchAll = a;
            g->addAction(a);
            connect(a, &QAction::triggered, this, [this, field] {
                m_catalog = false;
                m_model->setFilterField(field);
                m_search->setPlaceholder(m_moj ? tr("Search") : m_mav ? tr("Search Library") : tr("Search Music"));
                showLibrarySearch();
            });
            ++field;
        }
        menu->addSeparator();
        QAction *am = menu->addAction(tr("Search Apple Music"));
        am->setCheckable(true);
        g->addAction(am);
        connect(am, &QAction::triggered, this, [this] {
            m_catalog = true;
            m_search->setPlaceholder(tr("Search Apple Music"));
            showCatalogSearch();
        });
        m_search->setMenu(menu);
    }
    if (v12)
        m_search->setPreferredWidth(206);
    if (v10) {
        QPalette pal = m_search->edit()->palette();
        pal.setColor(QPalette::PlaceholderText, QColor(128, 128, 128));
        m_search->edit()->setPalette(pal);
    }
    if (v11) {
        m_search->setPreferredWidth(166);
        QPalette pal = m_search->edit()->palette();
        pal.setColor(QPalette::PlaceholderText, QColor(112, 112, 112));
        m_search->edit()->setPalette(pal);
        QFont hf = Theme::font(13);
        hf.setFamily(Theme::helveticaFamily());
        m_search->edit()->setFont(hf);
    }
    if (v11) {
        auto *box = new QWidget;
        auto *bl = new QVBoxLayout(box);
        bl->setContentsMargins(0, 6, 0, 0);
        bl->addWidget(m_search);
        tl->addWidget(box);
    } else {
        tl->addWidget(m_search);
    }
    if (v10)
        tl->addSpacing(18);
    else if (v11)
        tl->addSpacing(37);
    titleBar()->setToolbarVisible(true);
    if (Theme::mojave()) {
        titleBar()->setCompact(true);
        titleBar()->toolbar()->setFixedHeight(45);
        m_lcd->setFixedHeight(45);
    }
    else if (m_mav) {
        titleBar()->setCompact(true);
        titleBar()->setCompactLightsTop(true);
        titleBar()->toolbar()->setMinimumHeight(61);
        if (!Theme::dark())
            titleBar()->setBackground([](QPainter &p, const QRectF &r, bool active) {
                QLinearGradient g(r.topLeft(), r.bottomLeft());
                g.setColorAt(0, QColor(238, 238, 238));
                g.setColorAt(0.3, QColor(233, 233, 233));
                g.setColorAt(0.5, QColor(219, 219, 219));
                g.setColorAt(0.68, QColor(205, 205, 205));
                g.setColorAt(0.9, QColor(196, 196, 196));
                g.setColorAt(1, QColor(205, 205, 205));
                p.fillRect(r, g);
                if (!active)
                    p.fillRect(r, QColor(236, 236, 236, 150));
                p.fillRect(QRectF(r.left(), r.bottom() - 1, r.width(), 1), QColor(123, 123, 123));
            });
        titleBar()->setMiniPlayerButton(true);
        connect(titleBar(), &TitleBar::miniPlayerClicked, this, [this] {
            QWidget *body = centralWidget();
            if (!body)
                return;
            static QSize full;
            if (body->isVisible()) {
                full = size();
                body->hide();
                setMinimumHeight(0);
                resize(width(), height() - body->height());
            } else {
                body->show();
                if (full.isValid())
                    resize(width(), full.height());
            }
        });
    }
}

void ITunesWindow::buildBottomBar()
{
    BottomBar *bar = bottomBar(24);
    static bool shuffleOn = false;
    static Player::Repeat repeatMode = Player::RepeatOff;
    auto *plus = new GradientButton(GradientButton::plus());
    plus->setToolTip(tr("Create a playlist"));
    m_shuffle = new GradientButton(shuffleGlyph(&shuffleOn));
    m_shuffle->setToolTip(tr("Shuffle"));
    m_repeat = new GradientButton(repeatGlyph(&repeatMode));
    m_repeat->setToolTip(tr("Repeat"));
    m_artButton = new GradientButton(artGlyph);
    m_artButton->setToolTip(tr("Show or hide item artwork"));
    auto *lyrics = new GradientButton(lyricsGlyph);
    lyrics->setToolTip(tr("Show or hide lyrics"));
    connect(lyrics, &GradientButton::clicked, this, [this] { setLyricsVisible(!m_lyrics->isVisible()); });
    bar->layout()->setSpacing(-1);
    if (!m_mav) {
        bar->setColors(QColor(228, 228, 228), QColor(179, 179, 179), QColor(104, 104, 104));
        bar->layout()->setSpacing(0);
        bar->layout()->setContentsMargins(13, 0, 0, 0);
        for (GradientButton *b : {plus, m_shuffle, m_repeat, m_artButton, lyrics}) {
            b->setProperty("aquaBare", true);
            b->setFixedWidth(38);
        }
    }
    for (GradientButton *b : {plus, m_shuffle, m_repeat, m_artButton, lyrics})
        bar->layout()->addWidget(b);
    bar->layout()->addStretch();
    connect(plus, &GradientButton::clicked, this, [this] { newPlaylist({}); });
    connect(m_shuffle, &GradientButton::clicked, this, [] { Player::instance().setShuffle(!Player::instance().shuffle()); });
    connect(m_repeat, &GradientButton::clicked, this, [] {
        Player &p = Player::instance();
        p.setRepeat(p.repeat() == Player::RepeatOff ? Player::RepeatAll : p.repeat() == Player::RepeatAll ? Player::RepeatOne : Player::RepeatOff);
    });
    connect(m_artButton, &GradientButton::clicked, this, [this] {
        m_art->setVisible(!m_art->isVisible());
        QSettings().setValue(QStringLiteral("ShowArtwork"), m_art->isVisible());
    });
    connect(&Player::instance(), &Player::modesChanged, this, [] {
        shuffleOn = Player::instance().shuffle();
        repeatMode = Player::instance().repeat();
    });
    shuffleOn = Player::instance().shuffle();
    repeatMode = Player::instance().repeat();
}

void ITunesWindow::updateModes()
{
    m_shuffle->update();
    m_repeat->update();
    if (QAction *a = m_act.value(QStringLiteral("shuffle")))
        a->setChecked(Player::instance().shuffle());
    for (int i = 0; i < 3; ++i)
        if (QAction *a = m_act.value(QStringLiteral("repeat%1").arg(i)))
            a->setChecked(int(Player::instance().repeat()) == i);
}

void ITunesWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    const QString appName = Aqua::Theme::appDisplayName(QStringLiteral("mavernix-itunes"), QStringLiteral("Music"));
    AppInfo info;
    info.name = appName;
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix %1").arg(appName);
    info.icon = QApplication::windowIcon();
    info.preferences = [this] { showPrefs(); };
    addAppMenu(bar, this, info);

    auto act = [this](QMenu *m, const QString &id, const QString &text, const QKeySequence &key, const std::function<void()> &fn) {
        QAction *a = m->addAction(text);
        if (!key.isEmpty())
            a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        if (!id.isEmpty())
            m_act.insert(id, a);
        return a;
    };
    auto seq = [](const char *s) { return QKeySequence(QString::fromLatin1(s)); };

    QMenu *file = bar->addMenu(tr("File"));
    act(file, QString(), tr("New Playlist"), QKeySequence::New, [this] { newPlaylist({}); });
    act(file, QString(), tr("New Playlist from Selection"), seq("Ctrl+Shift+N"), [this] { newPlaylist(selectedIds()); });
    file->addSeparator();
    act(file, QString(), tr("Add to Library…"), QKeySequence::Open, [this] {
        QStringList pats;
        for (const QString &s : Library::audioSuffixes())
            pats << QStringLiteral("*.") + s;
        const QStringList files = Aqua::getOpenFileNames(this, tr("Add to Library"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
                                                         tr("Audio Files (%1)").arg(pats.join(QLatin1Char(' '))));
        if (!files.isEmpty())
            addFiles(files, false);
    });
    act(file, QString(), tr("Add Folder to Library…"), QKeySequence(), [this] {
        const QString dir = Aqua::getExistingDirectory(this, tr("Add to Library"), QStandardPaths::writableLocation(QStandardPaths::MusicLocation));
        if (!dir.isEmpty())
            addFiles({dir}, false);
    });
    act(file, QString(), tr("Import Playlist…"), QKeySequence(), [this] {
        const QStringList files = Aqua::getOpenFileNames(this, tr("Import Playlist"),
                                                                QStandardPaths::writableLocation(QStandardPaths::MusicLocation),
                                                                tr("Playlists (*.m3u *.m3u8 *.pls)"));
        QString last;
        for (const QString &f : files)
            last = Library::instance().importPlaylistFile(f);
        if (!last.isEmpty()) {
            m_source = last;
            fillSources();
            showSource();
        }
    });
    act(file, QString(), tr("Export Playlist…"), QKeySequence(), [this] {
        const Playlist *pl = Library::instance().playlist(m_source);
        if (!pl || pl->kind == Playlist::Remote) {
            alert(this, tr("Select a playlist of songs on this computer to export."), QString(), {tr("OK")});
            return;
        }
        const QString f = Aqua::getSaveFileName(this, tr("Export Playlist"),
                                                       QStandardPaths::writableLocation(QStandardPaths::MusicLocation) + QLatin1Char('/')
                                                           + pl->name + QStringLiteral(".m3u8"),
                                                       tr("Playlist (*.m3u8 *.m3u)"));
        if (!f.isEmpty() && !Library::instance().exportPlaylist(m_source, f))
            alert(this, tr("The playlist couldn't be exported."), QString(), {tr("OK")});
    });
    QMenu *libMenu = file->addMenu(tr("Library"));
    act(libMenu, QString(), tr("Update from Music Folder"), QKeySequence(), [] {
        Library::instance().add({QStandardPaths::writableLocation(QStandardPaths::MusicLocation)});
    });
    act(libMenu, QString(), tr("Remove Missing Songs"), QKeySequence(), [this] {
        QVector<int> missing;
        for (const Track &t : Library::instance().tracks())
            if (!QFileInfo::exists(t.path))
                missing << t.id;
        if (missing.isEmpty()) {
            alert(this, tr("All of the songs in your library were found."), QString(), {tr("OK")});
            return;
        }
        if (alert(this, tr("%n song(s) could not be found. Remove them from your library?", nullptr, int(missing.size())), QString(),
                  {tr("Remove"), tr("Cancel")}, 1) == 0)
            Library::instance().remove(missing, false);
    });
    file->addSeparator();
    act(file, QString(), tr("Get Info"), seq("Ctrl+I"), [this] { getInfo(); });
    QMenu *rating = file->addMenu(tr("Rating"));
    for (int i = 0; i <= 5; ++i)
        act(rating, QString(), i == 0 ? tr("None") : QString(i, QChar(0x2605)), QKeySequence(QStringLiteral("Ctrl+%1").arg(i)), [this, i] {
            for (int id : selectedIds())
                Library::instance().setRating(id, i * 20);
        });
    act(file, QString(), tr("Show in Folder"), seq("Ctrl+Shift+R"), [this] { showInFolder(); });
    file->addSeparator();
    act(file, QString(), tr("Close Window"), QKeySequence::Close, [this] { close(); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, QString(), tr("Undo"), QKeySequence::Undo, [] {})->setEnabled(false);
    edit->addSeparator();
    act(edit, QString(), tr("Copy"), QKeySequence::Copy, [this] {
        if (QWidget *f = QApplication::focusWidget(); f && f != m_view && qobject_cast<QLineEdit *>(f))
            return static_cast<QLineEdit *>(f)->copy();
        QStringList lines;
        for (int id : selectedIds())
            if (const Track *t = Library::instance().track(id))
                lines << QStringLiteral("%1\t%2\t%3").arg(t->displayTitle(), t->artist, t->album);
        QApplication::clipboard()->setText(lines.join(QLatin1Char('\n')));
    });
    act(edit, QString(), tr("Delete"), seq("Backspace"), [this] { deleteSelected(); });
    act(edit, QString(), tr("Select All"), QKeySequence::SelectAll, [this] {
        if (QWidget *f = QApplication::focusWidget(); f && qobject_cast<QLineEdit *>(f))
            return static_cast<QLineEdit *>(f)->selectAll();
        m_view->selectAll();
    });
    act(edit, QString(), tr("Select None"), seq("Ctrl+Shift+A"), [this] { m_view->clearSelection(); });
    edit->addSeparator();
    act(edit, QString(), tr("Find"), QKeySequence::Find, [this] { m_search->edit()->setFocus(); });

    QMenu *view = bar->addMenu(tr("View"));
    auto *g = new QActionGroup(this);
    const QStringList modes = {tr("as List"), tr("as Album List"), tr("as Grid"), tr("as Cover Flow")};
    for (int i = 0; i < 4; ++i) {
        QAction *a = act(view, QStringLiteral("mode%1").arg(i), modes[i], QKeySequence(QStringLiteral("Ctrl+Alt+%1").arg(i + 3)),
                         [this, i] { setViewMode(ViewMode(i)); });
        a->setCheckable(true);
        g->addAction(a);
    }
    view->addSeparator();
    act(view, QString(), tr("Show Artwork"), seq("Ctrl+G"), [this] {
        m_art->setVisible(!m_art->isVisible());
        QSettings().setValue(QStringLiteral("ShowArtwork"), m_art->isVisible());
    });
    act(view, QStringLiteral("lyrics"), tr("Show Lyrics"), seq("Ctrl+Alt+L"), [this] { setLyricsVisible(!m_lyrics->isVisible()); });
    act(view, QString(), tr("View Options…"), seq("Ctrl+J"), [this] {
        QMetaObject::invokeMethod(m_view->header(), "customContextMenuRequested", Q_ARG(QPoint, QPoint(40, 10)));
    });

    QMenu *controls = bar->addMenu(tr("Controls"));
    QAction *play = act(controls, QStringLiteral("play"), tr("Play"), seq("Space"), [this] { playPause(); });
    act(controls, QString(), tr("Stop"), seq("Ctrl+."), [] { Player::instance().stop(); });
    act(controls, QString(), tr("Next"), seq("Ctrl+Right"), [] { Player::instance().next(); });
    act(controls, QString(), tr("Previous"), seq("Ctrl+Left"), [] { Player::instance().previous(); });
    act(controls, QString(), tr("Go to Current Song"), seq("Ctrl+L"), [this] { goToCurrent(); });
    act(controls, QString(), tr("Show Up Next"), seq("Ctrl+Alt+U"), [this] {
        showUpNext(this, m_lcd->mapToGlobal(QPoint(m_lcd->width() / 2, m_lcd->height())));
    });
    controls->addSeparator();
    QAction *sh = act(controls, QStringLiteral("shuffle"), tr("Shuffle"), QKeySequence(), [] { Player::instance().setShuffle(!Player::instance().shuffle()); });
    sh->setCheckable(true);
    QMenu *rep = controls->addMenu(tr("Repeat"));
    auto *rg = new QActionGroup(this);
    const QStringList reps = {tr("Off"), tr("All"), tr("One")};
    for (int i = 0; i < 3; ++i) {
        QAction *a = act(rep, QStringLiteral("repeat%1").arg(i), reps[i], QKeySequence(), [i] { Player::instance().setRepeat(Player::Repeat(i)); });
        a->setCheckable(true);
        rg->addAction(a);
    }
    controls->addSeparator();
    act(controls, QString(), tr("Increase Volume"), seq("Ctrl+Up"), [this] {
        Player::instance().setVolume(Player::instance().volume() + 0.1f);
        m_volume->setValue(Player::instance().volume());
    });
    act(controls, QString(), tr("Decrease Volume"), seq("Ctrl+Down"), [this] {
        Player::instance().setVolume(Player::instance().volume() - 0.1f);
        m_volume->setValue(Player::instance().volume());
    });
    connect(controls, &QMenu::aboutToShow, play, [play] { play->setText(Player::instance().isPlaying() ? tr("Pause") : tr("Play")); });

    addWindowMenu(bar, this);
    addHelpMenu(bar, appName,
                tr("<h2>%1 Help</h2>"
                   "<p><b>Adding music.</b> %1 reads your Music folder the first time it opens. Choose File &gt; Add to Library, "
                   "or drag songs and folders onto the window, to add more.</p>"
                   "<p><b>Playing.</b> Double-click a song, or press the Space bar. Click the time at the right of the display to "
                   "see the time remaining or the song's length; drag along the bar to move through the song.</p>"
                   "<p><b>Playlists.</b> Click + at the bottom left, then drag songs onto the playlist. Smart playlists fill themselves.</p>"
                   "<p><b>Views.</b> The four buttons at the top right show songs as a list, a list by album, a grid of covers, "
                   "or Cover Flow.</p>"
                   "<p>The library is kept in ~/.local/share/Mavernix/iTunes; your music files stay where they are.</p>").arg(appName));
}

void ITunesWindow::fillSources()
{
    m_filling = true;
    QStandardItemModel *model = m_sources->model();
    model->clear();
    QStandardItem *libGroup = m_sources->addGroup(tr("Library"));
    QStandardItem *music = nullptr, *current = nullptr;
    if (m_moj) {
        const struct { int tab; const char *name; const char *icon; } views[] = {
            {5, "Recently Added", "recent"}, {2, "Artists", "artists"}, {1, "Albums", "albums"},
            {0, "Songs", "songs"}, {3, "Genres", "genres"}};
        for (const auto &v : views) {
            QStandardItem *it = m_sources->addItem(libGroup, mojIcon(QLatin1String(v.icon)), tr(v.name), QStringLiteral("view:%1").arg(v.tab));
            if (v.tab == 1)
                music = it;
            if (m_tab == v.tab && m_source == QLatin1String("music"))
                current = it;
        }
    } else {
        music = m_sources->addItem(libGroup, musicIcon(), tr("Music"), QStringLiteral("music"));
        current = m_source == QLatin1String("music") ? music : nullptr;
    }
    if (Cider::enabled() || Cider::instance().isConnected()) {
        QStandardItem *am = m_sources->addGroup(tr("Apple Music"));
        QStandardItem *songs = m_sources->addItem(am, musicIcon(), tr("Songs"), QStringLiteral("am:songs"));
        if (m_source == QLatin1String("am:songs"))
            current = songs;
        for (const Playlist &p : Library::instance().playlists()) {
            if (p.kind != Playlist::Remote)
                continue;
            QStandardItem *it = m_sources->addItem(am, playlistIcon(), p.name, p.id);
            if (p.id == m_source)
                current = it;
        }
    }
    const QList<IDeviceInfo> devs = DeviceManager::instance().devices();
    if (!devs.isEmpty()) {
        QStandardItem *devGroup = m_sources->addGroup(tr("Devices"));
        for (const IDeviceInfo &d : devs) {
            const QString sid = QStringLiteral("device:") + d.id;
            QStandardItem *it = m_sources->addItem(devGroup, QIcon(), d.name, sid);
            if (sid == m_source)
                current = it;
        }
    }
    QStandardItem *pls = m_sources->addGroup(m_moj ? tr("Music Playlists") : tr("Playlists"));
    if (m_moj)
        m_sources->addItem(pls, mojIcon(QStringLiteral("genius")), tr("Genius"), QStringLiteral("genius"));
    for (const Playlist &p : Library::instance().playlists()) {
        if (p.kind == Playlist::Remote)
            continue;
        const QIcon icon = m_moj ? mojIcon(p.kind == Playlist::Smart ? QStringLiteral("smart") : QStringLiteral("playlist"))
                                 : p.kind == Playlist::Smart ? smartIcon() : playlistIcon();
        QStandardItem *it = m_sources->addItem(pls, icon, p.name, p.id);
        if (p.id == m_source)
            current = it;
    }
    if (m_moj && m_source == QLatin1String("genius"))
        for (int r = 0; pls->child(r); ++r)
            if (pls->child(r)->data(IdRole).toString() == m_source)
                current = pls->child(r);
    if (!current && m_moj && m_source == QLatin1String("music")) {
        m_sources->expandAll();
        m_sources->setCurrentIndex(QModelIndex());
        m_filling = false;
        return;
    }
    if (!current) {
        current = music;
        m_source = QStringLiteral("music");
    }
    m_sources->expandAll();
    m_sources->setCurrentIndex(current->index());
    m_filling = false;
}

void ITunesWindow::showSource()
{
    if (m_source.startsWith(QLatin1String("device:")) && m_devicePage) {
        m_devicePage->setDevice(m_source.mid(7));
        if (m_browse)
            m_browse->hide();
        if (m_album)
            m_album->hide();
        m_stack->setCurrentWidget(m_devicePage);
        return;
    }
    const QVector<int> sel = m_view->selectedIds();
    const int scroll = m_view->verticalScrollBar()->value();
    const Playlist *pl = Library::instance().playlist(m_source);
    const bool appleMusic = m_source == QLatin1String("am:songs");
    const bool ordered = pl != nullptr || m_source == QLatin1String("genius");
    QVector<int> ids = pl ? Library::instance().playlistTracks(m_source)
                       : appleMusic ? Library::instance().remoteIds()
                                    : Library::instance().allIds() + Library::instance().remoteIds();
    const bool genius = m_source == QLatin1String("genius");
    if (genius) {
        int seed = Player::instance().current();
        if (!Library::instance().track(seed))
            seed = sel.isEmpty() ? (ids.isEmpty() ? 0 : ids.first()) : sel.first();
        const Track *s = Library::instance().track(seed);
        QVector<int> same, rest;
        for (int id : ids) {
            const Track *t = Library::instance().track(id);
            if (!s || !t || t->genre.compare(s->genre, Qt::CaseInsensitive) != 0)
                continue;
            (t->displayArtist() == s->displayArtist() ? same : rest) << id;
        }
        ids = same + rest;
    }
    if (m_browse && m_browse->isVisible() && !m_browseValue.isEmpty() && (m_tab == 2 || m_tab == 3)) {
        QVector<int> keep;
        for (int id : ids) {
            const Track *t = Library::instance().track(id);
            if (!t)
                continue;
            QString n = m_tab == 3 ? t->genre : t->displayArtist();
            if (n.isEmpty())
                n = m_tab == 3 ? tr("Unknown Genre") : tr("Unknown Artist");
            if (n.toLower() == m_browseValue)
                keep << id;
        }
        ids = keep;
    }
    m_model->setSource(ids, ordered);
    if (ordered)
        m_view->header()->setSortIndicator(-1, Qt::AscendingOrder);
    else if (m_model->sortColumn() >= 0)
        m_view->header()->setSortIndicator(m_model->sortColumn(), m_model->sortOrder());
    for (int id : sel)
        if (m_model->rowOf(id) >= 0)
            m_view->selectionModel()->select(m_model->index(m_model->rowOf(id), 0),
                                             QItemSelectionModel::Select | QItemSelectionModel::Rows);
    m_view->verticalScrollBar()->setValue(scroll);
    if (m_mode == Grid)
        m_grid->setTracks(m_model->ids());
    if (m_mode == Flow)
        m_flow->setTracks(m_model->ids());
    m_search->setPlaceholder(pl || genius ? tr("Search Playlist") : appleMusic ? tr("Search Apple Music") : m_moj ? tr("Search") : m_mav ? tr("Search Library") : tr("Search Music"));
    updateStatus();
}

void ITunesWindow::setViewMode(ViewMode m)
{
    if (m != m_mode && m_album)
        m_album->hide();
    if (m == Flow) {
        if (m_catalog) {
            m_catalog = false;
            if (m_searchAll)
                m_searchAll->setChecked(true);
        }
        if (m_moj && m_page != 0) {
            m_page = 0;
            m_nav->current = 0;
            m_nav->update();
        }
        if (m_source.startsWith(QLatin1String("device:"))) {
            m_source = QStringLiteral("music");
            fillSources();
            showSource();
        }
    }
    m_mode = m;
    m_modes->setSelected(int(m));
    if (QAction *a = m_act.value(QStringLiteral("mode%1").arg(int(m))))
        a->setChecked(true);
    m_model->setAlbumMode(m == AlbumList);
    m_view->setColumnHidden(TrackModel::AlbumArt, m != AlbumList);
    m_flow->setVisible(m == Flow);
    if (m == Grid)
        m_stack->setCurrentIndex(1);
    else
        m_stack->setCurrentWidget(m_flowSplit);
    if (m == Grid)
        m_grid->setTracks(m_model->ids());
    if (m == Flow) {
        m_flow->setTracks(m_model->ids());
        if (!m_view->selectedIds().isEmpty())
            m_flow->showTrack(m_view->selectedIds().first());
        m_flow->show();
        const QList<int> sizes = m_flowSplit->sizes();
        if (sizes.size() == 2 && sizes[0] < 120) {
            const int total = qMax(500, m_flowSplit->height());
            m_flowSplit->setSizes({total * 55 / 100, total * 45 / 100});
        }
        m_flow->update();
        m_flow->setFocus();
    }
    QSettings().setValue(QStringLiteral("ViewMode"), int(m));
}

void ITunesWindow::setLyricsVisible(bool on)
{
    m_lyrics->setVisible(on);
    m_lyricsButton->setSelected(0, on);
    if (QAction *a = m_act.value(QStringLiteral("lyrics")))
        a->setText(on ? tr("Hide Lyrics") : tr("Show Lyrics"));
    QSettings().setValue(QStringLiteral("ShowLyrics"), on);
    if (on) {
        m_lyrics->setTrack(Player::instance().current());
        m_lyrics->setPosition(Player::instance().position());
    }
}

void ITunesWindow::updateStatus()
{
    bottomBar(24)->setText(Library::instance().totals(m_model->ids()));
}

QVector<int> ITunesWindow::selectedIds() const
{
    return m_mode == Grid ? m_grid->selectedIds() : m_view->selectedIds();
}

void ITunesWindow::playId(int id)
{
    const QVector<int> list = m_model->ids();
    const int at = int(list.indexOf(id));
    if (at < 0)
        return;
    m_playingSource = m_source;
    Player::instance().play(list, at);
}

void ITunesWindow::playPause()
{
    Player &p = Player::instance();
    if (p.current()) {
        p.playPause();
        return;
    }
    const QVector<int> sel = selectedIds();
    const QVector<int> list = m_model->ids();
    if (!sel.isEmpty())
        playId(sel.first());
    else if (!list.isEmpty())
        p.play(list, 0);
}

void ITunesWindow::goToCurrent()
{
    const int id = Player::instance().current();
    if (!id)
        return;
    if (m_model->rowOf(id) < 0) {
        m_source = m_playingSource.isEmpty() ? QStringLiteral("music") : m_playingSource;
        m_search->edit()->clear();
        fillSources();
        showSource();
    }
    if (m_mode == Grid)
        setViewMode(List);
    m_view->selectId(id);
}

void ITunesWindow::deleteSelected()
{
    if (m_mode == Grid)
        return;
    const Playlist *pl = Library::instance().playlist(m_source);
    if ((pl && pl->kind != Playlist::User) || m_source == QLatin1String("am:songs"))
        return;
    QModelIndexList rows = m_view->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return;
    if (pl) {
        QVector<int> idx;
        const QVector<int> listed = m_model->ids();
        for (const QModelIndex &r : rows) {
            const int id = listed.value(r.row());
            const int at = int(pl->tracks.indexOf(id));
            if (at >= 0)
                idx << at;
        }
        Library::instance().removeFromPlaylist(m_source, idx);
        return;
    }
    const QVector<int> ids = selectedIds();
    const int a = alert(this, ids.size() == 1 ? tr("Are you sure you want to delete the selected song from your iTunes library?")
                                              : tr("Are you sure you want to delete the selected songs from your iTunes library?"),
                        tr("They will also be removed from any playlists they are in."), {tr("Remove"), tr("Cancel")}, 1);
    if (a != 0)
        return;
    const int b = alert(this, tr("Do you want to move the selected songs to the Trash, or keep them in your Music folder?"),
                        tr("Moving files to the Trash removes them from your computer."), {tr("Move to Trash"), tr("Keep Files"), tr("Cancel")}, 2);
    if (b == 2)
        return;
    if (ids.contains(Player::instance().current()))
        Player::instance().stop();
    Library::instance().remove(ids, b == 0);
}

void ITunesWindow::newPlaylist(const QVector<int> &tracks)
{
    QString name = tr("untitled playlist");
    QStringList names;
    for (const Playlist &p : Library::instance().playlists())
        names << p.name;
    for (int i = 2; names.contains(name); ++i)
        name = tr("untitled playlist %1").arg(i);
    bool ok = false;
    name = QInputDialog::getText(this, tr("New Playlist"), tr("Playlist name:"), QLineEdit::Normal, name, &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    m_source = Library::instance().addPlaylist(name.trimmed(), tracks);
    fillSources();
    showSource();
}

void ITunesWindow::renamePlaylist(const QString &id)
{
    const Playlist *p = Library::instance().playlist(id);
    if (!p)
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("Rename Playlist"), tr("Playlist name:"), QLineEdit::Normal, p->name, &ok);
    if (ok)
        Library::instance().renamePlaylist(id, name);
}

void ITunesWindow::getInfo()
{
    const QVector<int> ids = selectedIds();
    if (!ids.isEmpty())
        InfoPanel::open(ids, m_model->ids(), this);
}

void ITunesWindow::showInFolder()
{
    const QVector<int> ids = selectedIds();
    if (const Track *t = Library::instance().track(ids.value(0)); t && !t->isRemote())
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(t->path).absolutePath()));
}

void ITunesWindow::showPrefs()
{
    static QPointer<Panel> panel;
    if (panel) {
        panel->raise();
        return;
    }
    panel = new Panel;
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setTitle(tr("General"));
    auto *body = new QWidget;
    auto *form = new QFormLayout(body);
    form->setContentsMargins(24, 18, 24, 18);
    form->setLabelAlignment(Qt::AlignRight);
    auto *folder = new QLabel(QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::MusicLocation)));
    folder->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(tr("Music folder:"), folder);
    auto *scan = new QCheckBox(tr("Add new songs from the Music folder when iTunes opens"));
    scan->setChecked(QSettings().value(QStringLiteral("ScanAtLaunch"), true).toBool());
    form->addRow(QString(), scan);
    auto *checks = new QCheckBox(tr("Show list check boxes"));
    checks->setChecked(true);
    checks->setEnabled(false);
    form->addRow(tr("Show:"), checks);
    connect(scan, &QCheckBox::toggled, panel, [](bool on) { QSettings().setValue(QStringLiteral("ScanAtLaunch"), on); });

    auto *sep = new QFrame;
    sep->setFrameShape(QFrame::HLine);
    sep->setFrameShadow(QFrame::Sunken);
    form->addRow(sep);
    auto *useCider = new QCheckBox(tr("Play Apple Music through Cider"));
    useCider->setChecked(Cider::enabled());
    form->addRow(tr("Apple Music:"), useCider);
    auto *cmd = new QLineEdit(Cider::command());
    cmd->setPlaceholderText(tr("cider, an AppImage, or flatpak run sh.cider.Cider"));
    form->addRow(tr("Cider command:"), cmd);
    auto *tok = new QLineEdit(Cider::token());
    tok->setEchoMode(QLineEdit::Password);
    tok->setPlaceholderText(tr("Only if Cider asks for one"));
    form->addRow(tr("App token:"), tok);
    auto *hide = new QCheckBox(tr("Keep Cider's window hidden"));
    hide->setChecked(Cider::hidden());
    form->addRow(QString(), hide);
    connect(hide, &QCheckBox::toggled, panel, [](bool on) { QSettings().setValue(QStringLiteral("Cider/Hide"), on); });
    auto *quitToo = new QCheckBox(tr("Quit Cider when iTunes quits"));
    quitToo->setChecked(Cider::quitWithITunes());
    form->addRow(QString(), quitToo);
    connect(quitToo, &QCheckBox::toggled, panel, [](bool on) { Cider::setQuitWithITunes(on); });
    auto *showCider = new QPushButton(tr("Show Cider (to Sign In)"));
    form->addRow(QString(), showCider);
    connect(showCider, &QPushButton::clicked, this, [] { Cider::instance().showWindow(); });
    auto *takeover = new QPushButton(Cider::tookOver() ? tr("Let Cider Open on Its Own") : tr("Open iTunes When Cider Is Opened"));
    form->addRow(QString(), takeover);
    auto *note = new QLabel(tr("In Cider, turn on Settings › Connectivity › WebSockets API (port 10767). "
                               "Cider runs out of sight on a display of its own; use Show Cider the first time, to sign in."));
    note->setWordWrap(true);
    note->setFont(Theme::font(11));
    note->setForegroundRole(QPalette::PlaceholderText);
    form->addRow(QString(), note);
    connect(useCider, &QCheckBox::toggled, this, [this](bool on) {
        Cider::setEnabled(on);
        if (on)
            Cider::instance().start();
        fillSources();
    });
    connect(cmd, &QLineEdit::editingFinished, panel, [cmd] { QSettings().setValue(QStringLiteral("Cider/Command"), cmd->text().trimmed()); });
    connect(tok, &QLineEdit::editingFinished, panel, [tok] { QSettings().setValue(QStringLiteral("Cider/Token"), tok->text().trimmed()); });
    connect(takeover, &QPushButton::clicked, this, [this, takeover, useCider] {
        const bool undo = Cider::tookOver();
        const QString msg = undo ? Cider::restore() : Cider::takeOver();
        takeover->setText(Cider::tookOver() ? tr("Let Cider Open on Its Own") : tr("Open iTunes When Cider Is Opened"));
        useCider->setChecked(Cider::enabled());
        alert(takeover->window(), msg, QString(), {tr("OK")});
    });
    panel->setCentralWidget(body);
    panel->resize(520, 360);
    panel->show();
}

void ITunesWindow::addFiles(const QStringList &paths, bool playFirst)
{
    if (paths.isEmpty())
        return;
    Library &lib = Library::instance();
    if (playFirst) {
        const QString first = paths.first();
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(&lib, &Library::importFinished, this, [this, first, conn] {
            disconnect(*conn);
            if (const int id = Library::instance().idForPath(first)) {
                m_source = QStringLiteral("music");
                fillSources();
                showSource();
                playId(id);
                m_view->selectId(id);
            }
        });
    }
    lib.add(paths);
}

void ITunesWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() && e->source() == nullptr)
        e->acceptProposedAction();
}

void ITunesWindow::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile()) {
            if (Library::isPlaylistFile(u.toLocalFile()))
                Library::instance().importPlaylistFile(u.toLocalFile());
            else
                files << u.toLocalFile();
        }
    addFiles(files, false);
    e->acceptProposedAction();
}

bool ITunesWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_sources->viewport()) {
        if (e->type() == QEvent::DragEnter || e->type() == QEvent::DragMove) {
            auto *de = static_cast<QDropEvent *>(e);
            const QString id = m_sources->indexAt(de->position().toPoint()).data(IdRole).toString();
            const Playlist *pl = Library::instance().playlist(id);
            const bool tracks = de->mimeData()->hasFormat(QStringLiteral("application/x-mavernix-itunes-tracks"));
            if ((tracks && pl && pl->kind == Playlist::User) || (!tracks && de->mimeData()->hasUrls()))
                de->acceptProposedAction();
            else
                de->ignore();
            return true;
        }
        if (e->type() == QEvent::Drop) {
            auto *de = static_cast<QDropEvent *>(e);
            const QString id = m_sources->indexAt(de->position().toPoint()).data(IdRole).toString();
            if (de->mimeData()->hasFormat(QStringLiteral("application/x-mavernix-itunes-tracks"))) {
                QVector<int> ids;
                for (const QByteArray &b : de->mimeData()->data(QStringLiteral("application/x-mavernix-itunes-tracks")).split(','))
                    ids << b.toInt();
                Library::instance().addToPlaylist(id, ids);
            } else {
                QStringList files;
                for (const QUrl &u : de->mimeData()->urls())
                    if (u.isLocalFile())
                        files << u.toLocalFile();
                addFiles(files, false);
            }
            de->acceptProposedAction();
            return true;
        }
    }
    return Window::eventFilter(o, e);
}

void ITunesWindow::devShow(const QString &what)
{
    if (what.startsWith(QLatin1String("tab:")) && m_nav) {
        setTab(what.mid(4).toInt());
        return;
    }
    if (what.startsWith(QLatin1String("openalbum:")) && m_album) {
        const QVector<int> all = m_model->ids();
        const Track *t = Library::instance().track(all.value(what.mid(10).toInt()));
        if (!t)
            return;
        QVector<int> ids;
        for (int id : all)
            if (const Track *o = Library::instance().track(id); o && o->albumKey() == t->albumKey())
                ids << id;
        m_album->setAlbum(ids);
        m_album->show();
        return;
    }
    if (what == QLatin1String("list"))
        setViewMode(List);
    else if (what == QLatin1String("album"))
        setViewMode(AlbumList);
    else if (what == QLatin1String("grid"))
        setViewMode(Grid);
    else if (what == QLatin1String("flow"))
        setViewMode(Flow);
    else if (what == QLatin1String("lyrics"))
        setLyricsVisible(true);
    else if (what == QLatin1String("art"))
        m_art->setVisible(true);
    else if (what == QLatin1String("info"))
        getInfo();
    else if (what == QLatin1String("prefs"))
        showPrefs();
    else if (what.startsWith(QLatin1String("select:")))
        m_view->selectId(m_model->idAt(what.mid(7).toInt()));
    else if (what.startsWith(QLatin1String("play:")))
        playId(m_model->idAt(what.mid(5).toInt()));
    else if (what.startsWith(QLatin1String("search:")))
        m_search->edit()->setText(what.mid(7));
    else if (what == QLatin1String("am"))
        m_source = QStringLiteral("am:songs"), fillSources(), showSource();
    else if (what.startsWith(QLatin1String("playlist:"))) {
        for (const Playlist &p : Library::instance().playlists())
            if (p.name == what.mid(9))
                m_source = p.id;
        fillSources();
        showSource();
    } else if (what.startsWith(QLatin1String("pos:"))) {
        m_lcd->setTrack(Player::instance().current() ? Player::instance().current() : m_model->idAt(0));
        m_lcd->setPosition(what.mid(4).toLongLong());
        m_transport->setPlaying(true);
    }
}

void InfoPanel::open(const QVector<int> &ids, const QVector<int> &list, QWidget *)
{
    auto *p = new InfoPanel(ids, list);
    p->setAttribute(Qt::WA_DeleteOnClose);
    p->show();
    p->raise();
}

InfoPanel::InfoPanel(const QVector<int> &ids, const QVector<int> &list)
    : m_ids(ids)
    , m_list(list)
{
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(14, 12, 14, 12);
    auto *tabs = new QTabWidget;
    m_summary = new QWidget;
    auto *info = new QWidget;
    auto *form = new QGridLayout(info);
    form->setContentsMargins(12, 12, 12, 12);
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(6);
    const bool multi = ids.size() > 1;
    auto field = [&](const QString &key, const QString &label, int row, int col, int span) {
        auto *l = new QLabel(label);
        l->setFont(Theme::font(11));
        auto *e = new QLineEdit;
        e->setFont(Theme::font(11));
        form->addWidget(l, row, col);
        form->addWidget(e, row + 1, col, 1, span);
        m_fields.insert(key, e);
    };
    if (!multi)
        field(QStringLiteral("title"), tr("Name"), 0, 0, 4);
    field(QStringLiteral("artist"), tr("Artist"), 2, 0, 3);
    field(QStringLiteral("year"), tr("Year"), 2, 3, 1);
    field(QStringLiteral("albumArtist"), tr("Album Artist"), 4, 0, 3);
    field(QStringLiteral("trackNo"), tr("Track Number"), 4, 3, 1);
    field(QStringLiteral("album"), tr("Album"), 6, 0, 3);
    field(QStringLiteral("discNo"), tr("Disc Number"), 6, 3, 1);
    field(QStringLiteral("composer"), tr("Composer"), 8, 0, 4);
    field(QStringLiteral("comments"), tr("Comments"), 10, 0, 4);
    field(QStringLiteral("genre"), tr("Genre"), 12, 0, 2);
    form->setColumnStretch(0, 3);
    form->setColumnStretch(3, 1);
    form->setRowStretch(14, 1);
    if (multi) {
        m_fields.value(QStringLiteral("trackNo"))->setEnabled(false);
        m_fields.value(QStringLiteral("comments"))->setEnabled(false);
    }
    tabs->addTab(m_summary, tr("Summary"));
    tabs->addTab(info, tr("Info"));
    tabs->setCurrentIndex(multi ? 1 : QSettings().value(QStringLiteral("InfoTab"), 0).toInt());
    connect(tabs, &QTabWidget::currentChanged, this, [](int i) { QSettings().setValue(QStringLiteral("InfoTab"), i); });
    v->addWidget(tabs, 1);

    auto *buttons = new QHBoxLayout;
    auto *prev = new QPushButton(tr("Previous"));
    auto *next = new QPushButton(tr("Next"));
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *ok = new QPushButton(tr("OK"));
    ok->setDefault(true);
    if (!multi) {
        buttons->addWidget(prev);
        buttons->addWidget(next);
    }
    buttons->addStretch();
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    v->addLayout(buttons);
    setCentralWidget(body);
    auto step = [this](int dir) {
        apply();
        const int at = int(m_list.indexOf(m_ids.value(0)));
        const int n = at + dir;
        if (at < 0 || n < 0 || n >= m_list.size())
            return;
        m_ids = {m_list[n]};
        load();
    };
    connect(prev, &QPushButton::clicked, this, [step] { step(-1); });
    connect(next, &QPushButton::clicked, this, [step] { step(1); });
    connect(cancel, &QPushButton::clicked, this, &QWidget::close);
    connect(ok, &QPushButton::clicked, this, [this] {
        apply();
        close();
    });
    load();
    resize(460, 470);
}

static QString fieldValue(const Track &t, const QString &key)
{
    if (key == QLatin1String("title")) return t.title;
    if (key == QLatin1String("artist")) return t.artist;
    if (key == QLatin1String("albumArtist")) return t.albumArtist;
    if (key == QLatin1String("album")) return t.album;
    if (key == QLatin1String("composer")) return t.composer;
    if (key == QLatin1String("comments")) return t.comments;
    if (key == QLatin1String("genre")) return t.genre;
    if (key == QLatin1String("year")) return t.year ? QString::number(t.year) : QString();
    if (key == QLatin1String("trackNo"))
        return t.trackNo ? (t.trackCount ? QStringLiteral("%1 of %2").arg(t.trackNo).arg(t.trackCount) : QString::number(t.trackNo)) : QString();
    if (key == QLatin1String("discNo"))
        return t.discNo ? (t.discCount ? QStringLiteral("%1 of %2").arg(t.discNo).arg(t.discCount) : QString::number(t.discNo)) : QString();
    return QString();
}

static void setField(Track &t, const QString &key, const QString &v)
{
    auto pair = [](const QString &s, int *n, int *of) {
        const QStringList parts = s.split(QRegularExpression(QStringLiteral("\\s*(of|/)\\s*")));
        *n = parts.value(0).toInt();
        *of = parts.value(1).toInt();
    };
    if (key == QLatin1String("title")) t.title = v;
    else if (key == QLatin1String("artist")) t.artist = v;
    else if (key == QLatin1String("albumArtist")) t.albumArtist = v;
    else if (key == QLatin1String("album")) t.album = v;
    else if (key == QLatin1String("composer")) t.composer = v;
    else if (key == QLatin1String("comments")) t.comments = v;
    else if (key == QLatin1String("genre")) t.genre = v;
    else if (key == QLatin1String("year")) t.year = v.toInt();
    else if (key == QLatin1String("trackNo")) pair(v, &t.trackNo, &t.trackCount);
    else if (key == QLatin1String("discNo")) pair(v, &t.discNo, &t.discCount);
}

void InfoPanel::load()
{
    const Library &lib = Library::instance();
    const Track *first = lib.track(m_ids.value(0));
    if (!first) {
        close();
        return;
    }
    setTitle(m_ids.size() > 1 ? tr("Multiple Item Information") : first->displayTitle());
    m_original.clear();
    for (auto it = m_fields.begin(); it != m_fields.end(); ++it) {
        QString v = fieldValue(*first, it.key());
        for (int id : m_ids)
            if (const Track *t = lib.track(id); t && fieldValue(*t, it.key()) != v)
                v.clear();
        it.value()->setText(v);
        m_original.insert(it.key(), v);
    }
    delete m_summary->layout();
    qDeleteAll(m_summary->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly));
    auto *grid = new QGridLayout(m_summary);
    grid->setContentsMargins(16, 16, 16, 16);
    auto *art = new QLabel;
    art->setPixmap(Library::instance().artwork(*first, 120));
    art->setFixedSize(120, 120);
    grid->addWidget(art, 0, 0, 1, 1, Qt::AlignTop);
    auto *head = new QLabel(QStringLiteral("<b>%1</b><br>%2<br>%3")
                                .arg(first->displayTitle().toHtmlEscaped(), first->artist.toHtmlEscaped(), first->album.toHtmlEscaped()));
    head->setFont(Theme::font(12));
    head->setWordWrap(true);
    grid->addWidget(head, 0, 1, Qt::AlignTop);
    auto *details = new QFormLayout;
    details->setLabelAlignment(Qt::AlignRight);
    const QLocale l;
    auto row = [&](const QString &label, const QString &value) {
        auto *a = new QLabel(label);
        a->setFont(Theme::font(11, true));
        auto *b = new QLabel(value);
        b->setFont(Theme::font(11));
        b->setWordWrap(true);
        b->setTextInteractionFlags(Qt::TextSelectableByMouse);
        details->addRow(a, b);
    };
    row(tr("Kind:"), first->kind());
    row(tr("Size:"), l.formattedDataSize(first->size, 1, QLocale::DataSizeTraditionalFormat));
    if (first->bitrate)
        row(tr("Bit Rate:"), tr("%1 kbps").arg(first->bitrate));
    if (first->sampleRate)
        row(tr("Sample Rate:"), tr("%1 kHz").arg(l.toString(first->sampleRate / 1000.0, 'f', 3)));
    row(tr("Date Modified:"), l.toString(first->modified, QLocale::ShortFormat));
    row(tr("Plays:"), first->plays ? tr("%1, last played %2").arg(first->plays).arg(l.toString(first->lastPlayed, QLocale::ShortFormat))
                                   : QStringLiteral("0"));
    row(tr("Where:"), QDir::toNativeSeparators(first->path));
    grid->addLayout(details, 1, 0, 1, 2);
    grid->setColumnStretch(1, 1);
    grid->setRowStretch(2, 1);
}

void InfoPanel::apply()
{
    for (int id : m_ids) {
        const Track *t = Library::instance().track(id);
        if (!t)
            continue;
        Track u = *t;
        bool changed = false;
        for (auto it = m_fields.begin(); it != m_fields.end(); ++it) {
            const QString v = it.value()->text().trimmed();
            if (v == m_original.value(it.key()) || !it.value()->isEnabled())
                continue;
            setField(u, it.key(), v);
            changed = true;
        }
        if (changed)
            Library::instance().update(u, true);
    }
}

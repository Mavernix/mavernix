#include "FontBook.h"
#include "AquaFileDialog.h"

#include "AquaApp.h"
#include "AquaArt.h"
#include "AquaPaint.h"
#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#ifdef HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QPushButton>
#include <QRawFont>
#include <QScrollArea>
#include <QScrollBar>
#include <QSettings>
#include <QSlider>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <cmath>

using namespace Aqua;

static const int FamilyRole = Qt::UserRole;
static const int FaceRole = Qt::UserRole + 1;

static QColor paneBackground()
{
    return Theme::dark() ? QColor(30, 30, 32) : QColor(Qt::white);
}

static QColor paneText()
{
    return Theme::dark() ? QColor(232, 232, 232) : QColor(Qt::black);
}

static QString kindName(const Face &f)
{
    const QString fmt = f.format;
    const QString ext = QFileInfo(f.file).suffix().toLower();
    if (fmt == QLatin1String("CFF"))
        return ext == QLatin1String("otf") ? QObject::tr("OpenType PostScript") : QObject::tr("PostScript CFF");
    if (fmt == QLatin1String("TrueType"))
        return ext == QLatin1String("otf") || ext == QLatin1String("otc") ? QObject::tr("OpenType TrueType")
               : ext == QLatin1String("ttc")                              ? QObject::tr("TrueType Collection")
                                                                          : QObject::tr("TrueType");
    if (fmt == QLatin1String("Type 1"))
        return QObject::tr("PostScript Type 1");
    if (fmt == QLatin1String("PCF") || fmt == QLatin1String("BDF"))
        return QObject::tr("Bitmap (%1)").arg(fmt);
    return fmt.isEmpty() ? ext.toUpper() : fmt;
}

static QString languageNames(const QStringList &langs)
{
    QStringList names;
    for (const QString &code : langs) {
        const QLocale l(code);
        if (l.language() == QLocale::C)
            continue;
        const QString n = QLocale::languageToString(l.language());
        if (!names.contains(n))
            names << n;
        if (names.size() >= 8)
            break;
    }
    if (names.isEmpty())
        return QString();
    QString s = names.join(QStringLiteral(", "));
    if (langs.size() > names.size())
        s += QObject::tr(" and %1 more").arg(langs.size() - names.size());
    return s;
}

static QIcon drawnIcon(const std::function<void(QPainter &)> &draw)
{
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    draw(p);
    p.end();
    pm.setDevicePixelRatio(2);
    return QIcon(pm);
}

static QIcon artOr(const QString &name, const QIcon &fallback)
{
    QIcon icon = Aqua::artIcon(name);
    if (icon.isNull())
        return fallback;
    if (!name.startsWith(QLatin1String("moj-")))
        return icon;
    QIcon tinted;
    for (const QString &suffix : {QString(), QStringLiteral("@2x")}) {
        const QString fp = Theme::assetPath(QStringLiteral("aqua/art/%1%2.png").arg(name, suffix));
        QImage art = fp.isEmpty() ? QImage() : QImage(fp);
        if (art.isNull())
            continue;
        art = art.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        for (const auto &[mode, alpha] : {std::pair{QIcon::Normal, 137}, std::pair{QIcon::Selected, 190}}) {
            QImage out = art;
            QPainter q(&out);
            q.setCompositionMode(QPainter::CompositionMode_SourceIn);
            q.fillRect(out.rect(), Theme::dark() ? QColor(255, 255, 255, alpha) : QColor(0, 0, 0, alpha));
            q.end();
            tinted.addPixmap(QPixmap::fromImage(out), mode);
        }
    }
    return tinted;
}

static QIcon mojaveBoxIcon(const QString &letter)
{
    return drawnIcon([letter](QPainter &p) {
        const QColor c(176, 176, 176);
        p.setPen(QPen(c, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 1.5, 1.5);
        p.setFont(Theme::font(8));
        p.setPen(c);
        p.drawText(QRectF(2.5, 2.5, 11, 11), Qt::AlignCenter, letter);
    });
}

static void scriptA(QPainter &p, const QRectF &r, const QColor &c)
{
    QFont f(QStringLiteral("serif"));
    f.setPixelSize(int(r.height() * 0.95));
    f.setItalic(true);
    p.setFont(f);
    p.setPen(c);
    p.drawText(r, Qt::AlignCenter, QStringLiteral("A"));
}

static QIcon mlLibraryIcon()
{
    return drawnIcon([](QPainter &p) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 40));
        p.drawEllipse(QRectF(3, 13.2, 10, 1.6));
        scriptA(p, QRectF(0.5, -0.5, 15, 15), QColor(48, 48, 48));
    });
}

static QIcon mlSmartIcon()
{
    return drawnIcon([](QPainter &p) { GradientButton::gear()(p, QRectF(0, 0, 16, 16), QColor(20, 20, 20)); });
}

static QIcon mlCollectionIcon()
{
    return drawnIcon([](QPainter &p) {
        auto tile = [&p](const QRectF &r) {
            QLinearGradient g(r.topLeft(), r.bottomLeft());
            g.setColorAt(0, QColor(250, 250, 250));
            g.setColorAt(1, QColor(214, 214, 214));
            p.setPen(QPen(QColor(128, 128, 128), 0.75));
            p.setBrush(g);
            p.drawRoundedRect(r, 1.6, 1.6);
        };
        tile(QRectF(1.4, 3.4, 11, 11.4));
        tile(QRectF(3.4, 1.4, 11.2, 11.4));
        scriptA(p, QRectF(3.4, 2.2, 11.2, 10.6), QColor(40, 40, 40));
    });
}

static QIcon libraryIcon(const QString &name = QString())
{
    if (Theme::mavericks() && !Theme::mojave())
        return name == QLatin1String("User") || name == QLatin1String("Computer")
            ? artOr(QStringLiteral("ml-library"), mlLibraryIcon())
            : artOr(QStringLiteral("ml-allfonts"), mlLibraryIcon());
    if (Theme::mojave())
        return artOr(name == QLatin1String("User") ? QStringLiteral("moj-user")
                         : name == QLatin1String("Computer") ? QStringLiteral("moj-computer")
                                                             : QStringLiteral("moj-allfonts"),
                     mojaveBoxIcon(QStringLiteral("F")));
    return drawnIcon([](QPainter &p) {
        QLinearGradient g(0, 1, 0, 15);
        g.setColorAt(0, QColor(110, 150, 210));
        g.setColorAt(1, QColor(45, 85, 160));
        p.setPen(QPen(QColor(30, 55, 110), 0.8));
        p.setBrush(g);
        p.drawRoundedRect(QRectF(2.5, 1.5, 11, 13), 1.5, 1.5);
        p.fillRect(QRectF(3, 12.2, 10.5, 1.6), QColor(240, 240, 240));
        QFont f = Theme::font(9, true);
        p.setFont(f);
        p.setPen(Qt::white);
        p.drawText(QRectF(2.5, 1, 11, 11), Qt::AlignCenter, QStringLiteral("A"));
    });
}

static QIcon collectionIcon()
{
    if (Theme::mavericks() && !Theme::mojave())
        return artOr(QStringLiteral("ml-collection"), mlCollectionIcon());
    if (Theme::mojave())
        return artOr(QStringLiteral("moj-collection"), mojaveBoxIcon(QStringLiteral("A")));
    return drawnIcon([](QPainter &p) {
        QLinearGradient g(0, 1, 0, 15);
        g.setColorAt(0, QColor(196, 196, 196));
        g.setColorAt(1, QColor(130, 130, 130));
        p.setPen(QPen(QColor(85, 85, 85), 0.8));
        p.setBrush(g);
        p.drawRoundedRect(QRectF(2.5, 1.5, 11, 13), 1.5, 1.5);
        p.fillRect(QRectF(3, 12.2, 10.5, 1.6), QColor(245, 245, 245));
        p.setFont(Theme::font(9, true));
        p.setPen(QColor(60, 60, 60));
        p.drawText(QRectF(2.5, 1, 11, 11), Qt::AlignCenter, QStringLiteral("a"));
    });
}

static QIcon statusIcon(int level)
{
    const QIcon art = Aqua::artIcon(level == 0 ? QStringLiteral("ml-pass") : level == 1 ? QStringLiteral("ml-warning") : QStringLiteral("ml-error"));
    if (!art.isNull())
        return art;
    return drawnIcon([level](QPainter &p) {
        const QColor c = level == 0 ? QColor(60, 170, 60) : level == 1 ? QColor(235, 180, 20) : QColor(210, 45, 40);
        if (level == 1) {
            QPainterPath tri;
            tri.moveTo(8, 1.5);
            tri.lineTo(15, 14.5);
            tri.lineTo(1, 14.5);
            tri.closeSubpath();
            p.setPen(QPen(c.darker(130), 0.8));
            p.setBrush(c);
            p.drawPath(tri);
            p.setPen(QPen(Qt::black, 1.6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(8, 6), QPointF(8, 10));
            p.drawPoint(QPointF(8, 12.6));
            return;
        }
        QRadialGradient g(QPointF(7, 5), 9);
        g.setColorAt(0, c.lighter(140));
        g.setColorAt(1, c);
        p.setPen(QPen(c.darker(140), 0.8));
        p.setBrush(g);
        p.drawEllipse(QRectF(1.5, 1.5, 13, 13));
        p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (level == 0) {
            QPainterPath ck;
            ck.moveTo(4.8, 8.2);
            ck.lineTo(7, 10.6);
            ck.lineTo(11.2, 5.4);
            p.setBrush(Qt::NoBrush);
            p.drawPath(ck);
        } else {
            p.drawLine(QPointF(5.5, 5.5), QPointF(10.5, 10.5));
            p.drawLine(QPointF(10.5, 5.5), QPointF(5.5, 10.5));
        }
    });
}

class FontDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(opt, idx);
        if (Theme::mountainLion() || Theme::mojave())
            s.setHeight(18);
        return s;
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o = opt;
        initStyleOption(&o, idx);
        const bool off = idx.data(Qt::UserRole + 2).toBool();
        const bool dup = idx.data(Qt::UserRole + 3).toBool();
        if (dup)
            o.text += QStringLiteral("  •");
        if (off && !(o.state & QStyle::State_Selected))
            o.palette.setColor(QPalette::Text, Theme::c().disabledText);
        o.widget->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
        if (off) {
            p->save();
            p->setFont(Theme::font(11));
            p->setPen((o.state & QStyle::State_Selected) ? Theme::c().listSelText : Theme::c().disabledText);
            p->drawText(o.rect.adjusted(0, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter, QObject::tr("Off"));
            p->restore();
        }
    }
};

class CollectionDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &idx) const override
    {
        if (idx.data(Qt::UserRole + 5).toBool()) {
            const qreal y = o.rect.center().y();
            p->fillRect(QRectF(o.rect.left() + 3, y - 1, o.rect.width() - 6, 2),
                        Theme::dark() ? QColor(90, 90, 94) : QColor(184, 184, 184));
            return;
        }
        QStyledItemDelegate::paint(p, o, idx);
    }
};

class MojaveSideDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &idx) const override
    {
        return QSize(o.rect.width(), idx.flags() & Qt::ItemIsEnabled ? 26 : 32);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &o, const QModelIndex &idx) const override
    {
        const bool dark = Theme::dark();
        const QRect r = o.rect;
        p->save();
        if (!(idx.flags() & Qt::ItemIsEnabled)) {
            QFont f = Theme::font(11, true);
            p->setFont(f);
            p->setPen(dark ? QColor(171, 171, 173) : QColor(108, 108, 108));
            p->drawText(QPointF(r.left() + 9.5, r.bottom() + 1 - 7.75), idx.data().toString());
            p->restore();
            return;
        }
        if (o.state & QStyle::State_Selected)
            p->fillRect(QRectF(r.left(), r.top() + 1, r.width(), r.height() - 2), dark ? QColor(82, 82, 84) : QColor(204, 204, 204));
        const QIcon icon = idx.data(Qt::DecorationRole).value<QIcon>();
        if (!icon.isNull())
            icon.paint(p, QRect(r.left() + 22, r.top() + 5, 16, 16));
        if (o.state & QStyle::State_Editing) {
            p->restore();
            return;
        }
        p->setFont(Theme::font(13));
        p->setPen(dark ? QColor(255, 255, 255) : QColor(38, 38, 38));
        p->drawText(QRect(r.left() + 45, r.top(), r.width() - 49, r.height()), Qt::AlignLeft | Qt::AlignVCenter,
                    p->fontMetrics().elidedText(idx.data().toString(), Qt::ElideRight, r.width() - 49));
        p->restore();
    }
    void updateEditorGeometry(QWidget *e, const QStyleOptionViewItem &o, const QModelIndex &) const override
    {
        e->setGeometry(o.rect.adjusted(42, 2, -4, -2));
    }
};

SampleView::SampleView(QWidget *parent)
    : QWidget(parent)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
}

static QFont sampleLabelFont()
{
    return Theme::font(Theme::mojave() ? 18 : 11);
}

void SampleView::setFaces(const QList<Face> &faces)
{
    m_faces = faces;
    m_laidWidth = -1;
    relayout(width());
    update();
}

void SampleView::setMode(Mode m)
{
    m_mode = m;
    m_laidWidth = -1;
    relayout(width());
    update();
}

void SampleView::setPixelSize(qreal px)
{
    m_px = px;
    m_laidWidth = -1;
    relayout(width());
    update();
}

void SampleView::setShowInfo(bool on)
{
    m_info = on;
    m_laidWidth = -1;
    relayout(width());
    update();
}

void SampleView::setViewportSize(const QSize &s)
{
    if (s == m_viewport)
        return;
    m_viewport = s;
    m_laidWidth = -1;
    relayout(width());
    update();
}

void SampleView::resizeEvent(QResizeEvent *)
{
    if (parentWidget())
        m_viewport = parentWidget()->size();
    relayout(width());
}

QString SampleView::sampleFor(const Face &f) const
{
    const QRawFont raw = QRawFont::fromFont(FontStore::instance().font(f, 24));
    if (!raw.isValid() || (raw.supportsCharacter(u'A') && raw.supportsCharacter(u'z')))
        return QStringLiteral("ABCDEFGHIJKLM\nNOPQRSTUVWXYZ\nabcdefghijklm\nnopqrstuvwxyz\n1234567890");
    const QList<uint> chars = FontStore::instance().repertoire(f);
    QString s;
    int n = 0;
    for (uint c : chars) {
        if (QChar::isSpace(c))
            continue;
        s += QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1);
        if (++n % 12 == 0)
            s += QLatin1Char('\n');
        if (n >= 60)
            break;
    }
    return s.trimmed();
}

int SampleView::contentHeight(int width)
{
    relayout(width);
    if (m_mode == Repertoire)
        return 40 + ((m_chars.size() + m_cols - 1) / qMax(1, m_cols)) * m_cell + 20;
    return m_blocks.isEmpty() ? 0 : int(m_blocks.last().top + m_blocks.last().height) + 30;
}

void SampleView::relayout(int width)
{
    if (width <= 0)
        return;
    if (width == m_laidWidth)
        return;
    m_laidWidth = width;
    m_blocks.clear();
    const int textWidth = qMax(40, width - 48);
    const int availH = m_viewport.height() > 0 ? m_viewport.height() : height();

    if (m_mode == Repertoire) {
        m_chars = m_faces.isEmpty() ? QList<uint>() : FontStore::instance().repertoire(m_faces.first());
        m_used = m_px > 0 ? m_px : 32;
        m_cell = qBound(28, int(m_used * 1.5), 360);
        m_cols = qMax(1, (width - 40) / m_cell);
        m_cell = qMax(28, (width - 40) / m_cols);
        setMinimumHeight(contentHeight(width));
        return;
    }

    qreal px = m_px;
    if (px <= 0) {
        qreal fit = 288;
        for (const Face &f : std::as_const(m_faces)) {
            const QFont f100 = FontStore::instance().font(f, 100);
            const QFontMetricsF fm(f100);
            qreal widest = 1;
            const QStringList lines = sampleFor(f).split(QLatin1Char('\n'));
            for (const QString &l : lines)
                widest = qMax(widest, fm.horizontalAdvance(l));
            fit = qMin(fit, 100 * textWidth / widest * 0.98);
            if (m_faces.size() == 1 && !m_info)
                fit = qMin(fit, 100 * (availH - 70) / (lines.size() * fm.lineSpacing()));
        }
        if (m_faces.size() > 1)
            fit = qMin<qreal>(fit, 48);
        px = qBound<qreal>(9, std::floor(fit), 288);
    }
    m_used = px;

    qreal y = 22;
    const QFont labelFont = sampleLabelFont();
    const QFontMetricsF lfm(labelFont);
    for (const Face &f : std::as_const(m_faces)) {
        Block b;
        b.face = f;
        b.font = FontStore::instance().font(f, px);
        b.label = f.fullName;
        b.top = y;
        qreal h = (Theme::mountainLion() ? QFontMetricsF(Theme::font(13)).height() : lfm.height()) + 6;
        QTextOption opt(Theme::mountainLion() ? Qt::AlignLeft : Qt::AlignHCenter);
        opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        const QString text = m_mode == Custom ? QString() : sampleFor(f);
        for (const QString &line : text.split(QLatin1Char('\n'))) {
            auto layout = std::make_shared<QTextLayout>(line, b.font);
            layout->setTextOption(opt);
            layout->beginLayout();
            qreal ly = 0;
            for (;;) {
                QTextLine tl = layout->createLine();
                if (!tl.isValid())
                    break;
                tl.setLineWidth(textWidth);
                tl.setPosition(QPointF(0, ly));
                ly += tl.height();
            }
            layout->endLayout();
            layout->setPosition(QPointF(24, b.top + h));
            h += ly;
            b.lines << layout;
        }
        if (m_info) {
            const QHash<int, QString> names = FontStore::instance().names(f);
            auto add = [&](const QString &k, const QString &v) {
                if (!v.trimmed().isEmpty())
                    b.info << qMakePair(k, v.trimmed());
            };
            add(tr("Full Name"), names.value(4, f.fullName));
            add(tr("Family"), f.family);
            add(tr("Style"), f.style);
            add(tr("Kind"), kindName(f));
            add(tr("Language"), languageNames(f.langs));
            add(tr("Version"), names.value(5).remove(QStringLiteral("Version ")));
            add(tr("Location"), f.file);
            add(tr("Unique Name"), names.value(3));
            add(tr("Copyright"), names.value(0));
            add(tr("Trademark"), names.value(7));
            add(tr("Enabled"), f.enabled ? tr("Yes") : tr("No"));
            if (f.duplicate)
                add(tr("Duplicate"), tr("Yes (another copy is turned on)"));
            b.infoTop = h + 14;
            const QFont vf = Theme::font(11);
            const QFontMetrics vfm(vf);
            qreal ih = 0;
            for (const auto &row : std::as_const(b.info))
                ih += vfm.boundingRect(QRect(0, 0, width - 48 - 120, 10000), Qt::TextWordWrap, row.second).height() + 3;
            h = b.infoTop + ih;
        }
        b.height = h;
        y += h + 26;
        m_blocks << b;
    }
    setMinimumHeight(m_blocks.isEmpty() ? 0 : int(y));
}

void SampleView::paintEvent(QPaintEvent *e)
{
    QPainter p(this);
    p.fillRect(e->rect(), paneBackground());
    if (m_mode == Repertoire) {
        if (m_faces.isEmpty())
            return;
        const Face &f = m_faces.first();
        p.setFont(sampleLabelFont());
        p.setPen(Theme::c().secondaryText);
        p.drawText(QRect(0, 10, width(), Theme::mojave() ? 26 : 18), Qt::AlignHCenter,
                   p.fontMetrics().elidedText(f.fullName, Qt::ElideRight, qMax(0, width() - 16)));
        const QFont gf = FontStore::instance().font(f, qMin<qreal>(m_cell * 0.6, m_used));
        p.setFont(gf);
        const int x0 = (width() - m_cols * m_cell) / 2, y0 = 36;
        const int firstRow = qMax(0, (e->rect().top() - y0) / m_cell);
        const int lastRow = (e->rect().bottom() - y0) / m_cell + 1;
        const QColor grid = Theme::dark() ? QColor(70, 70, 74) : QColor(214, 214, 214);
        for (int r = firstRow; r <= lastRow; ++r)
            for (int c = 0; c < m_cols; ++c) {
                const int i = r * m_cols + c;
                if (i >= m_chars.size())
                    break;
                const QRect cell(x0 + c * m_cell, y0 + r * m_cell, m_cell, m_cell);
                p.setPen(grid);
                p.drawRect(cell);
                p.setPen(paneText());
                const char32_t ch = m_chars[i];
                p.drawText(cell, Qt::AlignCenter, QString::fromUcs4(&ch, 1));
            }
        return;
    }
    paintTo(p, width(), false);
}

void SampleView::paintTo(QPainter &p, int width, bool forPrint)
{
    relayout(width);
    const QColor text = forPrint ? QColor(Qt::black) : paneText();
    const QColor secondary = forPrint ? QColor(110, 110, 110) : Theme::c().secondaryText;
    const QFont labelFont = sampleLabelFont();
    for (const Block &b : std::as_const(m_blocks)) {
        const QString full = b.label + (b.face.enabled || !m_markOff ? QString() : tr(" (Off)"));
        if (Theme::mountainLion()) {
            p.setFont(Theme::font(13));
            const QString label = QFontMetrics(Theme::font(13)).elidedText(full, Qt::ElideRight, qMax(0, width - 48));
            p.setPen(text);
            p.drawText(QRectF(24, b.top, width - 48, 20), Qt::AlignLeft | Qt::AlignTop, label);
        } else {
            const QString label = QFontMetrics(labelFont).elidedText(full, Qt::ElideRight, qMax(0, width - 16));
            p.setFont(labelFont);
            p.setPen(secondary);
            p.drawText(QRectF(0, b.top, width, QFontMetricsF(labelFont).height() + 2), Qt::AlignHCenter, label);
        }
        p.setPen(text);
        for (const auto &l : b.lines)
            l->draw(&p, QPointF(0, 0));
        if (!b.info.isEmpty()) {
            const QFont kf = Theme::font(11, true), vf = Theme::font(11);
            qreal y = b.top + b.infoTop;
            const int keyW = 120;
            for (const auto &row : b.info) {
                p.setFont(kf);
                p.setPen(secondary);
                p.drawText(QRectF(24, y, keyW - 10, 16), Qt::AlignRight | Qt::AlignTop, row.first);
                p.setFont(vf);
                p.setPen(text);
                const QRect r = QFontMetrics(vf).boundingRect(QRect(0, 0, width - 48 - keyW, 10000), Qt::TextWordWrap, row.second);
                p.drawText(QRectF(24 + keyW, y, width - 48 - keyW, r.height()), Qt::TextWordWrap, row.second);
                y += r.height() + 3;
            }
        }
    }
}

namespace {
struct Result {
    int level = 0;
    QStringList notes;
    QList<Face> faces;
};
}

static Result validateFile(const QString &file)
{
    Result r;
    const QFileInfo fi(file);
    if (!fi.isReadable()) {
        r.level = 2;
        r.notes << QObject::tr("The file could not be read.");
        return r;
    }
    r.faces = FontStore::query(file);
    if (r.faces.isEmpty()) {
        r.level = 2;
        r.notes << QObject::tr("The file is not a font, or it is damaged.");
        return r;
    }
    const QRawFont raw(file, 12);
    const QString fmt = r.faces.first().format;
    const bool sfnt = fmt == QLatin1String("TrueType") || fmt == QLatin1String("CFF");
    if (sfnt) {
        if (!raw.isValid()) {
            r.level = 2;
            r.notes << QObject::tr("The font could not be loaded.");
        } else {
            if (raw.fontTable("cmap").isEmpty()) {
                r.level = 2;
                r.notes << QObject::tr("The character map (cmap) table is missing.");
            }
            if (raw.fontTable("name").isEmpty()) {
                r.level = qMax(r.level, 1);
                r.notes << QObject::tr("The name table is missing.");
            }
            if (raw.fontTable("OS/2").isEmpty()) {
                r.level = qMax(r.level, 1);
                r.notes << QObject::tr("The OS/2 table is missing.");
            }
        }
    }
    const QString path = fi.absoluteFilePath();
    for (const Face &f : std::as_const(r.faces))
        for (const Face &installed : FontStore::instance().faces())
            if (installed.enabled && installed.family == f.family && installed.style == f.style && installed.file != path) {
                r.level = qMax(r.level, 1);
                const QString note = QObject::tr("“%1” is already installed (%2).").arg(f.fullName, installed.file);
                if (!r.notes.contains(note))
                    r.notes << note;
                break;
            }
    return r;
}

ValidationWindow::ValidationWindow(const QStringList &files, bool forInstall)
    : m_files(files)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setTitle(tr("Font Validation"));
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    m_filter = new PopUp(nullptr, PopUp::Small);
    m_filter->setItems({tr("All Fonts"), tr("Warnings and Errors")});
    tl->addWidget(m_filter);
    tl->addStretch();
    titleBar()->setToolbarVisible(true);
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(0, 0, 0, 0);
    m_list = new QTreeWidget;
    m_list->setHeaderLabels({tr("Font")});
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setAlternatingRowColors(true);
    m_list->setIconSize(QSize(16, 16));
    v->addWidget(m_list, 1);
    setCentralWidget(body);
    BottomBar *bar = bottomBar(32);
    m_summary = new QLabel;
    m_summary->setFont(Theme::font(11));
    bar->layout()->addWidget(m_summary);
    bar->layout()->addStretch();
    if (forInstall) {
        auto *install = new QPushButton(tr("Install Checked"));
        install->setDefault(true);
        bar->layout()->addWidget(install);
        connect(install, &QPushButton::clicked, this, [this] {
            QStringList chosen;
            for (int i = 0; i < m_list->topLevelItemCount(); ++i)
                if (m_list->topLevelItem(i)->checkState(0) == Qt::Checked)
                    chosen << m_list->topLevelItem(i)->data(0, Qt::UserRole).toString();
            if (chosen.isEmpty())
                return;
            QString err;
            const QStringList fams = FontStore::instance().install(chosen, QSettings().value(QStringLiteral("InstallLocation")).toInt() == 1, &err);
            if (!err.isEmpty())
                alert(this, tr("Some fonts could not be installed."), err, {tr("OK")});
            close();
            FontBook::instance()->show();
            FontBook::instance()->raise();
            if (!fams.isEmpty())
                FontBook::instance()->selectFamily(fams.first());
        });
    }
    connect(m_filter, &PopUp::activated, this, &ValidationWindow::refilter);
    restoreFrame(QString(), QSize(520, 360));
    run();
}

void ValidationWindow::run()
{
    m_list->clear();
    int passed = 0, minor = 0, serious = 0;
    for (const QString &file : std::as_const(m_files)) {
        const Result r = validateFile(file);
        auto *it = new QTreeWidgetItem(m_list);
        const QString name = r.faces.isEmpty() ? QFileInfo(file).fileName() : r.faces.first().family;
        it->setText(0, name + QStringLiteral(" — ") + QFileInfo(file).fileName());
        it->setIcon(0, statusIcon(r.level));
        it->setData(0, Qt::UserRole, file);
        it->setData(0, Qt::UserRole + 1, r.level);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(0, r.level < 2 ? Qt::Checked : Qt::Unchecked);
        if (r.level == 2)
            it->setFlags(it->flags() & ~Qt::ItemIsUserCheckable);
        const QStringList notes = r.notes.isEmpty() ? QStringList{tr("Font passed all checks.")} : r.notes;
        for (const QString &n : notes) {
            auto *c = new QTreeWidgetItem(it, {n});
            c->setFont(0, Theme::font(11));
        }
        if (r.level > 0)
            it->setExpanded(true);
        (r.level == 0 ? passed : r.level == 1 ? minor : serious)++;
    }
    QStringList parts;
    parts << tr("%n passed", nullptr, passed);
    if (minor)
        parts << tr("%n with minor problems", nullptr, minor);
    if (serious)
        parts << tr("%n with serious problems", nullptr, serious);
    m_summary->setText(tr("%n font file(s): ", nullptr, int(m_files.size())) + parts.join(QStringLiteral(", ")));
    refilter();
}

void ValidationWindow::refilter()
{
    const bool problemsOnly = m_filter->currentIndex() == 1;
    for (int i = 0; i < m_list->topLevelItemCount(); ++i) {
        QTreeWidgetItem *it = m_list->topLevelItem(i);
        it->setHidden(problemsOnly && it->data(0, Qt::UserRole + 1).toInt() == 0);
    }
}

InstallWindow::InstallWindow(const QString &file)
    : m_file(QFileInfo(file).absoluteFilePath())
{
    setAttribute(Qt::WA_DeleteOnClose);
    m_faces = FontStore::query(m_file);
    setTitle(m_faces.isEmpty() ? QFileInfo(file).fileName() : m_faces.first().family);
    setProxyIcon(QIcon::fromTheme(QStringLiteral("font-x-generic")));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(14, 10, 14, 12);
    auto *top = new QHBoxLayout;
    auto *styles = new PopUp;
    for (const Face &f : std::as_const(m_faces))
        styles->addItem(f.style);
    top->addStretch();
    top->addWidget(styles);
    top->addStretch();
    v->addLayout(top);
    auto *frame = new QScrollArea;
    frame->setWidgetResizable(true);
    m_sample = new SampleView;
    m_sample->setMarkOff(false);
    frame->setWidget(m_sample);
    v->addWidget(frame, 1);
    auto *bottom = new QHBoxLayout;
    m_status = new QLabel;
    m_status->setFont(Theme::font(11));
    bottom->addWidget(m_status, 1);
    auto *install = new QPushButton(tr("Install Font"));
    install->setDefault(true);
    bottom->addWidget(install);
    v->addLayout(bottom);
    setCentralWidget(body);
    connect(styles, &PopUp::activated, this, &InstallWindow::showFace);
    connect(install, &QPushButton::clicked, this, [this] {
        const QSettings s;
        if (s.value(QStringLiteral("ValidateBeforeInstall"), true).toBool()) {
            const Result r = validateFile(m_file);
            if (r.level > 0) {
                close();
                FontBook::instance()->validate({m_file}, true);
                return;
            }
        }
        QString err;
        const QStringList fams = FontStore::instance().install({m_file}, s.value(QStringLiteral("InstallLocation")).toInt() == 1, &err);
        if (fams.isEmpty()) {
            alert(this, tr("The font could not be installed."), err, {tr("OK")});
            return;
        }
        close();
        FontBook::instance()->show();
        FontBook::instance()->raise();
        FontBook::instance()->selectFamily(fams.first());
    });
    restoreFrame(QString(), QSize(560, 380));
    if (m_faces.isEmpty()) {
        m_status->setText(tr("This file is not a font Font Book can read."));
        install->setEnabled(false);
    } else {
        showFace(0);
    }
}

void InstallWindow::showFace(int i)
{
    Face f = m_faces.value(i);
    f.enabled = false;
    m_sample->setFaces({f});
    const QString version = FontStore::instance().names(f).value(5).remove(QStringLiteral("Version ")).section(QLatin1Char(';'), 0, 0);
    bool installed = false;
    for (const Face &g : FontStore::instance().faces())
        if (g.family == f.family && g.style == f.style)
            installed = true;
    m_status->setText((version.isEmpty() ? QString() : tr("Version %1 ").arg(version)) + (installed ? tr("(Installed)") : tr("(Not Installed)")));
}

FontBook *FontBook::instance()
{
    static QPointer<FontBook> w;
    if (!w)
        w = new FontBook;
    return w;
}

FontBook::FontBook()
{
    setTitle(tr("Font Book"));
    setAcceptDrops(true);

    QHBoxLayout *tl = titleBar()->toolbarLayout();
    if (Theme::mojave()) {
        titleBar()->toolbar()->setMinimumHeight(33);
        tl->setContentsMargins(7, 0, 8, 5);
    }
    auto *gear = new Segmented(Segmented::Momentary);
    gear->addSegment(
        [](QPainter &p, const QRectF &r, const QColor &c) {
            GradientButton::gear()(p, QRectF(r.left() - 4, r.top(), r.width(), r.height()), c);
            Paint::triangle(p, QPointF(r.right() - 7, r.center().y() + 1), 5, Qt::DownArrow, c);
        },
        40);
    auto *gearMenu = new QMenu(this);
    gearMenu->addAction(tr("New Collection"), this, &FontBook::newCollection);
    gearMenu->addAction(tr("Add Fonts…"), this, &FontBook::showInstallPanel);
    gearMenu->addSeparator();
    gearMenu->addAction(tr("Enable or Disable Font"), this, &FontBook::toggleEnabled);
    gearMenu->addAction(tr("Validate Font"), this, [this] {
        QStringList files;
        for (const QString &fam : selectedFamilies())
            for (int i : FontStore::instance().facesOf(fam))
                files << FontStore::instance().faces()[i].file;
        files.removeDuplicates();
        if (!files.isEmpty())
            validate(files, false);
    });
    gearMenu->addAction(tr("Show in Folder"), this, &FontBook::showInFileManager);
    gear->setSegmentMenu(0, gearMenu);
    if (Theme::mavericks()) {
        delete gear;
        const QString art = Theme::mojave() ? QStringLiteral("moj-") : QStringLiteral("ml-");
        m_modeSeg = new Segmented(Segmented::SelectOne, Segmented::Textured);
        m_modeSeg->addSegment(
            Aqua::artGlyph(art + QStringLiteral("list"), [](QPainter &p, const QRectF &r, const QColor &c) {
                for (int i = 0; i < 4; ++i)
                    p.fillRect(QRectF(r.center().x() - 6, r.center().y() - 4.5 + i * 3, 12, 1.4), c);
            }),
            Theme::mojave() ? 35 : 36);
        m_modeSeg->addSegment(
            Aqua::artGlyph(art + QStringLiteral("grid"), [](QPainter &p, const QRectF &r, const QColor &c) {
                QFont f = Theme::font(7, true);
                p.setFont(f);
                p.setPen(c);
                const QPointF m = r.center();
                p.drawText(QRectF(m.x() - 8, m.y() - 7, 8, 7), Qt::AlignCenter, QStringLiteral("A"));
                p.drawText(QRectF(m.x(), m.y() - 7, 8, 7), Qt::AlignCenter, QStringLiteral("B"));
                p.drawText(QRectF(m.x() - 8, m.y(), 8, 7), Qt::AlignCenter, QStringLiteral("C"));
                p.drawText(QRectF(m.x(), m.y(), 8, 7), Qt::AlignCenter, QStringLiteral("D"));
            }),
            32);
        m_modeSeg->addSegment(
            Aqua::artGlyph(art + QStringLiteral("custom"), [](QPainter &p, const QRectF &r, const QColor &c) {
                QFont f = Theme::font(12);
                f.setFamily(QStringLiteral("serif"));
                f.setItalic(true);
                p.setFont(f);
                p.setPen(c);
                p.drawText(r, Qt::AlignCenter, QStringLiteral("AI"));
            }),
            33);
        {
            m_modeSeg->addSegment(
                Aqua::artGlyph((Theme::mavericks() && !Theme::mojave() ? QStringLiteral("mav-") : art) + QStringLiteral("info"), [](QPainter &p, const QRectF &r, const QColor &c) {
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(c, 1.2));
                    p.setBrush(Qt::NoBrush);
                    p.drawEllipse(r.center(), 6.5, 6.5);
                    QFont f = Theme::font(10, true);
                    f.setFamily(QStringLiteral("serif"));
                    f.setItalic(true);
                    p.setFont(f);
                    p.drawText(r, Qt::AlignCenter, QStringLiteral("i"));
                }),
                35);
            m_modeSeg->setSegmentToolTip(3, tr("Show Font Info"));
        }
        m_modeSeg->setSegmentToolTip(0, tr("Sample"));
        m_modeSeg->setSegmentToolTip(1, tr("Repertoire"));
        m_modeSeg->setSegmentToolTip(2, tr("Custom"));
        m_modeSeg->setSelected(0);
        connect(m_modeSeg, &Segmented::clicked, this, [this](int s) {
            if (s == 3) {
                m_modeSeg->setSelected(int(m_mode));
                if (QAction *a = m_act.value(QStringLiteral("info")))
                    a->trigger();
                return;
            }
            setMode(SampleView::Mode(s));
        });
        tl->addWidget(m_modeSeg);
        auto *info = new Segmented(Segmented::Momentary, Segmented::Textured);
        info->addSegment(
            [](QPainter &p, const QRectF &r, const QColor &c) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(c, 1.2));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(r.center(), 6.5, 6.5);
                QFont f = Theme::font(10, true);
                f.setFamily(QStringLiteral("serif"));
                p.setFont(f);
                p.drawText(r, Qt::AlignCenter, QStringLiteral("i"));
            },
            32);
        info->setSegmentToolTip(0, tr("Show Font Info"));
        connect(info, &Segmented::clicked, this, [this] {
            if (QAction *a = m_act.value(QStringLiteral("info")))
                a->trigger();
        });
        tl->addSpacing(6);
        tl->addWidget(info);
        info->hide();
        if (Theme::mojave()) {
            tl->addSpacing(48);
            auto *add = new Segmented(Segmented::Momentary, Segmented::Textured);
            add->addSegment([](QPainter &p, const QRectF &r, const QColor &c) {
                const QPointF m = r.center();
                p.fillRect(QRectF(m.x() - 5.5, m.y() - 0.55, 11, 1.1), c);
                p.fillRect(QRectF(m.x() - 0.55, m.y() - 5.5, 1.1, 11), c);
            }, 50);
            add->setSegmentToolTip(0, tr("Add fonts"));
            connect(add, &Segmented::clicked, this, &FontBook::showInstallPanel);
            tl->addWidget(add);
            auto *check = new Segmented(Segmented::Momentary, Segmented::Textured);
            check->addSegment(Aqua::artGlyph(QStringLiteral("moj-check"), GradientButton::check()), 50);
            check->setSegmentToolTip(0, tr("Turn the selected fonts on or off"));
            connect(check, &Segmented::clicked, this, &FontBook::toggleEnabled);
            tl->addWidget(check);
            tl->addStretch();
        }
    } else {
        tl->addWidget(gear);
    }
    if (!Theme::mojave())
        tl->addStretch();
    m_size = new QComboBox;
    m_size->setEditable(true);
    m_size->addItems({tr("Fit"), QStringLiteral("9"), QStringLiteral("10"), QStringLiteral("11"), QStringLiteral("12"), QStringLiteral("13"),
                      QStringLiteral("14"), QStringLiteral("18"), QStringLiteral("24"), QStringLiteral("36"), QStringLiteral("48"),
                      QStringLiteral("64"), QStringLiteral("72"), QStringLiteral("96"), QStringLiteral("144"), QStringLiteral("288")});
    m_size->setFixedWidth(Theme::mojave() ? 51 : 62);
    m_size->setFont(Theme::font(Theme::mojave() ? 13 : 11));
    if (Theme::mojave())
        m_size->setFixedHeight(21);
    m_size->setInsertPolicy(QComboBox::NoInsert);
    m_search = new SearchField;
    m_search->setPlaceholder(Theme::mavericks() && !Theme::mojave() ? tr("All") : tr("Search"));
    m_search->setPreferredWidth(170);
    if (Theme::mavericks()) {
        auto *recent = new QMenu(this);
        recent->addAction(tr("Recent Searches"))->setEnabled(false);
        recent->addAction(tr("No Recent Searches"))->setEnabled(false);
        m_search->setMenu(recent);
    }
    tl->addWidget(m_search);
    titleBar()->setToolbarVisible(true);

    m_collections = new QTreeWidget;
    m_collections->setHeaderLabels({tr("Collection")});
    m_collections->setRootIsDecorated(false);
    m_collections->setFrameShape(QFrame::NoFrame);
    m_collections->setIconSize(QSize(16, 16));
    m_collections->setContextMenuPolicy(Qt::CustomContextMenu);
    m_collections->setEditTriggers(QAbstractItemView::EditKeyPressed | QAbstractItemView::DoubleClicked);
    m_collections->header()->setSectionsClickable(false);
    m_collections->headerItem()->setTextAlignment(0, Qt::AlignCenter);
    m_collections->setFont(Theme::font(11));
    if (Theme::mavericks() && !Theme::mojave())
        m_collections->setItemDelegate(new CollectionDelegate(m_collections));
    if (Theme::mojave()) {
        m_collections->setItemDelegate(new MojaveSideDelegate(m_collections));
        m_collections->setIndentation(0);
        m_collections->setUniformRowHeights(false);
        auto sidePal = [this] {
            QPalette pal = m_collections->palette();
            pal.setColor(QPalette::Base, Theme::dark() ? QColor(44, 46, 48) : QColor(236, 236, 235));
            m_collections->setPalette(pal);
        };
        sidePal();
        connect(&Theme::instance(), &Theme::changed, this, sidePal);
    }

    m_fonts = new QTreeWidget;
    m_fonts->setHeaderLabels({tr("Font")});
    m_fonts->setFrameShape(QFrame::NoFrame);
    m_fonts->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_fonts->setItemDelegate(new FontDelegate(m_fonts));
    m_fonts->setContextMenuPolicy(Qt::CustomContextMenu);
    m_fonts->setUniformRowHeights(true);
    m_fonts->header()->setSectionsClickable(false);
    m_fonts->headerItem()->setTextAlignment(0, Qt::AlignCenter);
    m_fonts->setFont(Theme::font(11));
    if (Theme::mavericks() && !Theme::mountainLion() && !Theme::mojave())
        m_fonts->setHeaderHidden(true);
    if (Theme::mojave()) {
        for (QTreeWidget *t : {m_collections, m_fonts}) {
            t->setHeaderHidden(true);
            t->setFont(Theme::font(13));
            t->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
            t->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        }
        m_search->setFixedWidth(421);
    }

    m_sample = new SampleView;
    m_scroll = new QScrollArea;
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    if (Theme::mojave())
        m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setWidget(m_sample);
    m_custom = new QPlainTextEdit(tr("The quick brown fox jumps over the lazy dog."));
    m_custom->setFrameShape(QFrame::NoFrame);
    m_previewStack = new QStackedWidget;
    m_previewStack->addWidget(m_scroll);
    m_previewStack->addWidget(m_custom);
    m_slider = new QSlider(Qt::Vertical);
    m_slider->setRange(6, 288);
    m_slider->setValue(24);
    auto *preview = new QWidget;
    auto *pv = new QVBoxLayout(preview);
    pv->setContentsMargins(0, Theme::mojave() ? 10 : 6, 4, 0);
    pv->setSpacing(2);
    auto *sizeRow = new QHBoxLayout;
    sizeRow->addStretch();
    auto *sizeLabel = new QLabel(tr("Size:"));
    sizeLabel->setFont(Theme::font(Theme::mojave() ? 13 : 11));
    if (!Theme::mojave())
        sizeLabel->setForegroundRole(QPalette::PlaceholderText);
    if (Theme::mojave()) {
        sizeLabel->setContentsMargins(0, 8, 0, 0);
        sizeRow->addWidget(sizeLabel, 0, Qt::AlignBottom);
        sizeRow->addSpacing(6);
        sizeRow->addWidget(m_size, 0, Qt::AlignTop);
        sizeRow->addSpacing(7);
        m_size->lineEdit()->setStyleSheet(QStringLiteral("QLineEdit{background:transparent;border:none;}"));
    } else {
        sizeRow->addWidget(sizeLabel);
        sizeRow->addWidget(m_size);
        sizeRow->addSpacing(18);
    }
    pv->addLayout(sizeRow);
    auto *ph = new QHBoxLayout;
    ph->setSpacing(2);
    ph->addWidget(m_previewStack, 1);
    ph->addWidget(m_slider);
    if (Theme::mojave())
        ph->addSpacing(14);
    pv->addLayout(ph, 1);
    auto applyPane = [this, preview] {
        QPalette pal = preview->palette();
        pal.setColor(QPalette::Window, paneBackground());
        pal.setColor(QPalette::Base, paneBackground());
        pal.setColor(QPalette::Text, paneText());
        preview->setAutoFillBackground(true);
        preview->setPalette(pal);
        m_custom->setPalette(pal);
        m_scroll->viewport()->setPalette(pal);
    };
    applyPane();
    connect(&Theme::instance(), &Theme::changed, this, applyPane);

    m_split = new QSplitter;
    m_split->setHandleWidth(1);
    if (Theme::mojave()) {
        auto *side = new QWidget;
        auto *sv = new QVBoxLayout(side);
        sv->setContentsMargins(0, 4, 0, 0);
        side->setAutoFillBackground(true);
        side->setPalette(m_collections->palette());
        side->setBackgroundRole(QPalette::Base);
        connect(&Theme::instance(), &Theme::changed, side, [this, side] { side->setPalette(m_collections->palette()); });
        sv->setSpacing(0);
        sv->addWidget(m_collections, 1);
        auto *foot = new QWidget;
        foot->setFixedHeight(30);
        foot->setAutoFillBackground(true);
        foot->setPalette(m_collections->palette());
        foot->setBackgroundRole(QPalette::Base);
        auto *fh = new QHBoxLayout(foot);
        fh->setContentsMargins(12, 0, 0, 4);
        auto *plus = new QToolButton;
        plus->setAutoRaise(true);
        plus->setText(QStringLiteral("+"));
        plus->setFont(Theme::font(18));
        plus->setToolTip(tr("Create a new collection"));
        connect(plus, &QToolButton::clicked, this, &FontBook::newCollection);
        fh->addWidget(plus);
        fh->addStretch();
        sv->addWidget(foot);
        m_split->addWidget(side);
    } else {
        m_split->addWidget(m_collections);
    }
    m_split->addWidget(m_fonts);
    m_split->addWidget(preview);
    m_split->setStretchFactor(2, 1);
    m_split->setCollapsible(0, false);
    m_split->setCollapsible(1, false);
    m_split->setCollapsible(2, false);
    setCentralWidget(m_split);

    BottomBar *bar = bottomBar(Theme::mountainLion() ? 24 : 26);
    bar->layout()->setContentsMargins(0, 2, 0, 1);
    bar->layout()->setSpacing(0);
    m_addColl = new GradientButton(GradientButton::plus());
    m_addColl->setToolTip(tr("Create a new collection"));
    m_spacer = new QWidget;
    m_addFont = new GradientButton(GradientButton::plus());
    m_addFont->setToolTip(tr("Add fonts"));
    m_enable = new GradientButton(GradientButton::check());
    m_enable->setToolTip(tr("Turn the selected fonts on or off"));
    if (Theme::mountainLion()) {
        const GradientButton::Glyph plus = [](QPainter &p, const QRectF &r, const QColor &c) {
            const QPointF m = r.center();
            p.fillRect(QRectF(m.x() - 4, m.y() - 0.6, 8, 1.2), c);
            p.fillRect(QRectF(m.x() - 0.6, m.y() - 4, 1.2, 8), c);
        };
        m_addColl->setGlyph(plus);
        m_addFont->setGlyph(plus);
        m_enable->setGlyph([](QPainter &p, const QRectF &r, const QColor &c) {
            const QPointF m = r.center();
            p.setPen(QPen(c, 1));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(m.x() - 4.5, m.y() - 4.5, 9, 9), 1, 1);
            p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p.drawPolyline(QPolygonF{m + QPointF(-2.5, -0.2), m + QPointF(-0.6, 2), m + QPointF(3.8, -4.6)});
        });
        for (GradientButton *b : {m_addColl, m_addFont, m_enable})
            b->setProperty("aquaInset", true);
        m_addColl->setFixedWidth(40);
        m_addFont->setFixedWidth(22);
        m_enable->setFixedWidth(38);
    }
    bar->layout()->addWidget(m_addColl);
    bar->layout()->addWidget(m_spacer);
    bar->layout()->addWidget(m_addFont);
    bar->layout()->addWidget(m_enable);
    if (Theme::mountainLion()) {
        m_count = new QLabel;
        m_count->setFont(Theme::font(11));
        m_count->setAlignment(Qt::AlignCenter);
        if (!Theme::dark())
            m_count->setStyleSheet(QStringLiteral("color: rgb(48, 48, 48);"));
        bar->layout()->addWidget(m_count);
    }
    bar->layout()->addStretch();
    m_faceLock = new QLabel;
    {
        QPixmap pm(20, 24);
        pm.fill(Qt::transparent);
        QPainter lp(&pm);
        lp.setRenderHint(QPainter::Antialiasing);
        lp.scale(2, 2);
        const QColor c = Theme::dark() ? QColor(170, 170, 170) : QColor(96, 96, 96);
        lp.setPen(QPen(c, 1.3));
        lp.setBrush(Qt::NoBrush);
        lp.drawArc(QRectF(2.2, 0.8, 5.6, 7), 0, 180 * 16);
        lp.drawLine(QPointF(2.2, 4.3), QPointF(2.2, 6));
        lp.drawLine(QPointF(7.8, 4.3), QPointF(7.8, 6));
        lp.setPen(Qt::NoPen);
        lp.setBrush(c);
        lp.drawRoundedRect(QRectF(0.8, 5.5, 8.4, 6), 1, 1);
        lp.end();
        pm.setDevicePixelRatio(2);
        m_faceLock->setPixmap(pm);
    }
    m_faceLock->hide();
    bar->layout()->addWidget(m_faceLock);
    bar->layout()->addSpacing(5);
    m_faceStatus = new QLabel;
    m_faceStatus->setFont(Theme::font(11));
    if (Theme::mountainLion() && !Theme::dark())
        m_faceStatus->setStyleSheet(QStringLiteral("color: rgb(48, 48, 48);"));
    bar->layout()->addWidget(m_faceStatus);
    if (Theme::mavericks() && !Theme::mojave())
        bar->layout()->addStretch();
    else
        bar->layout()->addSpacing(20);
    connect(m_split, &QSplitter::splitterMoved, this, &FontBook::updateBottomSpacer);
    connect(m_addColl, &GradientButton::clicked, this, &FontBook::newCollection);
    connect(m_addFont, &GradientButton::clicked, this, &FontBook::showInstallPanel);
    connect(m_enable, &GradientButton::clicked, this, &FontBook::toggleEnabled);
    if (Theme::mojave())
        bar->hide();

    buildMenus();
    publishMenus();
    restoreFrame(QStringLiteral("Window"), QSize(820, 540));
    m_fonts->setFocus();
    QList<int> sizes;
    for (const QString &s : QSettings().value(QStringLiteral("Columns")).toString().split(QLatin1Char(','), Qt::SkipEmptyParts))
        sizes << s.toInt();
    m_split->setSizes(sizes.size() == 3 ? sizes
                      : Theme::mountainLion() ? QList<int>{160, 217, 450}
                      : Theme::mojave()       ? QList<int>{200, 199, 460}
                                              : QList<int>{150, 210, 460});

    connect(m_collections, &QTreeWidget::currentItemChanged, this, [this] {
        fillFonts();
        updateMenus();
    });
    connect(m_collections, &QTreeWidget::itemChanged, this, [](QTreeWidgetItem *it) {
        const QString old = it->data(0, Qt::UserRole).toString();
        if (!old.isEmpty() && it->text(0) != old)
            QTimer::singleShot(0, [old, name = it->text(0)] { FontStore::instance().renameCollection(old, name); });
    });
    connect(m_fonts, &QTreeWidget::itemSelectionChanged, this, [this] {
        updatePreview();
        updateMenus();
    });
    connect(m_search, &SearchField::textChanged, this, &FontBook::fillFonts);
    connect(m_size, &QComboBox::textActivated, this, &FontBook::setSize);
    connect(m_size->lineEdit(), &QLineEdit::editingFinished, this, [this] { setSize(m_size->currentText()); });
    connect(m_slider, &QSlider::valueChanged, this, [this](int v) {
        if (m_slider->property("syncing").toBool())
            return;
        m_size->setEditText(QString::number(v));
        m_sample->setPixelSize(v);
        QFont f = m_custom->font();
        f.setPixelSize(v);
        m_custom->setFont(f);
    });
    connect(m_fonts, &QWidget::customContextMenuRequested, this, &FontBook::fontContextMenu);
    connect(m_collections, &QWidget::customContextMenuRequested, this, &FontBook::collectionContextMenu);
    connect(&FontStore::instance(), &FontStore::changed, this, [this] {
        fillCollections();
        fillFonts();
    });

    fillCollections();
    m_collections->setCurrentItem(m_collections->topLevelItem(0));
    fillFonts();
    setSize(QSettings().value(QStringLiteral("Size"), tr("Fit")).toString());
    if (m_fonts->topLevelItemCount())
        m_fonts->setCurrentItem(m_fonts->topLevelItem(0));
    QTimer::singleShot(0, this, &FontBook::updateBottomSpacer);
}

void FontBook::closeEvent(QCloseEvent *e)
{
    saveFrame(QStringLiteral("Window"));
    QSettings s;
    QStringList cols;
    for (int w : m_split->sizes())
        cols << QString::number(w);
    s.setValue(QStringLiteral("Columns"), cols.join(QLatin1Char(',')));
    s.setValue(QStringLiteral("Size"), m_size->currentText());
    Window::closeEvent(e);
}

void FontBook::updateBottomSpacer()
{
    const int w = m_split->sizes().value(0) + m_split->handleWidth();
    m_spacer->setFixedWidth(qMax(0, w - m_addColl->sizeHint().width()));
    if (m_count) {
        const int col = m_split->sizes().value(1) + m_split->handleWidth();
        const int btns = m_addFont->sizeHint().width() + m_enable->sizeHint().width();
        const int avail = col - btns;
        const int textW = m_count->fontMetrics().horizontalAdvance(QStringLiteral("00000 Fonts")) + 4;
        m_count->setContentsMargins(0, 0, qBound(0, avail - textW, btns), 0);
        m_count->setFixedWidth(qMax(avail, textW));
    }
}

void FontBook::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void FontBook::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile())
            files << u.toLocalFile();
    if (!files.isEmpty())
        validate(files, true);
}

QString FontBook::currentCollection() const
{
    QTreeWidgetItem *it = m_collections->currentItem();
    return it ? it->data(0, Qt::UserRole + 1).toString() : QStringLiteral("All Fonts");
}

void FontBook::fillCollections()
{
    const QString cur = currentCollection();
    QSignalBlocker b(m_collections);
    m_collections->clear();
    auto add = [this](const QString &name, const QIcon &icon, bool editable) {
        auto *it = new QTreeWidgetItem(m_collections, {name == QLatin1String("All Fonts") ? tr("All Fonts") : name});
        it->setIcon(0, icon);
        it->setData(0, Qt::UserRole + 1, name);
        if (editable) {
            it->setData(0, Qt::UserRole, name);
            it->setFlags(it->flags() | Qt::ItemIsEditable);
        }
        return it;
    };
    auto group = [this](const QString &title) {
        auto *g = new QTreeWidgetItem(m_collections, {title});
        g->setFlags(Qt::NoItemFlags);
    };
    const bool fb4 = Theme::mavericks() && !Theme::mojave();
    auto rule = [this] {
        auto *sep = new QTreeWidgetItem(m_collections);
        sep->setFlags(Qt::NoItemFlags);
        sep->setData(0, Qt::UserRole + 5, true);
        sep->setSizeHint(0, QSize(10, 12));
    };
    const QStringList libs = FontStore::libraries();
    if (fb4) {
        FontStore &store = FontStore::instance();
        for (const QString &l : libs)
            if (l != QLatin1String("English"))
                add(l, libraryIcon(l), false);
        rule();
        add(QStringLiteral("English"), libraryIcon(), false);
        for (const QString &c : store.collectionNames())
            if (store.isSmart(c))
                add(c, mlSmartIcon(), true);
        rule();
        for (const QString &c : store.collectionNames())
            if (!store.isSmart(c))
                add(c, collectionIcon(), true);
    }
    if (Theme::mojave()) {
        FontStore &store = FontStore::instance();
        if (!libs.isEmpty())
            add(libs.first(), libraryIcon(libs.first()), false);
        group(tr("Smart Collection"));
        if (libs.contains(QLatin1String("English")))
            add(QStringLiteral("English"), libraryIcon(), false);
        const QIcon smart = artOr(QStringLiteral("moj-smart"), mlSmartIcon());
        for (const QString &c : store.collectionNames())
            if (store.isSmart(c))
                add(c, smart, true);
        group(tr("Collection"));
        for (const QString &c : store.collectionNames())
            if (!store.isSmart(c))
                add(c, collectionIcon(), true);
        group(tr("Library"));
        for (const QString &l : libs.mid(1))
            if (l != QLatin1String("English"))
                add(l, libraryIcon(l), false);
    }
    for (int i = 0; i < libs.size() && !fb4 && !Theme::mojave(); ++i)
        add(libs[i], libraryIcon(libs[i]), false);
    if (!fb4 && !Theme::mojave()) {
        auto *sep = new QTreeWidgetItem(m_collections);
        sep->setFlags(Qt::NoItemFlags);
        sep->setSizeHint(0, QSize(10, 8));
        for (const QString &c : FontStore::instance().collectionNames())
            add(c, collectionIcon(), true);
    }
    for (int i = 0; i < m_collections->topLevelItemCount(); ++i)
        if (m_collections->topLevelItem(i)->data(0, Qt::UserRole + 1).toString() == cur)
            m_collections->setCurrentItem(m_collections->topLevelItem(i));
    if (!m_collections->currentItem())
        m_collections->setCurrentItem(m_collections->topLevelItem(0));
}

void FontBook::fillFonts()
{
    const QStringList selected = selectedFamilies();
    QSet<QString> expanded;
    for (int i = 0; i < m_fonts->topLevelItemCount(); ++i)
        if (m_fonts->topLevelItem(i)->isExpanded())
            expanded.insert(m_fonts->topLevelItem(i)->data(0, FamilyRole).toString());
    QSignalBlocker b(m_fonts);
    m_fonts->clear();
    FontStore &store = FontStore::instance();
    const QString filter = m_search->text().trimmed();
    QList<QTreeWidgetItem *> items;
    for (const QString &fam : store.familiesIn(currentCollection())) {
        if (!filter.isEmpty() && !fam.contains(filter, Qt::CaseInsensitive))
            continue;
        auto *it = new QTreeWidgetItem({fam});
        it->setData(0, FamilyRole, fam);
        it->setData(0, Qt::UserRole + 2, !store.familyEnabled(fam));
        it->setData(0, Qt::UserRole + 3, store.familyHasDuplicates(fam));
        const QList<int> faces = store.facesOf(fam);
        for (int i : faces) {
            const Face &f = store.faces()[i];
            auto *c = new QTreeWidgetItem(it, {f.style});
            c->setData(0, FamilyRole, fam);
            c->setData(0, FaceRole, i);
            c->setData(0, Qt::UserRole + 2, !f.enabled);
            c->setData(0, Qt::UserRole + 3, f.duplicate);
        }
        items << it;
    }
    m_fonts->addTopLevelItems(items);
    const QString count = items.size() == 1 ? tr("1 Font") : tr("%1 Fonts").arg(items.size());
    if (m_count)
        m_count->setText(count);
    else
        bottomBar(Theme::mountainLion() ? 24 : 26)->setText(count);
    if (Theme::mojave())
        setTitle(QStringLiteral("%1 (%2)").arg(m_collections->currentItem() ? m_collections->currentItem()->text(0) : tr("All Fonts"), count));
    for (QTreeWidgetItem *it : std::as_const(items)) {
        if (expanded.contains(it->data(0, FamilyRole).toString()))
            it->setExpanded(true);
        if (selected.contains(it->data(0, FamilyRole).toString()))
            it->setSelected(true);
    }
    b.unblock();
    if (m_fonts->selectedItems().isEmpty() && !items.isEmpty())
        m_fonts->setCurrentItem(items.first());
    updatePreview();
    updateMenus();
}

QStringList FontBook::selectedFamilies() const
{
    QStringList out;
    for (QTreeWidgetItem *it : m_fonts->selectedItems()) {
        const QString f = it->data(0, FamilyRole).toString();
        if (!out.contains(f))
            out << f;
    }
    return out;
}

void FontBook::selectFamily(const QString &family)
{
    m_search->setFocus();
    m_collections->setCurrentItem(m_collections->topLevelItem(0));
    for (int i = 0; i < m_fonts->topLevelItemCount(); ++i)
        if (m_fonts->topLevelItem(i)->data(0, FamilyRole).toString() == family) {
            m_fonts->setCurrentItem(m_fonts->topLevelItem(i));
            m_fonts->scrollToItem(m_fonts->topLevelItem(i), QAbstractItemView::PositionAtCenter);
        }
    m_fonts->setFocus();
}

void FontBook::updatePreview()
{
    const FontStore &store = FontStore::instance();
    QList<Face> faces;
    for (QTreeWidgetItem *it : m_fonts->selectedItems()) {
        if (it->data(0, FaceRole).isValid()) {
            const Face &f = store.faces().value(it->data(0, FaceRole).toInt());
            faces << f;
        } else {
            for (int i : store.facesOf(it->data(0, FamilyRole).toString()))
                faces << store.faces()[i];
        }
        if (faces.size() > 60)
            break;
    }
    m_sample->setFaces(faces);
    if (!faces.isEmpty()) {
        QFont f = store.font(faces.first(), m_sample->effectiveSize());
        m_custom->setFont(f);
    }
    m_slider->setProperty("syncing", true);
    m_slider->setValue(qRound(m_sample->effectiveSize()));
    m_slider->setProperty("syncing", false);
    if (Theme::mavericks() && !Theme::mojave()) {
        if (faces.isEmpty()) {
            m_faceLock->hide();
            m_faceStatus->clear();
        } else {
            const bool locked = !QFileInfo(QFileInfo(faces.first().file).absolutePath()).isWritable();
            m_faceLock->setVisible(locked);
            m_faceStatus->setText(faces.first().family);
        }
    } else {
        m_faceStatus->setText(faces.isEmpty() ? QString()
                                               : tr("%1, %2 pt.").arg(faces.first().family).arg(qRound(m_sample->effectiveSize())));
    }
}

void FontBook::setSize(const QString &text)
{
    const bool fit = text.compare(tr("Fit"), Qt::CaseInsensitive) == 0 || text.trimmed().isEmpty();
    const int px = fit ? 0 : qBound(6, text.toInt(), 288);
    m_size->setEditText(fit ? tr("Fit") : QString::number(px));
    m_sample->setPixelSize(px);
    m_slider->setProperty("syncing", true);
    m_slider->setValue(fit ? qRound(m_sample->effectiveSize()) : px);
    m_slider->setProperty("syncing", false);
    QFont f = m_custom->font();
    f.setPixelSize(fit ? 48 : px);
    m_custom->setFont(f);
}

void FontBook::setMode(SampleView::Mode m)
{
    m_mode = m;
    m_previewStack->setCurrentIndex(m == SampleView::Custom ? 1 : 0);
    m_sample->setMode(m);
    if (m_modeSeg)
        m_modeSeg->setSelected(int(m));
    if (QAction *a = m_act.value(QStringLiteral("mode%1").arg(int(m))))
        a->setChecked(true);
}

void FontBook::updateMenus()
{
    const QStringList fams = selectedFamilies();
    bool anyOn = false;
    for (const QString &f : fams)
        anyOn |= FontStore::instance().familyEnabled(f);
    const QString what = fams.size() == 1 ? tr("“%1” Family").arg(fams.first()) : fams.isEmpty() ? tr("Fonts") : tr("Fonts");
    if (QAction *a = m_act.value(QStringLiteral("enable"))) {
        a->setText(anyOn ? tr("Disable %1").arg(what) : tr("Enable %1").arg(what));
        a->setEnabled(!fams.isEmpty());
    }
    if (QAction *a = m_act.value(QStringLiteral("remove"))) {
        const bool inColl = FontStore::instance().isCollection(currentCollection());
        a->setText(inColl ? tr("Remove from “%1”").arg(currentCollection()) : tr("Remove %1…").arg(what));
        a->setEnabled(!fams.isEmpty());
    }
    const bool coll = FontStore::instance().isCollection(currentCollection());
    for (const char *k : {"renameColl", "deleteColl"})
        if (QAction *a = m_act.value(QString::fromLatin1(k)))
            a->setEnabled(coll);
    if (QAction *a = m_act.value(QStringLiteral("info")))
        a->setText(m_info ? tr("Hide Font Info") : tr("Show Font Info"));
    m_enable->setEnabled(!fams.isEmpty());
}

void FontBook::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = QStringLiteral("Font Book");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix Font Book\nDrawn after Font Book 2.2 for Mac OS X 10.6");
    info.icon = QApplication::windowIcon();
    info.preferences = [this] { showPrefs(); };
    addAppMenu(bar, this, info);

    auto act = [this](QMenu *m, const QString &id, const QString &text, const QKeySequence &key, auto fn) {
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
    act(file, QString(), tr("New Collection"), QKeySequence::New, [this] { newCollection(); });
    file->addSeparator();
    act(file, QString(), tr("Add Fonts…"), QKeySequence::Open, [this] { showInstallPanel(); });
    act(file, QString(), tr("Export Collection…"), QKeySequence(), [this] { exportCollection(); });
    file->addSeparator();
    act(file, QString(), tr("Validate Font"), QKeySequence(), [this] {
        QStringList files;
        for (const QString &fam : selectedFamilies())
            for (int i : FontStore::instance().facesOf(fam))
                if (!files.contains(FontStore::instance().faces()[i].file))
                    files << FontStore::instance().faces()[i].file;
        if (!files.isEmpty())
            validate(files, false);
    });
    act(file, QString(), tr("Validate File…"), QKeySequence(), [this] {
        const QStringList files = Aqua::getOpenFileNames(this, tr("Validate File"), QDir::homePath(),
                                                                tr("Fonts (*.ttf *.otf *.ttc *.otc *.pfb *.pfa *.woff *.woff2 *.pcf *.bdf);;All Files (*)"));
        if (!files.isEmpty())
            validate(files, false);
    });
    file->addSeparator();
    act(file, QString(), tr("Close"), QKeySequence::Close, [this] { close(); });
    act(file, QString(), tr("Print…"), QKeySequence::Print, [this] { print(); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, QString(), tr("Undo"), QKeySequence::Undo, [] {})->setEnabled(false);
    act(edit, QString(), tr("Redo"), QKeySequence::Redo, [] {})->setEnabled(false);
    edit->addSeparator();
    act(edit, QString(), tr("Copy"), QKeySequence::Copy, [this] {
        if (m_custom->hasFocus())
            m_custom->copy();
    });
    act(edit, QString(), tr("Paste"), QKeySequence::Paste, [this] {
        if (m_custom->hasFocus())
            m_custom->paste();
    });
    act(edit, QStringLiteral("remove"), tr("Remove Fonts…"), QKeySequence(Qt::Key_Delete), [this] { removeSelected(); })
        ->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    act(edit, QString(), tr("Select All"), QKeySequence::SelectAll, [this] {
        if (m_custom->hasFocus())
            m_custom->selectAll();
        else
            m_fonts->selectAll();
    });
    edit->addSeparator();
    act(edit, QStringLiteral("enable"), tr("Disable Fonts"), seq("Ctrl+Shift+E"), [this] { toggleEnabled(); });
    act(edit, QString(), tr("Look for Enabled Duplicates"), seq("Ctrl+Shift+L"), [this] {
        m_collections->setCurrentItem(m_collections->topLevelItem(0));
        m_search->setFocus();
        QList<QTreeWidgetItem *> dups;
        for (int i = 0; i < m_fonts->topLevelItemCount(); ++i)
            if (m_fonts->topLevelItem(i)->data(0, Qt::UserRole + 3).toBool())
                dups << m_fonts->topLevelItem(i);
        if (dups.isEmpty()) {
            alert(this, tr("No enabled duplicate fonts were found."), QString(), {tr("OK")});
            return;
        }
        m_fonts->clearSelection();
        for (QTreeWidgetItem *it : dups) {
            it->setSelected(true);
            it->setExpanded(true);
        }
        m_fonts->scrollToItem(dups.first());
        if (alert(this, tr("%n font families have enabled duplicates.", nullptr, int(dups.size())),
                  tr("Resolving keeps the newest copy of each font turned on and turns the others off."), {tr("Resolve Duplicates"), tr("Cancel")},
                  1) == 0)
            FontStore::instance().resolveDuplicates();
    });
    act(edit, QString(), tr("Resolve Duplicates"), QKeySequence(), [] { FontStore::instance().resolveDuplicates(); });
    edit->addSeparator();
    act(edit, QString(), tr("Find"), QKeySequence::Find, [this] { m_search->setFocus(); });

    QMenu *coll = bar->addMenu(tr("Collection"));
    act(coll, QString(), tr("New Collection"), QKeySequence(), [this] { newCollection(); });
    act(coll, QStringLiteral("renameColl"), tr("Rename Collection"), QKeySequence(), [this] {
        if (QTreeWidgetItem *it = m_collections->currentItem())
            m_collections->editItem(it);
    });
    act(coll, QStringLiteral("deleteColl"), tr("Delete Collection"), QKeySequence(), [this] {
        const QString c = currentCollection();
        if (!FontStore::instance().isCollection(c))
            return;
        if (alert(this, tr("Are you sure you want to delete the collection “%1”?").arg(c),
                  tr("The fonts in it are not removed from your computer."), {tr("Delete"), tr("Cancel")}, 1) == 0)
            FontStore::instance().deleteCollection(c);
    });
    coll->addSeparator();
    act(coll, QString(), tr("Enable Collection"), QKeySequence(), [this] {
        FontStore::instance().setEnabled(FontStore::instance().familiesIn(currentCollection()), true);
    });
    act(coll, QString(), tr("Disable Collection"), QKeySequence(), [this] {
        const QString c = currentCollection();
        if (alert(this, tr("Are you sure you want to turn off the fonts in “%1”?").arg(c),
                  tr("Applications will no longer be able to use them."), {tr("Disable"), tr("Cancel")}, 1) == 0)
            FontStore::instance().setEnabled(FontStore::instance().familiesIn(c), false);
    });

    QMenu *prev = bar->addMenu(tr("Preview"));
    auto *g = new QActionGroup(this);
    const struct {
        const char *t, *k;
        SampleView::Mode m;
    } modes[] = {{"Sample", "Ctrl+1", SampleView::Sample}, {"Repertoire", "Ctrl+2", SampleView::Repertoire}, {"Custom", "Ctrl+3", SampleView::Custom}};
    for (const auto &m : modes) {
        QAction *a = act(prev, QStringLiteral("mode%1").arg(int(m.m)), tr(m.t), seq(m.k), [this, mode = m.m] { setMode(mode); });
        a->setCheckable(true);
        a->setChecked(m.m == SampleView::Sample);
        g->addAction(a);
    }
    prev->addSeparator();
    act(prev, QStringLiteral("info"), tr("Show Font Info"), seq("Ctrl+I"), [this] {
        m_info = !m_info;
        m_sample->setShowInfo(m_info);
        updateMenus();
    });
    prev->addSeparator();
    act(prev, QString(), tr("Bigger"), seq("Ctrl++"), [this] { setSize(QString::number(qRound(m_sample->effectiveSize() * 1.25))); });
    act(prev, QString(), tr("Smaller"), seq("Ctrl+-"), [this] { setSize(QString::number(qRound(m_sample->effectiveSize() / 1.25))); });
    act(prev, QString(), tr("Fit"), seq("Ctrl+0"), [this] { setSize(tr("Fit")); });

    addWindowMenu(bar, this);
    addHelpMenu(bar, QStringLiteral("Font Book"),
                tr("<h2>Font Book Help</h2>"
                   "<p><b>Installing fonts.</b> Open a font file, or choose File &gt; Add Fonts, or drag font files onto the window. "
                   "Fonts go to your own font folder unless you choose Computer in Preferences.</p>"
                   "<p><b>Turning fonts off.</b> Select a family and click the check box button below the Font column, or choose "
                   "Edit &gt; Disable. Applications stop seeing the font the next time they start.</p>"
                   "<p><b>Collections</b> group families; drag-free: use the shortcut menu's Add to Collection.</p>"));
    connect(edit, &QMenu::aboutToShow, this, &FontBook::updateMenus);
}

void FontBook::toggleEnabled()
{
    const QStringList fams = selectedFamilies();
    if (fams.isEmpty())
        return;
    bool anyOn = false;
    for (const QString &f : fams)
        anyOn |= FontStore::instance().familyEnabled(f);
    if (anyOn) {
        const QString what = fams.size() == 1 ? tr("“%1”").arg(fams.first()) : tr("the %n selected font families", nullptr, int(fams.size()));
        const QString sys = QApplication::font().family();
        const bool system = fams.contains(sys) || fams.contains(Theme::family());
        if (alert(this, tr("Are you sure you want to turn off %1?").arg(what),
                  system ? tr("%1 is used by the system's interface. Turning it off may make text in some applications look different.").arg(sys)
                         : tr("Applications will no longer be able to use it."),
                  {tr("Disable"), tr("Cancel")}, 1) != 0)
            return;
    }
    FontStore::instance().setEnabled(fams, !anyOn);
}

void FontBook::removeSelected()
{
    const QStringList fams = selectedFamilies();
    if (fams.isEmpty())
        return;
    const QString c = currentCollection();
    if (FontStore::instance().isCollection(c)) {
        FontStore::instance().removeFromCollection(c, fams);
        return;
    }
    const QString what = fams.size() == 1 ? tr("“%1”").arg(fams.first()) : tr("the %n selected font families", nullptr, int(fams.size()));
    if (alert(this, tr("Are you sure you want to remove %1?").arg(what),
              tr("The font files will be moved to the Trash. Fonts installed for all users need an administrator's password."),
              {tr("Remove"), tr("Cancel")}, 1) != 0)
        return;
    QString err;
    if (!FontStore::instance().remove(fams, &err))
        alert(this, tr("Some fonts could not be removed."), err, {tr("OK")});
}

void FontBook::newCollection()
{
    const QString name = FontStore::instance().newCollection(tr("New Collection"));
    for (int i = 0; i < m_collections->topLevelItemCount(); ++i)
        if (m_collections->topLevelItem(i)->data(0, Qt::UserRole + 1).toString() == name) {
            m_collections->setCurrentItem(m_collections->topLevelItem(i));
            m_collections->editItem(m_collections->topLevelItem(i));
        }
}

void FontBook::exportCollection()
{
    const QString dir = Aqua::getExistingDirectory(this, tr("Export Collection"), QDir::homePath());
    if (dir.isEmpty())
        return;
    const QString target = QDir(dir).filePath(currentCollection());
    QDir().mkpath(target);
    int copied = 0;
    for (const QString &fam : FontStore::instance().familiesIn(currentCollection()))
        for (int i : FontStore::instance().facesOf(fam)) {
            const QString f = FontStore::instance().faces()[i].file;
            const QString to = QDir(target).filePath(QFileInfo(f).fileName());
            if (!f.isEmpty() && !QFileInfo::exists(to) && QFile::copy(f, to))
                ++copied;
        }
    alert(this, tr("%n font file(s) exported.", nullptr, copied), target, {tr("OK")});
}

void FontBook::print()
{
    QPrinter printer(QPrinter::HighResolution);
    QPrintDialog dlg(&printer, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QPainter p(&printer);
    const QRect page = printer.pageLayout().paintRectPixels(printer.resolution());
    const qreal scale = printer.resolution() / 96.0;
    const int width = int(page.width() / scale);
    SampleView view;
    view.setFaces({});
    view.setMode(SampleView::Sample);
    QList<Face> faces;
    for (const QString &fam : selectedFamilies())
        for (int i : FontStore::instance().facesOf(fam))
            faces << FontStore::instance().faces()[i];
    view.resize(width, int(page.height() / scale));
    view.setPixelSize(m_sample->effectiveSize());
    view.setFaces(faces);
    const int total = view.contentHeight(width);
    const int pageH = int(page.height() / scale);
    p.scale(scale, scale);
    for (int y = 0; y < total; y += pageH) {
        if (y > 0)
            printer.newPage();
        p.save();
        p.translate(0, -y);
        p.setClipRect(QRect(0, y, width, pageH));
        view.paintTo(p, width, true);
        p.restore();
    }
}

void FontBook::showInstallPanel()
{
    const QStringList files = Aqua::getOpenFileNames(this, tr("Add Fonts"), QDir::homePath(),
                                                            tr("Fonts (*.ttf *.otf *.ttc *.otc *.pfb *.pfa *.woff *.woff2 *.pcf *.bdf);;All Files (*)"));
    if (files.isEmpty())
        return;
    if (QSettings().value(QStringLiteral("ValidateBeforeInstall"), true).toBool()) {
        bool clean = true;
        for (const QString &f : files)
            clean &= validateFile(f).level == 0;
        if (!clean) {
            validate(files, true);
            return;
        }
    }
    QString err;
    const QStringList fams = FontStore::instance().install(files, QSettings().value(QStringLiteral("InstallLocation")).toInt() == 1, &err);
    if (!err.isEmpty())
        alert(this, tr("Some fonts could not be installed."), err, {tr("OK")});
    if (!fams.isEmpty())
        selectFamily(fams.first());
}

void FontBook::validate(const QStringList &files, bool forInstall)
{
    auto *w = new ValidationWindow(files, forInstall);
    w->show();
}

void FontBook::showInFileManager()
{
    QStringList uris;
    for (const QString &fam : selectedFamilies())
        for (int i : FontStore::instance().facesOf(fam))
            uris << QUrl::fromLocalFile(FontStore::instance().faces()[i].file).toString();
    if (uris.isEmpty())
        return;
#ifdef HAVE_DBUS
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("/org/freedesktop/FileManager1"),
                                                    QStringLiteral("org.freedesktop.FileManager1"), QStringLiteral("ShowItems"));
    m << QStringList{uris.first()} << QString();
    if (QDBusConnection::sessionBus().send(m))
        return;
#endif
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(QUrl(uris.first()).toLocalFile()).absolutePath()));
}

void FontBook::fontContextMenu(const QPoint &pos)
{
    if (!m_fonts->itemAt(pos))
        return;
    updateMenus();
    QMenu menu(this);
    menu.addAction(m_act.value(QStringLiteral("enable")));
    menu.addAction(m_act.value(QStringLiteral("remove")));
    menu.addSeparator();
    QMenu *add = menu.addMenu(tr("Add to Collection"));
    for (const QString &c : FontStore::instance().collectionNames())
        add->addAction(c, this, [this, c] { FontStore::instance().addToCollection(c, selectedFamilies()); });
    add->addSeparator();
    add->addAction(tr("New Collection…"), this, [this] {
        const QStringList fams = selectedFamilies();
        const QString name = FontStore::instance().newCollection(tr("New Collection"));
        FontStore::instance().addToCollection(name, fams);
    });
    menu.addSeparator();
    menu.addAction(tr("Validate Font"), this, [this] {
        QStringList files;
        for (const QString &fam : selectedFamilies())
            for (int i : FontStore::instance().facesOf(fam))
                files << FontStore::instance().faces()[i].file;
        files.removeDuplicates();
        validate(files, false);
    });
    menu.addAction(tr("Show in File Manager"), this, &FontBook::showInFileManager);
    menu.exec(m_fonts->viewport()->mapToGlobal(pos));
}

void FontBook::collectionContextMenu(const QPoint &pos)
{
    QMenu menu(this);
    menu.addAction(tr("New Collection"), this, &FontBook::newCollection);
    if (FontStore::instance().isCollection(currentCollection())) {
        menu.addAction(m_act.value(QStringLiteral("renameColl")));
        menu.addAction(m_act.value(QStringLiteral("deleteColl")));
    }
    menu.addSeparator();
    menu.addAction(tr("Export Collection…"), this, &FontBook::exportCollection);
    menu.exec(m_collections->viewport()->mapToGlobal(pos));
}

void FontBook::showPrefs()
{
    static QPointer<Panel> panel;
    if (!panel) {
        panel = new Panel(nullptr, false);
        panel->setTitle(tr("Font Book Preferences"));
        auto *body = new QWidget;
        auto *f = new QFormLayout(body);
        f->setContentsMargins(20, 16, 20, 16);
        f->setLabelAlignment(Qt::AlignRight);
        auto *where = new PopUp;
        where->setItems({tr("User"), tr("Computer")});
        where->setCurrentIndex(QSettings().value(QStringLiteral("InstallLocation")).toInt());
        connect(where, &PopUp::activated, panel, [](int i) { QSettings().setValue(QStringLiteral("InstallLocation"), i); });
        f->addRow(tr("Default Install Location:"), where);
        auto *validate = new QCheckBox(tr("Validate fonts before installing"));
        validate->setChecked(QSettings().value(QStringLiteral("ValidateBeforeInstall"), true).toBool());
        connect(validate, &QCheckBox::toggled, panel, [](bool on) { QSettings().setValue(QStringLiteral("ValidateBeforeInstall"), on); });
        f->addRow(QString(), validate);
        auto *alertSys = new QCheckBox(tr("Alert me if system fonts change"));
        alertSys->setChecked(QSettings().value(QStringLiteral("AlertSystemChange"), true).toBool());
        connect(alertSys, &QCheckBox::toggled, panel, [](bool on) { QSettings().setValue(QStringLiteral("AlertSystemChange"), on); });
        f->addRow(QString(), alertSys);
        auto *note = new QLabel(tr("Fonts you turn off are hidden from every application\nthe next time it starts."));
        note->setFont(Theme::font(11));
        note->setStyleSheet(QStringLiteral("color: palette(mid)"));
        f->addRow(QString(), note);
        panel->setCentralWidget(body);
        panel->resize(460, 190);
    }
    panel->show();
    panel->raise();
}

void FontBook::devShow(const QString &what)
{
    if (what == QLatin1String("info")) {
        m_info = true;
        m_sample->setShowInfo(true);
    } else if (what == QLatin1String("repertoire")) {
        setMode(SampleView::Repertoire);
    } else if (what == QLatin1String("custom")) {
        setMode(SampleView::Custom);
    } else if (what == QLatin1String("prefs")) {
        showPrefs();
    } else if (what.startsWith(QLatin1String("select:"))) {
        selectFamily(what.mid(7));
    } else if (what.startsWith(QLatin1String("validate:"))) {
        validate(what.mid(9).split(QLatin1Char(';')), true);
    } else if (what.startsWith(QLatin1String("collection:"))) {
        for (int i = 0; i < m_collections->topLevelItemCount(); ++i)
            if (m_collections->topLevelItem(i)->data(0, Qt::UserRole + 1).toString() == what.mid(11))
                m_collections->setCurrentItem(m_collections->topLevelItem(i));
    } else if (what.startsWith(QLatin1String("size:"))) {
        setSize(what.mid(5));
    }
}

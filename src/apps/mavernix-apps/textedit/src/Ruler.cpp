#include "Ruler.h"
#include <QLocale>

#include "AquaArt.h"
#include "AquaPaint.h"
#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QGuiApplication>
#include <QColorDialog>
#include <QComboBox>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QFontInfo>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextEdit>
#include <QTextList>

using namespace Aqua;

qreal Ruler::pxPerPt()
{
    static const qreal f = [] {
        if (QScreen *s = QGuiApplication::primaryScreen())
            return s->logicalDotsPerInchY() / 72.0;
        return 96.0 / 72.0;
    }();
    return f;
}

static Segmented::Glyph alignGlyph(int kind)
{
    return [kind](QPainter &p, const QRectF &r, const QColor &c) {
        const qreal widths[4] = {11, 7, 11, 8};
        const qreal full = 11;
        const qreal x0 = r.center().x() - full / 2;
        for (int i = 0; i < 4; ++i) {
            const qreal w = kind == 2 ? full : widths[i];
            qreal x = x0;
            if (kind == 1)
                x = r.center().x() - w / 2;
            else if (kind == 3)
                x = x0 + full - w;
            p.fillRect(QRectF(x, r.center().y() - 4.5 + i * 3, w, 1.4), c);
        }
    };
}

class ColorWell : public QWidget {
public:
    std::function<void(const QColor &)> picked;
    explicit ColorWell(const QColor &c, bool highlight, QWidget *parent = nullptr)
        : QWidget(parent)
        , m_color(c)
        , m_highlight(highlight)
    {
        setFixedSize(Theme::mojave() ? QSize(23, 18) : Theme::mavericks() ? QSize(21, 17) : QSize(24, 19));
    }
    void setColor(const QColor &c)
    {
        if (c != m_color) {
            m_color = c;
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        if (Theme::mavericks() && (Theme::mojave() || !Theme::dark())) {
            Paint::textured(p, QRectF(rect()).adjusted(0.5, 0.5, -0.5, -1), 3, false, false);
            const QRectF ring = QRectF(rect()).adjusted(2, 2, -2, -2.5);
            const QRectF in = Theme::mojave() ? ring.adjusted(0.5, 0.5, -0.5, -0.5) : ring.adjusted(1, 1, -1, -1);
            if (Theme::mojave()) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(Qt::NoPen);
                p.setBrush(m_color.alpha() == 0 ? QColor(Qt::white) : m_color);
                p.drawRoundedRect(in, 2, 2);
            } else {
                p.fillRect(ring, QColor(138, 138, 138));
                p.fillRect(in, m_color.alpha() == 0 ? QColor(Qt::white) : m_color);
            }
            if (m_highlight) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setFont(Theme::font(13));
                p.setPen(m_color.alpha() && m_color.lightness() < 120 ? Qt::white : Qt::black);
                p.drawText(in.translated(0, -1.5), Qt::AlignCenter, QStringLiteral("a"));
            }
            if (m_color.alpha() == 0) {
                p.setRenderHint(QPainter::Antialiasing);
                p.setPen(QPen(QColor(235, 50, 50), 1));
                p.drawLine(in.bottomLeft(), in.topRight());
            }
            return;
        }
        Paint::vgradient(p, r, QColor(255, 255, 255), QColor(236, 236, 236));
        p.setPen(QColor(150, 150, 150));
        p.drawRect(r);
        const QRectF in = r.adjusted(4, 4, -4, -4);
        if (m_color.alpha() == 0) {
            p.fillRect(in, Qt::white);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(QPen(QColor(220, 40, 40), 1.2));
            p.drawLine(in.bottomLeft(), in.topRight());
        } else {
            p.fillRect(in, m_color);
        }
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QColor(0, 0, 0, 90));
        p.drawRect(in);
        if (m_highlight) {
            p.setFont(Theme::font(10, true));
            p.setPen(m_color.alpha() && m_color.lightness() < 120 ? Qt::white : Qt::black);
            p.drawText(in, Qt::AlignCenter, QStringLiteral("a"));
        }
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (!rect().contains(e->pos()))
            return;
        const QColor c = QColorDialog::getColor(m_color.alpha() ? m_color : QColor(Qt::yellow), this, QString(),
                                                QColorDialog::ShowAlphaChannel);
        if (c.isValid() && picked)
            picked(c);
    }

private:
    QColor m_color;
    bool m_highlight;
};

void Ruler::mergeChar(const std::function<void(QTextCharFormat &)> &fn)
{
    if (m_updating)
        return;
    QTextCharFormat f;
    fn(f);
    m_editor->mergeCurrentCharFormat(f);
    m_editor->setFocus();
}

void Ruler::buildFormatBar(QHBoxLayout *row)
{
    m_family = new QFontComboBox(this);
    m_family->setEditable(false);
    m_family->setFont(Theme::font(9));
    m_family->setFixedSize(97, 16);
    connect(m_family, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) {
        if (m_updating)
            return;
        mergeChar([&f](QTextCharFormat &c) { c.setFontFamilies({f.family()}); });
        refresh();
    });
    row->addWidget(m_family);
    m_face = new QComboBox(this);
    m_face->setFont(Theme::font(9));
    m_face->setFixedSize(77, 16);
    connect(m_face, &QComboBox::activated, this, [this](int) {
        const QString style = m_face->currentText();
        const QFont f = QFontDatabase::font(m_family->currentFont().family(), style, 12);
        mergeChar([&](QTextCharFormat &c) {
            c.setFontWeight(f.weight());
            c.setFontItalic(f.italic());
        });
    });
    row->addWidget(m_face);
    m_size = new QComboBox(this);
    m_size->setEditable(true);
    m_size->setFont(Theme::font(9));
    m_size->setFixedSize(45, 16);
    for (QWidget *w : {static_cast<QWidget *>(m_family), static_cast<QWidget *>(m_face), static_cast<QWidget *>(m_size)})
        w->setProperty("aquaTextured", true);
    for (int sz : {9, 10, 11, 12, 13, 14, 18, 24, 36, 48, 64, 72, 96, 144, 288})
        m_size->addItem(QString::number(sz));
    connect(m_size, &QComboBox::textActivated, this, [this](const QString &t) {
        const qreal pt = t.toDouble();
        if (pt > 0)
            mergeChar([pt](QTextCharFormat &c) { c.setFontPointSize(pt); });
    });
    row->addWidget(m_size);
    row->addSpacing(4);
    m_fg = new ColorWell(Qt::black, false, this);
    m_fg->setToolTip(tr("Text color"));
    m_fg->picked = [this](const QColor &c) {
        mergeChar([&c](QTextCharFormat &f) { f.setForeground(c); });
        refresh();
    };
    row->addWidget(m_fg);
    m_bg = new ColorWell(Qt::transparent, true, this);
    m_bg->setToolTip(tr("Text background color"));
    m_bg->picked = [this](const QColor &c) {
        mergeChar([&c](QTextCharFormat &f) { f.setBackground(c); });
        refresh();
    };
    row->addWidget(m_bg);
    row->addSpacing(4);
    m_bius = new Segmented(Segmented::SelectAny, Segmented::Textured, this);
    const struct {
        bool b, i, u;
        const char *tip;
    } styles[] = {{true, false, false, "Bold"}, {false, true, false, "Italic"}, {false, false, true, "Underline"}};
    for (const auto &st : styles) {
        const bool b = st.b, it = st.i, u = st.u;
        m_bius->addSegment([b, it, u](QPainter &p, const QRectF &r, const QColor &c) {
            QFont f = Theme::font(Theme::mojave() ? 13 : 11, b);
            if (!Theme::mojave())
                f.setFamily(QStringLiteral("serif"));
            f.setItalic(it);
            f.setUnderline(u);
            p.setFont(f);
            p.setPen(c);
            p.drawText(r, Qt::AlignCenter, b ? QStringLiteral("B") : it ? QStringLiteral("I") : QStringLiteral("U"));
        },
                           18);
    }
    for (int i = 0; i < 3; ++i)
        m_bius->setSegmentToolTip(i, tr(styles[i].tip));
    m_bius->setFixedHeight(16);
    connect(m_bius, &Segmented::clicked, this, [this](int seg) {
        const bool on = m_bius->isSelected(seg);
        mergeChar([seg, on](QTextCharFormat &f) {
            if (seg == 0)
                f.setFontWeight(on ? QFont::Bold : QFont::Normal);
            else if (seg == 1)
                f.setFontItalic(on);
            else
                f.setFontUnderline(on);
        });
    });
    row->addWidget(m_bius);
    row->addSpacing(4);
}

Ruler::Ruler(QTextEdit *editor, QWidget *parent)
    : QWidget(parent)
    , m_editor(editor)
{
    const bool mav = Theme::mavericks();
    setFixedHeight(Theme::mojave() ? 32 : mav ? 25 : 46);
    setMouseTracking(true);
    auto *row = new QHBoxLayout;
    row->setContentsMargins(mav ? 2 : 6, mav ? 0 : 3, 6, 0);
    row->setSpacing(mav ? 4 : 6);
    const PopUp::Size popSize = mav ? PopUp::Mini : PopUp::Small;
    const int segH = mav ? 16 : 19;

    m_styles = new PopUp(this, popSize);
    auto *stylesMenu = new QMenu(this);
    auto styleAction = [this, stylesMenu](const QString &name, std::function<void(QTextCharFormat &)> fn) {
        stylesMenu->addAction(name, this, [this, fn] {
            QTextCharFormat f;
            fn(f);
            m_editor->mergeCurrentCharFormat(f);
        });
    };
    styleAction(tr("Bold"), [](QTextCharFormat &f) { f.setFontWeight(QFont::Bold); });
    styleAction(tr("Italic"), [](QTextCharFormat &f) { f.setFontItalic(true); });
    styleAction(tr("Underline"), [](QTextCharFormat &f) { f.setFontUnderline(true); });
    styleAction(tr("Outline"), [](QTextCharFormat &f) { f.setTextOutline(QPen(Qt::black, 0.5)); });
    stylesMenu->addSeparator();
    styleAction(tr("Plain"), [this](QTextCharFormat &f) {
        f.setFontWeight(QFont::Normal);
        f.setFontItalic(false);
        f.setFontUnderline(false);
        f.setTextOutline(QPen(Qt::NoPen));
        f.setFontStrikeOut(false);
    });
    m_styles->setTextured(mav);
    m_styles->setPullDown(mav ? QStringLiteral("¶") : tr("Styles"), stylesMenu);
    m_styles->setMinimumTextWidth(mav ? 12 : 64);
    if (mav)
        m_styles->setFixedWidth(28);
    row->addWidget(m_styles);
    if (mav)
        buildFormatBar(row);

    m_align = new Segmented(Segmented::SelectOne, mav ? Segmented::Textured : Segmented::SmallSquare, this);
    const bool mav9 = mav && !Theme::mojave();
    m_align->setProperty("rightThird", mav9);
    if (mav9) {
        const bool dk = Theme::dark();
        m_align->setProperty("aquaGlyph", dk ? QColor(200, 200, 202) : QColor(104, 104, 104));
        m_align->setProperty("aquaGlyphOn", dk ? QColor(250, 250, 250) : QColor(210, 210, 210));
    }
    for (int i = 0; i < 4; ++i) {
        const int kind = mav9 && i >= 2 ? 5 - i : i;
        m_align->addSegment(mav9 ? Aqua::artGlyph(QStringLiteral("mav-align-%1").arg(kind), alignGlyph(kind)) : alignGlyph(kind),
                            mav9 ? 19 : 24);
        const QString tips[4] = {tr("Align Left"), tr("Center"), tr("Justify"), tr("Align Right")};
        m_align->setSegmentToolTip(i, tips[kind]);
    }
    m_align->setFixedHeight(segH);
    connect(m_align, &Segmented::clicked, this, [this](int s) {
        const Qt::Alignment al[4] = {Qt::AlignLeft | Qt::AlignAbsolute, Qt::AlignHCenter, Qt::AlignJustify, Qt::AlignRight | Qt::AlignAbsolute};
        const int kind = m_align->property("rightThird").toBool() && s >= 2 ? 5 - s : s;
        m_editor->setAlignment(al[kind]);
        refresh();
    });
    row->addWidget(m_align);

    m_spacing = new PopUp(this, popSize);
    m_spacing->setProperty("aquaUpDown", true);
    auto *spacingMenu = m_spacingMenu = new QMenu(this);
    for (const qreal v : {1.0, 1.1, 1.2, 1.5, 2.0}) {
        spacingMenu->addAction(QString::number(v, 'f', 1), this, [this, v] {
            mergeBlock([v](QTextBlockFormat &f) { f.setLineHeight(v * 100, QTextBlockFormat::ProportionalHeight); });
        });
    }
    spacingMenu->addSeparator();
    spacingMenu->addAction(tr("Other…"), this, &Ruler::spacingOtherRequested);
    m_spacing->setTextured(mav);
    m_spacing->setPullDown(mav ? QStringLiteral("1.0") : tr("Spacing"), spacingMenu);
    m_spacing->setMinimumTextWidth(mav ? 14 : 64);
    row->addWidget(m_spacing);

    m_lists = new PopUp(this, popSize);
    auto *listMenu = m_listMenu = new QMenu(this);
    const QList<QPair<QString, int>> lists = {{tr("None"), 0},
                                              {QStringLiteral("•"), QTextListFormat::ListDisc},
                                              {QStringLiteral("◦"), QTextListFormat::ListCircle},
                                              {QStringLiteral("▪"), QTextListFormat::ListSquare},
                                              {QStringLiteral("1. 2. 3."), QTextListFormat::ListDecimal},
                                              {QStringLiteral("a. b. c."), QTextListFormat::ListLowerAlpha},
                                              {QStringLiteral("A. B. C."), QTextListFormat::ListUpperAlpha},
                                              {QStringLiteral("i. ii. iii."), QTextListFormat::ListLowerRoman},
                                              {QStringLiteral("I. II. III."), QTextListFormat::ListUpperRoman}};
    for (const auto &l : lists) {
        const int st = l.second;
        listMenu->addAction(l.first, this, [this, st] { emit listRequested(st); });
        if (st == 0)
            listMenu->addSeparator();
    }
    m_lists->setTextured(mav);
    m_lists->setPullDown(mav ? QStringLiteral("☰") : tr("Lists"), listMenu);
    if (mav && !Theme::mojave()) {
        const Segmented::Glyph list = Aqua::artGlyph(QStringLiteral("mav-list"), [](QPainter &p, const QRectF &r, const QColor &c) {
            p.setPen(c);
            p.drawText(r, Qt::AlignCenter, QStringLiteral("\u2630"));
        });
        const bool dk = Theme::dark();
        m_lists->setTitleGlyph([list, dk](QPainter &p, const QRectF &r, const QColor &) {
            list(p, r, dk ? QColor(205, 205, 207) : QColor(80, 80, 80));
        });
        m_lists->setProperty("aquaArrowColor", dk ? QColor(200, 200, 202) : QColor(84, 84, 84));
        m_spacing->setProperty("aquaArrowColor", dk ? QColor(200, 200, 202) : QColor(64, 64, 64));
    }
    m_lists->setMinimumTextWidth(mav ? 14 : 64);
    if (mav && !Theme::mojave()) {
        auto *pair = new QHBoxLayout;
        pair->setContentsMargins(0, 0, 0, 0);
        pair->setSpacing(1);
        row->removeWidget(m_spacing);
        pair->addWidget(m_spacing);
        pair->addWidget(m_lists);
        row->addLayout(pair);
    } else {
        row->addWidget(m_lists);
    }
    row->addStretch();
    m_tabWell = new Segmented(Segmented::SelectOne, Segmented::SmallSquare, this);
    const QTextOption::TabType kinds[4] = {QTextOption::LeftTab, QTextOption::CenterTab, QTextOption::RightTab, QTextOption::DelimiterTab};
    for (int i = 0; i < 4; ++i)
        m_tabWell->addSegment([i](QPainter &p, const QRectF &r, const QColor &c) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(c);
            const QPointF o = r.center();
            QPolygonF g;
            if (i == 0)
                g << o + QPointF(-2, -4) << o + QPointF(3, 0) << o + QPointF(-2, 4);
            else if (i == 1)
                g << o + QPointF(0, -4) << o + QPointF(4, 0) << o + QPointF(0, 4) << o + QPointF(-4, 0);
            else if (i == 2)
                g << o + QPointF(2, -4) << o + QPointF(-3, 0) << o + QPointF(2, 4);
            if (i < 3)
                p.drawPolygon(g);
            else {
                p.drawEllipse(o, 3.5, 3.5);
                p.setBrush(Qt::white);
                p.drawEllipse(o, 1.2, 1.2);
            }
            p.restore();
        },
                              20);
    m_tabWell->setSelected(0);
    m_tabWell->setFixedHeight(segH);
    m_tabWell->setSegmentToolTip(0, tr("Left Tab"));
    m_tabWell->setSegmentToolTip(1, tr("Center Tab"));
    m_tabWell->setSegmentToolTip(2, tr("Right Tab"));
    m_tabWell->setSegmentToolTip(3, tr("Decimal Tab"));
    connect(m_tabWell, &Segmented::clicked, this, [this, kinds](int s) { m_tabType = kinds[s]; });
    row->addWidget(m_tabWell);
    m_tabWell->setVisible(!mav);
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 0, 0, 0);
    if (mav) {
        m_formatBar = new QWidget(this);
        m_formatBar->setFixedHeight(25);
        m_formatBar->setLayout(row);
    } else {
        v->addLayout(row);
    }
    v->addStretch();

    connect(m_editor, &QTextEdit::cursorPositionChanged, this, &Ruler::refresh);
    connect(m_editor->horizontalScrollBar(), &QScrollBar::valueChanged, this, qOverload<>(&QWidget::update));
    connect(&Theme::instance(), &Theme::changed, this, qOverload<>(&QWidget::update));
    refresh();
}

Ruler::~Ruler()
{
    delete m_formatBar;
}

void Ruler::setVisible(bool visible)
{
    QWidget::setVisible(visible);
    if (m_formatBar)
        m_formatBar->setVisible(visible);
    emit shownChanged(visible);
}

void Ruler::refresh()
{
    const QTextCursor c = m_editor->textCursor();
    m_fmt = c.blockFormat();
    const Qt::Alignment al = m_fmt.alignment();
    const int kind = al & Qt::AlignHCenter ? 1 : al & Qt::AlignJustify ? 2 : al & Qt::AlignRight ? 3 : 0;
    m_align->setSelected(m_align->property("rightThird").toBool() && kind >= 2 ? 5 - kind : kind);
    qreal spacing = 1.0;
    if (m_fmt.lineHeightType() == QTextBlockFormat::ProportionalHeight)
        spacing = m_fmt.lineHeight() / 100.0;
    const QString cur = QString::number(spacing, 'f', 1);
    for (QAction *a : m_spacingMenu->actions()) {
        a->setCheckable(!a->isSeparator() && a->text() != tr("Other…"));
        a->setChecked(a->text() == cur);
    }
    int style = 0;
    if (QTextList *l = c.currentList())
        style = l->format().style();
    static const QStringList names = {QStringLiteral("•"), QStringLiteral("◦"), QStringLiteral("▪"), QStringLiteral("1. 2. 3."),
                                      QStringLiteral("a. b. c."), QStringLiteral("A. B. C."), QStringLiteral("i. ii. iii."),
                                      QStringLiteral("I. II. III.")};
    static const int styles[] = {QTextListFormat::ListDisc, QTextListFormat::ListCircle, QTextListFormat::ListSquare, QTextListFormat::ListDecimal,
                                 QTextListFormat::ListLowerAlpha, QTextListFormat::ListUpperAlpha, QTextListFormat::ListLowerRoman,
                                 QTextListFormat::ListUpperRoman};
    QString on = tr("None");
    for (int k = 0; k < names.size(); ++k)
        if (styles[k] == style)
            on = names[k];
    for (QAction *a : m_listMenu->actions()) {
        a->setCheckable(!a->isSeparator());
        a->setChecked(a->text() == on);
    }
    if (m_family) {
        m_spacing->setPullDown(cur, m_spacingMenu);
        m_updating = true;
        const QTextCharFormat cf = c.charFormat();
        const QFont font = cf.font().resolve(m_editor->document()->defaultFont());
        const QString fam = font.family();
        if (m_family->currentFont().family() != fam) {
            const QSignalBlocker block(m_family);
            m_family->setCurrentFont(QFont(fam));
        }
        QStringList faces = QFontDatabase::styles(fam);
        if (faces.isEmpty())
            faces = QFontDatabase::styles(QFontInfo(QFont(fam)).family());
        if (m_face->count() != faces.size() || (m_face->count() && m_face->itemText(0) != faces.value(0))) {
            m_face->clear();
            m_face->addItems(faces);
        }
        int fi = m_face->findText(QFontDatabase::styleString(font));
        if (fi < 0 && font.weight() == QFont::Normal && !font.italic())
            for (const char *plain : {"Regular", "Book", "Roman", "Normal", "Medium"})
                if ((fi = m_face->findText(QLatin1String(plain))) >= 0)
                    break;
        m_face->setCurrentIndex(fi >= 0 ? fi : 0);
        qreal pt = cf.fontPointSize() > 0 ? cf.fontPointSize() : m_editor->document()->defaultFont().pointSizeF();
        if (pt <= 0)
            pt = font.pixelSize() > 0 ? font.pixelSize() / pxPerPt() : m_editor->font().pointSizeF();
        if (pt <= 0)
            pt = QFontInfo(m_editor->font()).pointSizeF();
        m_size->setEditText(QString::number(qRound(pt * 2) / 2.0, 'g', 4));
        m_fg->setColor(cf.foreground().style() != Qt::NoBrush ? cf.foreground().color() : m_editor->palette().color(QPalette::Text));
        m_bg->setColor(cf.background().style() != Qt::NoBrush ? cf.background().color() : QColor(Qt::transparent));
        m_bius->setSelected(0, font.bold());
        m_bius->setSelected(1, font.italic());
        m_bius->setSelected(2, font.underline());
        m_updating = false;
    }
    update();
}

QTextBlockFormat Ruler::currentRuler() const
{
    return m_editor->textCursor().blockFormat();
}

void Ruler::applyRuler(const QTextBlockFormat &f)
{
    mergeBlock([&f](QTextBlockFormat &b) {
        b.setAlignment(f.alignment());
        b.setLeftMargin(f.leftMargin());
        b.setRightMargin(f.rightMargin());
        b.setTextIndent(f.textIndent());
        b.setTabPositions(f.tabPositions());
        b.setLineHeight(f.lineHeight(), f.lineHeightType());
        b.setTopMargin(f.topMargin());
        b.setBottomMargin(f.bottomMargin());
    });
}

void Ruler::mergeBlock(const std::function<void(QTextBlockFormat &)> &fn)
{
    QTextCursor c = m_editor->textCursor();
    c.beginEditBlock();
    const int start = c.selectionStart(), end = c.selectionEnd();
    QTextBlock b = m_editor->document()->findBlock(start);
    const QTextBlock last = m_editor->document()->findBlock(end);
    while (b.isValid()) {
        QTextCursor bc(b);
        QTextBlockFormat f = b.blockFormat();
        fn(f);
        bc.setBlockFormat(f);
        if (b == last)
            break;
        b = b.next();
    }
    c.endEditBlock();
    refresh();
}

qreal Ruler::originX() const
{
    const QPoint vp = m_editor->viewport()->mapTo(window(), QPoint(0, 0));
    const QPoint me = mapTo(window(), QPoint(0, 0));
    return vp.x() - me.x() + m_editor->document()->documentMargin() - m_editor->horizontalScrollBar()->value();
}

qreal Ruler::textWidth() const
{
    const QTextDocument *d = m_editor->document();
    const qreal w = d->textWidth() > 0 ? d->textWidth() : m_editor->viewport()->width();
    return w - 2 * d->documentMargin();
}

void Ruler::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const Colors &c = Theme::c();
    p.fillRect(rect(), c.window);
    p.fillRect(QRect(0, height() - 1, width(), 1), c.mojave && !c.dark ? QColor(216, 216, 216) : c.dark ? QColor(14, 14, 14) : QColor(150, 150, 150));

    const qreal ox = originX();
    const qreal inch = 72 * pxPerPt();
    const qreal tw = textWidth();
    const QColor tick = c.mojave ? (c.dark ? QColor(110, 110, 112) : QColor(181, 181, 181)) : c.dark ? QColor(170, 170, 170) : QColor(76, 76, 76);
    const QColor figure = c.mojave ? (c.dark ? QColor(220, 220, 222) : QColor(37, 37, 37)) : c.dark ? QColor(150, 150, 150) : QColor(118, 118, 118);
    const int base = rulerBase();
    p.setPen(tick);
    p.drawLine(QPointF(0, base + 0.5), QPointF(width(), base + 0.5));
    p.setFont(Theme::font(9));
    for (int i = 0; ox + i * inch / 8.0 < width() + 4; ++i) {
        const qreal x = std::floor(ox + i * inch / 8.0) + 0.5;
        if (x < 0)
            continue;
        const int len = (i % 8 == 0) ? 10 : (i % 4 == 0) ? 5 : (i % 2 == 0) ? 3 : 2;
        p.setPen(tick);
        p.drawLine(QPointF(x, base + 1), QPointF(x, base + len));
        if (i % 8 == 0) {
            p.setPen(figure);
            p.drawText(QRectF(x + 2, base + 1, 20, 10), Qt::AlignLeft | Qt::AlignVCenter, QString::number(i / 8));
        }
    }

    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor mark = c.mojave ? (c.dark ? QColor(160, 160, 162) : QColor(120, 120, 120)) : c.dark ? QColor(225, 225, 225) : QColor(28, 28, 28);
    p.setPen(Qt::NoPen);
    p.setBrush(mark);
    auto tabMark = [&](qreal x, QTextOption::TabType type) {
        QPolygonF g;
        const qreal y = base - 5.5;
        if (type == QTextOption::RightTab)
            g << QPointF(x, y - 4.5) << QPointF(x - 5, y) << QPointF(x, y + 4.5);
        else if (type == QTextOption::CenterTab)
            g << QPointF(x, y - 4.5) << QPointF(x + 4.5, y) << QPointF(x, y + 4.5) << QPointF(x - 4.5, y);
        else if (type == QTextOption::DelimiterTab) {
            p.drawEllipse(QPointF(x, y), 4, 4);
            return;
        } else
            g << QPointF(x, y - 4.5) << QPointF(x + 5, y) << QPointF(x, y + 4.5);
        p.drawPolygon(g);
    };
    QList<QTextOption::Tab> tabs = m_fmt.tabPositions();
    if (tabs.isEmpty()) {
        const qreal step = Theme::mavericks() && !Theme::mountainLion() && !Theme::mojave() ? inch / 2 : inch;
        for (qreal x = step; x < tw - 2; x += step)
            tabMark(ox + x, QTextOption::LeftTab);
    }
    for (int i = 0; i < tabs.size(); ++i) {
        qreal x = ox + tabs[i].position;
        if (m_drag == TabStop && m_dragTab == i)
            x = m_dragX;
        if (m_drag == TabStop && m_dragTab == i && m_dragOff)
            continue;
        tabMark(x, tabs[i].type);
    }

    qreal left = ox + m_fmt.leftMargin();
    qreal first = ox + m_fmt.leftMargin() + m_fmt.textIndent();
    qreal right = ox + tw - m_fmt.rightMargin();
    if (m_drag == LeftIndent)
        left = m_dragX;
    else if (m_drag == FirstLine)
        first = m_dragX;
    else if (m_drag == RightIndent)
        right = m_dragX;
    auto down = [&](qreal x) {
        QPolygonF g;
        g << QPointF(x - 5, base - 7) << QPointF(x + 5, base - 7) << QPointF(x, base - 1);
        p.drawPolygon(g);
    };
    down(left);
    down(right);
    p.drawRect(QRectF(first - 5, base - 10, 10, 2));
}

Ruler::Marker Ruler::markerAt(const QPoint &pt, int *tabIndex) const
{
    const qreal ox = originX();
    const int base = rulerBase();
    const qreal left = ox + m_fmt.leftMargin();
    const qreal first = left + m_fmt.textIndent();
    const qreal right = ox + textWidth() - m_fmt.rightMargin();
    if (pt.y() < stripTop())
        return None;
    if (pt.y() <= base - 8 && qAbs(pt.x() - first) <= 5)
        return FirstLine;
    if (qAbs(pt.x() - left) <= 5 && pt.y() > base - 8)
        return LeftIndent;
    if (qAbs(pt.x() - right) <= 5)
        return RightIndent;
    const QList<QTextOption::Tab> tabs = m_fmt.tabPositions();
    for (int i = 0; i < tabs.size(); ++i)
        if (qAbs(pt.x() - (ox + tabs[i].position)) <= 5 && pt.y() >= base - 11 && pt.y() <= base) {
            if (tabIndex)
                *tabIndex = i;
            return TabStop;
        }
    return None;
}

void Ruler::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || e->pos().y() < stripTop())
        return;
    int tab = -1;
    m_drag = markerAt(e->pos(), &tab);
    m_dragTab = tab;
    m_dragOff = false;
    m_dragX = e->pos().x();
    if (m_drag == None) {
        const qreal pos = e->pos().x() - originX();
        if (pos > 0 && pos < textWidth()) {
            const QTextOption::TabType kind = m_tabType;
            mergeBlock([pos, kind](QTextBlockFormat &f) {
                QList<QTextOption::Tab> tabs = f.tabPositions();
                QTextOption::Tab t(pos, kind);
                if (kind == QTextOption::DelimiterTab)
                    t.delimiter = QLocale().decimalPoint().at(0);
                tabs << t;
                std::sort(tabs.begin(), tabs.end(), [](const auto &a, const auto &b) { return a.position < b.position; });
                f.setTabPositions(tabs);
            });
            int idx = 0;
            const QList<QTextOption::Tab> tabs = m_fmt.tabPositions();
            for (int i = 0; i < tabs.size(); ++i)
                if (qAbs(tabs[i].position - pos) < 0.5)
                    idx = i;
            m_drag = TabStop;
            m_dragTab = idx;
        }
    }
    update();
}

void Ruler::mouseMoveEvent(QMouseEvent *e)
{
    if (m_drag == None) {
        setCursor(markerAt(e->pos(), nullptr) != None ? Qt::SizeHorCursor : Qt::ArrowCursor);
        return;
    }
    const qreal eighth = 9 * pxPerPt();
    const qreal ox = originX();
    m_dragX = ox + qRound((e->pos().x() - ox) / eighth) * eighth;
    m_dragOff = m_drag == TabStop && (e->pos().y() > height() + 12 || e->pos().y() < stripTop() - 16);
    update();
}

void Ruler::mouseReleaseEvent(QMouseEvent *)
{
    const Marker m = m_drag;
    m_drag = None;
    const qreal pos = qMax<qreal>(0, m_dragX - originX());
    switch (m) {
    case LeftIndent: {
        mergeBlock([pos](QTextBlockFormat &f) {
            const qreal firstAbs = f.leftMargin() + f.textIndent();
            f.setLeftMargin(pos);
            f.setTextIndent(firstAbs - pos);
        });
        break;
    }
    case FirstLine:
        mergeBlock([pos](QTextBlockFormat &f) { f.setTextIndent(pos - f.leftMargin()); });
        break;
    case RightIndent: {
        const qreal right = qMax<qreal>(0, textWidth() - pos);
        mergeBlock([right](QTextBlockFormat &f) { f.setRightMargin(right); });
        break;
    }
    case TabStop: {
        const int idx = m_dragTab;
        const bool remove = m_dragOff;
        mergeBlock([idx, remove, pos](QTextBlockFormat &f) {
            QList<QTextOption::Tab> tabs = f.tabPositions();
            if (idx < 0 || idx >= tabs.size())
                return;
            if (remove)
                tabs.removeAt(idx);
            else
                tabs[idx].position = pos;
            std::sort(tabs.begin(), tabs.end(), [](const auto &a, const auto &b) { return a.position < b.position; });
            f.setTabPositions(tabs);
        });
        break;
    }
    default:
        break;
    }
    update();
}

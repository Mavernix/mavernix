#include "Panels.h"
#include "Paper.h"

#include "AquaPaint.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QCoreApplication>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QSlider>
#include <QStackedWidget>
#include <QTextCharFormat>
#include <QVBoxLayout>

#include <cmath>

using namespace Aqua;

static QLabel *smallLabel(const QString &text)
{
    auto *l = new QLabel(text);
    l->setFont(Theme::font(11));
    return l;
}

static QListWidget *column()
{
    auto *l = new QListWidget;
    l->setFont(Theme::font(11));
    l->setUniformItemSizes(true);
    l->setFrameShape(QFrame::StyledPanel);
    l->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    l->setTextElideMode(Qt::ElideRight);
    return l;
}

FontsPanel *FontsPanel::instance()
{
    static FontsPanel *p = new FontsPanel;
    return p;
}

FontsPanel::FontsPanel()
    : Panel(nullptr, true)
{
    setTitle(tr("Fonts"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 6, 8, 8);
    v->setSpacing(6);
    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(2);
    grid->addWidget(smallLabel(tr("Collection")), 0, 0);
    grid->addWidget(smallLabel(tr("Family")), 0, 1);
    grid->addWidget(smallLabel(tr("Typeface")), 0, 2);
    grid->addWidget(smallLabel(tr("Size")), 0, 3);
    m_collections = column();
    m_families = column();
    m_faces = column();
    m_sizes = column();
    m_sizeField = new QLineEdit;
    m_sizeField->setFont(Theme::font(11));
    auto *sizeCol = new QVBoxLayout;
    sizeCol->setSpacing(4);
    sizeCol->addWidget(m_sizeField);
    sizeCol->addWidget(m_sizes, 1);
    grid->addWidget(m_collections, 1, 0);
    grid->addWidget(m_families, 1, 1);
    grid->addWidget(m_faces, 1, 2);
    grid->addLayout(sizeCol, 1, 3);
    grid->setColumnStretch(0, 3);
    grid->setColumnStretch(1, 4);
    grid->setColumnStretch(2, 3);
    grid->setColumnStretch(3, 2);
    v->addLayout(grid, 1);
    auto *bottom = new QHBoxLayout;
    bottom->addStretch();
    m_search = new SearchField;
    m_search->setPlaceholder(tr("Search"));
    m_search->setFixedWidth(150);
    bottom->addWidget(m_search);
    v->addLayout(bottom);
    setCentralWidget(body);

    m_collections->addItems({tr("All Fonts"), tr("Handwriting"), tr("Fixed Width")});
    for (int s : {9, 10, 11, 12, 13, 14, 16, 18, 24, 36, 48, 64, 72, 96, 144})
        m_sizes->addItem(QString::number(s));
    m_collections->setCurrentRow(0);
    connect(m_collections, &QListWidget::currentRowChanged, this, [this] { fillFamilies(); });
    connect(m_search, &SearchField::textChanged, this, [this] { fillFamilies(); });
    connect(m_families, &QListWidget::currentRowChanged, this, [this] {
        fillFaces();
        apply();
    });
    connect(m_faces, &QListWidget::currentRowChanged, this, [this] { apply(); });
    connect(m_sizes, &QListWidget::currentRowChanged, this, [this](int row) {
        if (row >= 0 && !m_syncing) {
            m_sizeField->setText(m_sizes->item(row)->text());
            if (Paper *p = Paper::active())
                p->setPointSize(m_sizes->item(row)->text().toDouble());
        }
    });
    connect(m_sizeField, &QLineEdit::returnPressed, this, [this] {
        const double px = m_sizeField->text().toDouble();
        if (px >= 4 && px <= 288)
            if (Paper *p = Paper::active())
                p->setPointSize(px);
    });
    fillFamilies();
    resize(460, 300);
}

void FontsPanel::fillFamilies()
{
    const QString cur = m_families->currentItem() ? m_families->currentItem()->text() : QString();
    m_syncing = true;
    m_families->clear();
    const int coll = m_collections->currentRow();
    static const QStringList hands = {QStringLiteral("marker"), QStringLiteral("felt"), QStringLiteral("note"), QStringLiteral("chalk"),
                                      QStringLiteral("comic"), QStringLiteral("hand"), QStringLiteral("kalam"), QStringLiteral("script"),
                                      QStringLiteral("brush"), QStringLiteral("daughter"), QStringLiteral("caveat"), QStringLiteral("indie")};
    for (const QString &f : QFontDatabase::families()) {
        if (QFontDatabase::isPrivateFamily(f))
            continue;
        if (!m_search->text().isEmpty() && !f.contains(m_search->text(), Qt::CaseInsensitive))
            continue;
        if (coll == 2 && !QFontDatabase::isFixedPitch(f))
            continue;
        if (coll == 1 && std::none_of(hands.begin(), hands.end(), [&](const QString &h) { return f.contains(h, Qt::CaseInsensitive); }))
            continue;
        m_families->addItem(f);
    }
    const auto found = m_families->findItems(cur, Qt::MatchExactly);
    if (!found.isEmpty())
        m_families->setCurrentItem(found.first());
    m_syncing = false;
}

void FontsPanel::fillFaces()
{
    m_syncing = true;
    m_faces->clear();
    if (QListWidgetItem *it = m_families->currentItem())
        m_faces->addItems(QFontDatabase::styles(it->text()));
    if (m_faces->count())
        m_faces->setCurrentRow(0);
    m_syncing = false;
}

void FontsPanel::apply()
{
    if (m_syncing)
        return;
    Paper *p = Paper::active();
    QListWidgetItem *fam = m_families->currentItem();
    if (!p || !fam)
        return;
    p->setFamily(fam->text(), m_faces->currentItem() ? m_faces->currentItem()->text() : QString());
}

void FontsPanel::sync()
{
    Paper *p = Paper::active();
    if (!p)
        return;
    m_syncing = true;
    const QFont f = p->currentCharFormat().font();
    const QString fam = f.families().value(0, f.family());
    m_search->edit()->clear();
    m_collections->setCurrentRow(0);
    fillFamilies();
    m_syncing = true;
    const auto found = m_families->findItems(fam, Qt::MatchExactly);
    if (!found.isEmpty()) {
        m_families->setCurrentItem(found.first());
        m_families->scrollToItem(found.first(), QAbstractItemView::PositionAtCenter);
        m_faces->clear();
        m_faces->addItems(QFontDatabase::styles(fam));
        const QString style = QFontDatabase::styleString(f);
        int row = 0;
        for (const QString &s : {style, QStringLiteral("Regular"), QStringLiteral("Normal"), QStringLiteral("Book"), QStringLiteral("Roman")}) {
            const auto fs = m_faces->findItems(s, Qt::MatchExactly);
            if (!fs.isEmpty()) {
                row = m_faces->row(fs.first());
                break;
            }
        }
        m_faces->setCurrentRow(row);
    }
    const int px = f.pixelSize() > 0 ? f.pixelSize() : qRound(f.pointSizeF());
    m_sizeField->setText(QString::number(px));
    const auto sz = m_sizes->findItems(QString::number(px), Qt::MatchExactly);
    m_sizes->setCurrentRow(sz.isEmpty() ? -1 : m_sizes->row(sz.first()));
    m_syncing = false;
}

struct Crayon {
    const char *name;
    QRgb rgb;
};

static const Crayon crayons[48] = {
    {QT_TRANSLATE_NOOP("Crayon", "Cantaloupe"), 0xFFCC66}, {QT_TRANSLATE_NOOP("Crayon", "Honeydew"), 0xCCFF66},
    {QT_TRANSLATE_NOOP("Crayon", "Spindrift"), 0x66FFCC},  {QT_TRANSLATE_NOOP("Crayon", "Sky"), 0x66CCFF},
    {QT_TRANSLATE_NOOP("Crayon", "Lavender"), 0xCC66FF},   {QT_TRANSLATE_NOOP("Crayon", "Carnation"), 0xFF6FCF},
    {QT_TRANSLATE_NOOP("Crayon", "Licorice"), 0x000000},   {QT_TRANSLATE_NOOP("Crayon", "Snow"), 0xFFFFFF},
    {QT_TRANSLATE_NOOP("Crayon", "Salmon"), 0xFF6666},     {QT_TRANSLATE_NOOP("Crayon", "Banana"), 0xFFFF66},
    {QT_TRANSLATE_NOOP("Crayon", "Flora"), 0x66FF66},      {QT_TRANSLATE_NOOP("Crayon", "Ice"), 0x66FFFF},
    {QT_TRANSLATE_NOOP("Crayon", "Orchid"), 0x6666FF},     {QT_TRANSLATE_NOOP("Crayon", "Bubblegum"), 0xFF66FF},
    {QT_TRANSLATE_NOOP("Crayon", "Lead"), 0x191919},       {QT_TRANSLATE_NOOP("Crayon", "Mercury"), 0xE6E6E6},
    {QT_TRANSLATE_NOOP("Crayon", "Tangerine"), 0xFF8000},  {QT_TRANSLATE_NOOP("Crayon", "Lime"), 0x80FF00},
    {QT_TRANSLATE_NOOP("Crayon", "Sea Foam"), 0x00FF80},   {QT_TRANSLATE_NOOP("Crayon", "Aqua"), 0x0080FF},
    {QT_TRANSLATE_NOOP("Crayon", "Grape"), 0x8000FF},      {QT_TRANSLATE_NOOP("Crayon", "Strawberry"), 0xFF0080},
    {QT_TRANSLATE_NOOP("Crayon", "Tungsten"), 0x333333},   {QT_TRANSLATE_NOOP("Crayon", "Silver"), 0xCCCCCC},
    {QT_TRANSLATE_NOOP("Crayon", "Maraschino"), 0xFF0000}, {QT_TRANSLATE_NOOP("Crayon", "Lemon"), 0xFFFF00},
    {QT_TRANSLATE_NOOP("Crayon", "Spring"), 0x00FF00},     {QT_TRANSLATE_NOOP("Crayon", "Turquoise"), 0x00FFFF},
    {QT_TRANSLATE_NOOP("Crayon", "Blueberry"), 0x0000FF},  {QT_TRANSLATE_NOOP("Crayon", "Magenta"), 0xFF00FF},
    {QT_TRANSLATE_NOOP("Crayon", "Iron"), 0x4C4C4C},       {QT_TRANSLATE_NOOP("Crayon", "Magnesium"), 0xB3B3B3},
    {QT_TRANSLATE_NOOP("Crayon", "Mocha"), 0x804000},      {QT_TRANSLATE_NOOP("Crayon", "Fern"), 0x408000},
    {QT_TRANSLATE_NOOP("Crayon", "Moss"), 0x008040},       {QT_TRANSLATE_NOOP("Crayon", "Ocean"), 0x004080},
    {QT_TRANSLATE_NOOP("Crayon", "Eggplant"), 0x400080},   {QT_TRANSLATE_NOOP("Crayon", "Maroon"), 0x800040},
    {QT_TRANSLATE_NOOP("Crayon", "Steel"), 0x666666},      {QT_TRANSLATE_NOOP("Crayon", "Aluminum"), 0x999999},
    {QT_TRANSLATE_NOOP("Crayon", "Cayenne"), 0x800000},    {QT_TRANSLATE_NOOP("Crayon", "Asparagus"), 0x808000},
    {QT_TRANSLATE_NOOP("Crayon", "Clover"), 0x008000},     {QT_TRANSLATE_NOOP("Crayon", "Teal"), 0x008080},
    {QT_TRANSLATE_NOOP("Crayon", "Midnight"), 0x000080},   {QT_TRANSLATE_NOOP("Crayon", "Plum"), 0x800080},
    {QT_TRANSLATE_NOOP("Crayon", "Tin"), 0x7F7F7F},        {QT_TRANSLATE_NOOP("Crayon", "Nickel"), 0x808080},
};

CrayonBox::CrayonBox(QWidget *parent)
    : QWidget(parent)
{
    setMouseTracking(true);
}

QRectF CrayonBox::crayonRect(int i) const
{
    const int row = i / 8, col = i % 8;
    const qreal w = 20, gap = 9;
    const qreal total = 8 * w + 7 * gap + w / 2;
    const qreal x0 = (width() - total) / 2 + (row % 2 ? w / 2 + 2 : 0);
    const qreal y = 8 + row * 26;
    return QRectF(x0 + col * (w + gap), y, w, 60);
}

int CrayonBox::crayonAt(const QPointF &p) const
{
    for (int i = 47; i >= 0; --i)
        if (crayonRect(i).contains(p))
            return i;
    return -1;
}

void CrayonBox::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool dark = Theme::dark();
    p.fillRect(rect(), dark ? QColor(48, 48, 50) : QColor(Qt::white));
    for (int i = 0; i < 48; ++i) {
        QRectF r = crayonRect(i);
        if (i == m_selected)
            r.translate(0, -6);
        const QColor c = QColor::fromRgb(crayons[i].rgb);
        const QColor edge = c.lightness() > 200 ? QColor(150, 150, 150) : c.darker(150);
        QPainterPath tip;
        tip.moveTo(r.left() + 3, r.top() + 16);
        tip.lineTo(r.left() + r.width() * 0.42, r.top() + 2);
        tip.quadTo(r.center().x(), r.top(), r.left() + r.width() * 0.58, r.top() + 2);
        tip.lineTo(r.right() - 3, r.top() + 16);
        tip.closeSubpath();
        QLinearGradient tg(r.left(), 0, r.right(), 0);
        tg.setColorAt(0, c.lighter(115));
        tg.setColorAt(0.45, c.lighter(135));
        tg.setColorAt(1, c.darker(125));
        p.setPen(QPen(edge, 0.7));
        p.setBrush(tg);
        p.drawPath(tip);
        const QRectF body(r.left(), r.top() + 15, r.width(), r.height() - 15);
        QLinearGradient bg(body.left(), 0, body.right(), 0);
        bg.setColorAt(0, c.darker(118));
        bg.setColorAt(0.35, c.lighter(120));
        bg.setColorAt(0.6, c);
        bg.setColorAt(1, c.darker(135));
        p.setBrush(bg);
        p.drawRoundedRect(body, 2, 2);
        const QColor band = c.lightness() < 60 ? QColor(120, 120, 120, 160) : QColor(0, 0, 0, 70);
        p.setPen(Qt::NoPen);
        p.fillRect(QRectF(body.left() + 0.5, body.top() + 5, body.width() - 1, 1.5), band);
        p.fillRect(QRectF(body.left() + 0.5, body.top() + 8, body.width() - 1, 1.5), band);
    }
    const int shown = m_hover >= 0 ? m_hover : m_selected;
    const QRectF label(0, height() - 22, width(), 22);
    p.fillRect(label, dark ? QColor(48, 48, 50) : QColor(Qt::white));
    p.fillRect(QRectF(0, label.top(), width(), 1), dark ? QColor(80, 80, 84) : QColor(200, 200, 200));
    if (shown >= 0) {
        p.setFont(Theme::font(12));
        p.setPen(Theme::c().text);
        p.drawText(label, Qt::AlignCenter, QCoreApplication::translate("Crayon", crayons[shown].name));
    }
}

void CrayonBox::mousePressEvent(QMouseEvent *e)
{
    const int i = crayonAt(e->position());
    if (i < 0)
        return;
    m_selected = i;
    update();
    emit picked(QColor::fromRgb(crayons[i].rgb));
}

void CrayonBox::mouseMoveEvent(QMouseEvent *e)
{
    const int i = crayonAt(e->position());
    if (i != m_hover) {
        m_hover = i;
        update();
    }
}

void CrayonBox::leaveEvent(QEvent *)
{
    m_hover = -1;
    update();
}

void CrayonBox::setColor(const QColor &c)
{
    m_selected = -1;
    for (int i = 0; i < 48; ++i)
        if ((c.rgb() & 0xFFFFFF) == crayons[i].rgb)
            m_selected = i;
    update();
}

ColorWheel::ColorWheel(QWidget *parent)
    : QWidget(parent)
{
}

QRectF ColorWheel::disc() const
{
    const qreal d = qMin(width(), height()) - 12;
    return QRectF((width() - d) / 2, (height() - d) / 2, d, d);
}

void ColorWheel::resizeEvent(QResizeEvent *)
{
    const QRectF r = disc();
    const int d = int(r.width());
    const qreal dpr = devicePixelRatioF();
    const int n = int(d * dpr);
    m_wheel = QImage(n, n, QImage::Format_ARGB32_Premultiplied);
    m_wheel.fill(Qt::transparent);
    const qreal rad = n / 2.0;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const qreal dx = x + 0.5 - rad, dy = y + 0.5 - rad;
            const qreal dist = std::sqrt(dx * dx + dy * dy);
            if (dist > rad)
                continue;
            qreal h = std::atan2(-dy, dx) / (2 * M_PI);
            if (h < 0)
                h += 1;
            QColor c = QColor::fromHsvF(float(h), float(qMin<qreal>(1, dist / rad)), 1);
            const qreal a = qBound<qreal>(0, rad - dist, 1);
            m_wheel.setPixel(x, y, qPremultiply(qRgba(c.red(), c.green(), c.blue(), int(a * 255))));
        }
    m_wheel.setDevicePixelRatio(dpr);
}

void ColorWheel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = disc();
    p.drawImage(r.topLeft(), m_wheel);
    if (m_v < 1) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, int((1 - m_v) * 255)));
        p.drawEllipse(r);
    }
    p.setPen(QPen(QColor(0, 0, 0, 90), 1));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(r.adjusted(0.5, 0.5, -0.5, -0.5));
    const qreal a = m_h * 2 * M_PI;
    const QPointF c = r.center() + QPointF(std::cos(a), -std::sin(a)) * m_s * r.width() / 2;
    p.setPen(QPen(Qt::black, 1.5));
    p.drawEllipse(c, 4, 4);
    p.setPen(QPen(Qt::white, 1));
    p.drawEllipse(c, 5.5, 5.5);
}

void ColorWheel::pick(const QPointF &pt)
{
    const QRectF r = disc();
    const QPointF d = pt - r.center();
    qreal h = std::atan2(-d.y(), d.x()) / (2 * M_PI);
    if (h < 0)
        h += 1;
    m_h = float(h);
    m_s = float(qMin<qreal>(1, std::hypot(d.x(), d.y()) / (r.width() / 2)));
    if (m_v <= 0)
        m_v = 1;
    update();
    emit picked(color());
}

void ColorWheel::mousePressEvent(QMouseEvent *e)
{
    pick(e->position());
}

void ColorWheel::mouseMoveEvent(QMouseEvent *e)
{
    if (e->buttons() & Qt::LeftButton)
        pick(e->position());
}

void ColorWheel::setColor(const QColor &c)
{
    float h, s, v;
    c.toHsv().getHsvF(&h, &s, &v);
    m_h = h < 0 ? 0 : h;
    m_s = s;
    m_v = v;
    update();
}

ColorsPanel *ColorsPanel::instance()
{
    static ColorsPanel *p = new ColorsPanel;
    return p;
}

class Well : public QWidget {
public:
    QColor color = Qt::black;
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF r = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        Paint::vgradient(p, r, Theme::c().ctrlTop, Theme::c().ctrlBottom);
        p.setPen(QPen(Theme::c().ctrlBorderBottom, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r);
        p.fillRect(r.adjusted(4, 4, -4, -4), color);
        p.setPen(QPen(QColor(0, 0, 0, 80), 1));
        p.drawRect(r.adjusted(4, 4, -4, -4));
    }
};

ColorsPanel::ColorsPanel()
    : Panel(nullptr, true)
{
    setTitle(tr("Colors"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);
    m_modes = new Segmented(Segmented::SelectOne, Segmented::Rounded);
    m_modes->addSegment(
        [](QPainter &p, const QRectF &r, const QColor &) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            const QRectF d(r.center().x() - 8, r.center().y() - 8, 16, 16);
            QConicalGradient g(d.center(), 0);
            for (int i = 0; i <= 6; ++i)
                g.setColorAt(i / 6.0, QColor::fromHsvF(float(i % 6) / 6.f, 1, 1));
            p.setBrush(g);
            p.setPen(QPen(QColor(0, 0, 0, 90), 0.8));
            p.drawEllipse(d);
            QRadialGradient w(d.center(), 8);
            w.setColorAt(0, Qt::white);
            w.setColorAt(1, QColor(255, 255, 255, 0));
            p.setBrush(w);
            p.setPen(Qt::NoPen);
            p.drawEllipse(d);
            p.restore();
        },
        40);
    m_modes->addSegment(
        [](QPainter &p, const QRectF &r, const QColor &) {
            p.save();
            p.setRenderHint(QPainter::Antialiasing);
            const QColor cs[3] = {QColor(220, 40, 40), QColor(40, 150, 40), QColor(40, 80, 220)};
            for (int i = 0; i < 3; ++i) {
                const qreal x = r.center().x() - 7 + i * 5;
                QPainterPath s;
                s.moveTo(x, r.center().y() - 3);
                s.lineTo(x + 2, r.center().y() - 9);
                s.lineTo(x + 4, r.center().y() - 3);
                s.lineTo(x + 4, r.center().y() + 9);
                s.lineTo(x, r.center().y() + 9);
                s.closeSubpath();
                p.setPen(QPen(cs[i].darker(150), 0.6));
                p.setBrush(cs[i]);
                p.drawPath(s);
            }
            p.restore();
        },
        40);
    m_modes->setSegmentToolTip(0, tr("Color Wheel"));
    m_modes->setSegmentToolTip(1, tr("Crayons"));
    auto *modeRow = new QHBoxLayout;
    modeRow->addStretch();
    modeRow->addWidget(m_modes);
    modeRow->addStretch();
    v->addLayout(modeRow);

    auto *well = new Well;
    well->setFixedHeight(26);
    m_well = well;
    v->addWidget(m_well);

    m_pages = new QStackedWidget;
    auto *wheelPage = new QWidget;
    auto *wl = new QVBoxLayout(wheelPage);
    wl->setContentsMargins(0, 0, 0, 0);
    m_wheel = new ColorWheel;
    wl->addWidget(m_wheel, 1);
    m_bright = new QSlider(Qt::Horizontal);
    m_bright->setRange(0, 100);
    wl->addWidget(m_bright);
    m_crayons = new CrayonBox;
    m_pages->addWidget(wheelPage);
    m_pages->addWidget(m_crayons);
    v->addWidget(m_pages, 1);
    setCentralWidget(body);

    const int mode = QSettings().value(QStringLiteral("ColorsMode"), 1).toInt();
    m_modes->setSelected(mode);
    m_pages->setCurrentIndex(mode);
    connect(m_modes, &Segmented::clicked, this, [this](int s) {
        m_pages->setCurrentIndex(s);
        QSettings().setValue(QStringLiteral("ColorsMode"), s);
    });
    connect(m_wheel, &ColorWheel::picked, this, [this](const QColor &c) { choose(c, true); });
    connect(m_crayons, &CrayonBox::picked, this, [this](const QColor &c) { choose(c, true); });
    connect(m_bright, &QSlider::valueChanged, this, [this](int val) {
        float h, s, vv;
        m_color.toHsv().getHsvF(&h, &s, &vv);
        if (qAbs(vv * 100 - val) >= 1)
            choose(QColor::fromHsvF(h < 0 ? 0 : h, s, val / 100.f), true);
    });
    resize(286, 360);
}

void ColorsPanel::choose(const QColor &c, bool apply)
{
    m_color = c;
    static_cast<Well *>(m_well)->color = c;
    m_well->update();
    m_wheel->setColor(c);
    m_crayons->setColor(c);
    const QSignalBlocker block(m_bright);
    m_bright->setValue(qRound(c.toHsv().valueF() * 100));
    if (apply)
        if (Paper *p = Paper::active())
            p->setTextColor(c);
}

void ColorsPanel::setColor(const QColor &c)
{
    choose(c, false);
}

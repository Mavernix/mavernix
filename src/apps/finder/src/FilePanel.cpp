#include "FilePanel.h"
#include "Alert.h"

#include "Chrome.h"
#include "FileUtil.h"
#include "Glyphs.h"
#include "Models.h"
#include "Sidebar.h"
#include "SmartFolders.h"
#include "Theme.h"
#include "Views.h"
#ifdef HAVE_WAYLAND_APPMENU
#include "DBusMenuExporter.h"
#include "WaylandAppMenu.h"
#endif

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QCompleter>
#include <QElapsedTimer>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIdentityProxyModel>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QActionGroup>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QResizeEvent>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QWindow>

#include <memory>

bool PanelFilter::isAll() const
{
    if (globs.isEmpty() && mimes.isEmpty())
        return true;
    return globs.contains(QStringLiteral("*")) || mimes.contains(QStringLiteral("application/octet-stream"))
           || mimes.contains(QStringLiteral("*/*"));
}

bool PanelFilter::matches(const QString &fileName) const
{
    if (isAll())
        return true;
    for (const QString &g : globs) {
        const QRegularExpression re(QRegularExpression::wildcardToRegularExpression(g), QRegularExpression::CaseInsensitiveOption);
        if (re.match(fileName).hasMatch())
            return true;
    }
    if (!mimes.isEmpty()) {
        static QMimeDatabase db;
        const QMimeType t = db.mimeTypeForFile(fileName, QMimeDatabase::MatchExtension);
        for (const QString &m : mimes) {
            if (m.endsWith(QLatin1String("/*")) ? t.name().startsWith(m.left(m.size() - 1)) : t.inherits(m))
                return true;
        }
    }
    return false;
}

class PanelProxy : public QIdentityProxyModel {
public:
    using QIdentityProxyModel::QIdentityProxyModel;
    std::function<bool(const QString &, bool)> allow;

    Qt::ItemFlags flags(const QModelIndex &index) const override
    {
        Qt::ItemFlags f = QIdentityProxyModel::flags(index);
        if (index.isValid() && !allowedAt(index))
            f &= ~(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsEditable);
        return f & ~Qt::ItemIsEditable;
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role == Roles::Hidden && index.isValid() && !allowedAt(index))
            return true;
        return QIdentityProxyModel::data(index, role);
    }
    void refresh()
    {
        emit layoutAboutToBeChanged();
        emit layoutChanged();
    }

private:
    bool allowedAt(const QModelIndex &index) const
    {
        if (!allow)
            return true;
        const QModelIndex first = index.sibling(index.row(), 0);
        return allow(QIdentityProxyModel::data(first, Roles::Path).toString(),
                     QIdentityProxyModel::data(first, Roles::IsDir).toBool());
    }
};

static QColor grey(int v, int a = 255)
{
    return QColor(v, v, v, a);
}

AquaButton::AquaButton(const QString &text, QWidget *parent)
    : QPushButton(text, parent)
{
    setFont(Theme::font(13));
    setAutoDefault(false);
    setCursor(Qt::ArrowCursor);
}

QSize AquaButton::sizeHint() const
{
    const int w = QFontMetrics(Theme::font(13)).horizontalAdvance(text().remove(QLatin1Char('&'))) + 30;
    return QSize(qMax(82, w), 24);
}

void AquaButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = Theme::dark();
    const bool down = isDown();
    const bool blue = isDefault() && isEnabled() && window()->isActiveWindow();
    const QRectF r = QRectF(rect()).adjusted(0.5, 1.5, -0.5, -1.5);

    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 22));
    p.drawRoundedRect(r.translated(0, 1), 4, 4);

    QLinearGradient g(r.topLeft(), r.bottomLeft());
    QColor border;
    if (blue) {
        if (dark) {
            g.setColorAt(0, down ? QColor(38, 98, 200) : QColor(70, 140, 238));
            g.setColorAt(1, down ? QColor(24, 76, 172) : QColor(38, 104, 214));
            border = QColor(16, 50, 120);
        } else {
            g.setColorAt(0, down ? QColor(106, 164, 238) : QColor(158, 205, 252));
            g.setColorAt(0.5, down ? QColor(80, 146, 232) : QColor(118, 180, 248));
            g.setColorAt(1, down ? QColor(70, 140, 230) : QColor(96, 166, 246));
            border = QColor(60, 112, 200);
        }
    } else if (dark) {
        g.setColorAt(0, down ? grey(80) : grey(108));
        g.setColorAt(1, down ? grey(66) : grey(86));
        border = QColor(0, 0, 0, 190);
    } else {
        g.setColorAt(0, down ? grey(214) : grey(255));
        g.setColorAt(1, down ? grey(200) : grey(240));
        border = QColor(0, 0, 0, 92);
    }
    p.setBrush(g);
    p.setPen(QPen(border, 1));
    p.drawRoundedRect(r, 4, 4);
    if (!dark || blue) {
        p.setPen(QPen(QColor(255, 255, 255, blue ? 90 : 160), 1));
        p.drawLine(QPointF(r.left() + 3, r.top() + 1), QPointF(r.right() - 3, r.top() + 1));
    }
    QColor ink = dark ? grey(236) : grey(0);
    if (blue && dark)
        ink = Qt::white;
    if (!isEnabled())
        ink.setAlpha(dark ? 90 : 80);
    p.setPen(ink);
    p.setFont(font());
    p.drawText(rect().adjusted(0, 0, 0, -1), Qt::AlignCenter | Qt::TextShowMnemonic, text());
}

AquaPopup::AquaPopup(QWidget *parent)
    : QAbstractButton(parent)
{
    setFont(Theme::font(13));
    setFocusPolicy(Qt::TabFocus);
    connect(this, &QAbstractButton::pressed, this, &AquaPopup::popup);
}

void AquaPopup::setItems(const QVector<Item> &items, int current)
{
    m_items = items;
    m_current = current;
    updateGeometry();
    update();
}

void AquaPopup::setCurrent(int index)
{
    m_current = index;
    update();
}

QSize AquaPopup::sizeHint() const
{
    int w = 60;
    const QFontMetrics fm(font());
    for (const Item &i : m_items)
        w = qMax(w, fm.horizontalAdvance(i.text) + (i.icon.isNull() ? 0 : 22) + 40);
    return QSize(qMin(w, 260), 24);
}

void AquaPopup::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool dark = Theme::dark();
    const QRectF r = QRectF(rect()).adjusted(0.5, 1.5, -0.5, -1.5);
    p.setPen(Qt::NoPen);
    p.setBrush(dark ? QColor(255, 255, 255, 18) : QColor(0, 0, 0, 22));
    p.drawRoundedRect(r.translated(0, 1), 4, 4);
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    const bool down = isDown();
    if (dark) {
        g.setColorAt(0, down ? grey(80) : grey(108));
        g.setColorAt(1, down ? grey(66) : grey(86));
    } else {
        g.setColorAt(0, down ? grey(214) : grey(255));
        g.setColorAt(1, down ? grey(200) : grey(240));
    }
    p.setBrush(g);
    p.setPen(QPen(dark ? QColor(0, 0, 0, 190) : QColor(0, 0, 0, 92), 1));
    p.drawRoundedRect(r, 4, 4);
    if (hasFocus()) {
        p.setPen(QPen(Theme::c().focusRing, 2.5));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(r.adjusted(-1, -1, 1, 1), 5, 5);
    }

    const QColor ink = isEnabled() ? (dark ? grey(236) : grey(0)) : (dark ? grey(236, 90) : grey(0, 80));
    int x = 8;
    const Item cur = m_items.value(m_current);
    if (!cur.icon.isNull()) {
        cur.icon.paint(&p, QRect(x - 1, (height() - 16) / 2, 16, 16));
        x += 20;
    }
    p.setPen(ink);
    p.setFont(font());
    const QRect textRect(x, 0, width() - x - 22, height() - 1);
    p.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(cur.text, Qt::ElideMiddle, textRect.width()));

    const qreal cx = width() - 12.5, cy = height() / 2.0;
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    p.drawPolygon(QPolygonF({QPointF(cx - 3, cy - 1.5), QPointF(cx + 3, cy - 1.5), QPointF(cx, cy - 5.5)}));
    p.drawPolygon(QPolygonF({QPointF(cx - 3, cy + 1.5), QPointF(cx + 3, cy + 1.5), QPointF(cx, cy + 5.5)}));
}

void AquaPopup::popup()
{
    if (m_items.isEmpty())
        return;
    QMenu menu(this);
    menu.setMinimumWidth(width());
    QVector<QAction *> actions;
    for (int i = 0; i < m_items.size(); ++i) {
        const Item &it = m_items[i];
        if (it.separator) {
            actions << menu.addSeparator();
            continue;
        }
        QAction *a = menu.addAction(it.icon, it.text);
        a->setCheckable(true);
        a->setChecked(i == m_current);
        actions << a;
    }
    menu.ensurePolished();
    QPoint at = mapToGlobal(QPoint(0, 0));
    if (QAction *cur = actions.value(m_current)) {
        menu.setActiveAction(cur);
        at.ry() -= menu.actionGeometry(cur).y();
    }
    setDown(false);
    QAction *chosen = menu.exec(at, actions.value(m_current));
    const int index = actions.indexOf(chosen);
    if (index >= 0) {
        m_current = index;
        update();
        emit activated(index);
    }
}

class DiscloseButton : public QAbstractButton {
public:
    explicit DiscloseButton(QWidget *parent)
        : QAbstractButton(parent)
    {
        setCheckable(true);
        setFixedSize(22, 22);
        setFocusPolicy(Qt::TabFocus);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const bool dark = Theme::dark();
        const QRectF r = QRectF(rect()).adjusted(0.5, 1.5, -0.5, -1.5);
        QLinearGradient g(r.topLeft(), r.bottomLeft());
        g.setColorAt(0, dark ? grey(isDown() ? 80 : 108) : grey(isDown() ? 214 : 255));
        g.setColorAt(1, dark ? grey(isDown() ? 66 : 86) : grey(isDown() ? 200 : 240));
        p.setBrush(g);
        p.setPen(QPen(dark ? QColor(0, 0, 0, 190) : QColor(0, 0, 0, 92), 1));
        p.drawRoundedRect(r, 4, 4);
        const QColor ink = dark ? grey(230) : grey(40);
        p.setPen(Qt::NoPen);
        p.setBrush(ink);
        const qreal cx = width() / 2.0, cy = height() / 2.0;
        if (isChecked())
            p.drawPolygon(QPolygonF({QPointF(cx - 4, cy + 2), QPointF(cx + 4, cy + 2), QPointF(cx, cy - 3)}));
        else
            p.drawPolygon(QPolygonF({QPointF(cx - 4, cy - 2), QPointF(cx + 4, cy - 2), QPointF(cx, cy + 3)}));
    }
};

class PanelHeader : public QWidget {
public:
    explicit PanelHeader(QWidget *parent)
        : QWidget(parent)
    {
        setMouseTracking(true);
    }
    QString title;
    bool unified = false;
    bool rounded = true;
    std::function<void()> closeClicked;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const FinderColors &c = Theme::c();
        const bool active = window()->isActiveWindow();
        const QColor top = active ? c.toolbarTop : c.toolbarTopInactive;
        const QColor fullBottom = active ? c.toolbarBottom : c.toolbarBottomInactive;
        const qreal span = unified ? 1.0 : 22.0 / 55.0;
        const QColor bottom = QColor::fromRgbF(top.redF() + (fullBottom.redF() - top.redF()) * span,
                                               top.greenF() + (fullBottom.greenF() - top.greenF()) * span,
                                               top.blueF() + (fullBottom.blueF() - top.blueF()) * span);
        QLinearGradient g(0, 0, 0, height());
        g.setColorAt(0, top);
        if (unified && c.toolbarMid.isValid())
            g.setColorAt(0.45, c.toolbarMid);
        g.setColorAt(1, bottom);
        QPainterPath path;
        const qreal rad = rounded ? 5 : 0;
        path.moveTo(0, height());
        path.lineTo(0, rad);
        path.quadTo(0, 0, rad, 0);
        path.lineTo(width() - rad, 0);
        path.quadTo(width(), 0, width(), rad);
        path.lineTo(width(), height());
        path.closeSubpath();
        p.fillPath(path, g);
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(c.toolbarHighlight);
        p.drawLine(int(rad), 0, width() - int(rad) - 1, 0);
        p.setPen(active ? c.toolbarLine : c.toolbarLineInactive);
        p.drawLine(0, height() - 1, width(), height() - 1);
        p.setRenderHint(QPainter::Antialiasing, true);

        for (int i = 0; i < 3; ++i)
            Glyph::trafficLight(p, QRectF(8 + i * 20, 4, 12, 12), Glyph::Light(i), active, m_hover && i == 0,
                                m_pressed && i == 0, i != 0);
        p.setFont(Theme::font(13));
        p.setPen(active ? c.titleText : c.titleTextInactive);
        p.drawText(QRect(70, 0, width() - 140, 22), Qt::AlignCenter, p.fontMetrics().elidedText(title, Qt::ElideRight, width() - 140));
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        if (e->button() != Qt::LeftButton)
            return;
        if (closeRect().contains(e->pos())) {
            m_pressed = true;
            update();
            return;
        }
        Theme::startSystemMove(this);
    }
    void mouseReleaseEvent(QMouseEvent *e) override
    {
        if (m_pressed && closeRect().contains(e->pos()) && closeClicked)
            closeClicked();
        m_pressed = false;
        update();
    }
    void mouseMoveEvent(QMouseEvent *e) override
    {
        const bool hover = closeRect().contains(e->pos());
        if (hover != m_hover) {
            m_hover = hover;
            update();
        }
    }
    void leaveEvent(QEvent *) override
    {
        m_hover = false;
        update();
    }

private:
    QRect closeRect() const { return QRect(6, 2, 16, 16); }
    bool m_hover = false;
    bool m_pressed = false;
};

class PanelBody : public QWidget {
public:
    using QWidget::QWidget;
    bool rounded = true;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(Qt::NoPen);
        p.setBrush(Theme::dark() ? QColor(52, 52, 54) : QColor(236, 236, 236));
        p.drawRoundedRect(QRectF(rect()), rounded ? 5 : 0, rounded ? 5 : 0);
    }
};

static QLabel *formLabel(const QString &text, QWidget *parent, int width = 0)
{
    auto *l = new QLabel(text, parent);
    l->setFont(Theme::font(13));
    l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (width)
        l->setFixedWidth(width);
    return l;
}

static QString fieldStyle()
{
    const bool dark = Theme::dark();
    return QStringLiteral("QLineEdit{background:%1;color:%2;border:1px solid %3;border-top-color:%4;padding:1px 3px;"
                          "selection-background-color:%5;selection-color:%2;}"
                          "QLineEdit:focus{border:2px solid %6;padding:0px 2px;}")
        .arg(dark ? QStringLiteral("#2b2b2d") : QStringLiteral("#ffffff"), dark ? QStringLiteral("#ececec") : QStringLiteral("#000000"),
             dark ? QStringLiteral("#1a1a1a") : QStringLiteral("#a6a6a6"), dark ? QStringLiteral("#111111") : QStringLiteral("#8c8c8c"),
             dark ? QStringLiteral("#2f5fa6") : QStringLiteral("#b3d7ff"), Theme::c().focusRing.name());
}

static bool isColourTag(const QString &tag)
{
    for (const FileUtil::TagDef &d : FileUtil::tagDefs())
        if (d.name.compare(tag, Qt::CaseInsensitive) == 0)
            return true;
    return false;
}

TagField::TagField(QWidget *parent)
    : QWidget(parent)
    , m_edit(new QLineEdit(this))
{
    setCursor(Qt::IBeamCursor);
    setFocusProxy(m_edit);
    m_edit->setFrame(false);
    m_edit->setFont(Theme::font(13));
    m_edit->installEventFilter(this);
    auto *model = new QStandardItemModel(this);
    for (const FileUtil::TagDef &t : FileUtil::tagDefs()) {
        QPixmap dot(12, 12);
        dot.fill(Qt::transparent);
        QPainter p(&dot);
        p.setRenderHint(QPainter::Antialiasing, true);
        Glyph::tagDot(p, QPointF(6, 6), 4.5, t.color);
        p.end();
        auto *item = new QStandardItem(QIcon(dot), QApplication::translate("Finder", t.name.toUtf8().constData()));
        item->setData(t.name, Qt::UserRole);
        model->appendRow(item);
    }
    m_completer = new QCompleter(model, this);
    m_completer->setCaseSensitivity(Qt::CaseInsensitive);
    m_completer->setFilterMode(Qt::MatchStartsWith);
    m_completer->setCompletionMode(QCompleter::PopupCompletion);
    m_completer->setWidget(m_edit);
    connect(m_completer, QOverload<const QString &>::of(&QCompleter::activated), this, [this](const QString &text) {
        addTag(text);
        QTimer::singleShot(0, m_edit, &QLineEdit::clear);
    });
    connect(m_edit, &QLineEdit::textEdited, this, [this](const QString &text) {
        m_selected = -1;
        if (text.endsWith(QLatin1Char(','))) {
            addTag(text.chopped(1));
            m_edit->clear();
            return;
        }
        m_completer->setCompletionPrefix(text);
        m_completer->complete();
        update();
    });
    applyTheme();
}

QStringList TagField::tags() const
{
    QStringList out = m_tags;
    const QString typed = m_edit->text().trimmed();
    if (!typed.isEmpty() && !out.contains(typed, Qt::CaseInsensitive))
        out << typed;
    return out;
}

void TagField::setTags(const QStringList &tags)
{
    m_tags.clear();
    for (const QString &t : tags)
        addTag(t);
}

void TagField::addTag(const QString &raw)
{
    QString tag = raw.trimmed();
    tag.remove(QLatin1Char(','));
    if (tag.isEmpty())
        return;
    for (const FileUtil::TagDef &d : FileUtil::tagDefs())
        if (d.name.compare(tag, Qt::CaseInsensitive) == 0 ||
            QApplication::translate("Finder", d.name.toUtf8().constData()).compare(tag, Qt::CaseInsensitive) == 0)
            tag = d.name;
    if (!m_tags.contains(tag, Qt::CaseInsensitive))
        m_tags << tag;
    m_selected = -1;
    layoutTokens();
}

void TagField::applyTheme()
{
    QPalette pal = m_edit->palette();
    pal.setColor(QPalette::Base, Qt::transparent);
    pal.setColor(QPalette::Text, Theme::dark() ? QColor(236, 236, 236) : Qt::black);
    m_edit->setPalette(pal);
    m_edit->setAttribute(Qt::WA_TranslucentBackground);
    m_edit->setStyleSheet(QStringLiteral("QLineEdit{background:transparent;border:none;padding:0;}"));
    update();
}

void TagField::layoutTokens()
{
    m_rects.clear();
    const QFontMetrics fm(Theme::font(11));
    int x = 4;
    for (const QString &t : m_tags) {
        const QString shown = QApplication::translate("Finder", t.toUtf8().constData());
        const int w = qMin(fm.horizontalAdvance(shown) + (isColourTag(t) ? 30 : 18), 130);
        m_rects << QRect(x, 3, w, height() - 6);
        x += w + 3;
    }
    const int left = qMin(x, width() - 48);
    m_edit->setGeometry(left + 1, 2, width() - left - 4, height() - 4);
    update();
}

void TagField::resizeEvent(QResizeEvent *)
{
    layoutTokens();
}

void TagField::showChoices()
{
    m_completer->setCompletionPrefix(m_edit->text());
    m_completer->complete();
}

void TagField::mousePressEvent(QMouseEvent *e)
{
    m_edit->setFocus();
    for (int i = 0; i < m_rects.size(); ++i)
        if (m_rects[i].contains(e->pos())) {
            m_selected = m_selected == i ? -1 : i;
            update();
            return;
        }
    m_selected = -1;
    showChoices();
    update();
}

bool TagField::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit && (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut))
        update();
    if (o != m_edit || e->type() != QEvent::KeyPress)
        return QWidget::eventFilter(o, e);
    auto *k = static_cast<QKeyEvent *>(e);
    if (m_completer->popup()->isVisible())
        return false;
    switch (k->key()) {
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Tab:
        if (!m_edit->text().trimmed().isEmpty()) {
            addTag(m_edit->text());
            m_edit->clear();
            return true;
        }
        return false;
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
        if (m_edit->text().isEmpty() && !m_tags.isEmpty()) {
            if (m_selected >= 0 && m_selected < m_tags.size())
                m_tags.removeAt(m_selected);
            else if (k->key() == Qt::Key_Backspace)
                m_tags.removeLast();
            m_selected = -1;
            layoutTokens();
            return true;
        }
        return false;
    case Qt::Key_Down:
        showChoices();
        return true;
    default:
        return false;
    }
}

void TagField::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const bool dark = Theme::dark();
    const bool focus = m_edit->hasFocus();
    p.fillRect(rect(), dark ? QColor(0x2b, 0x2b, 0x2d) : Qt::white);
    if (focus) {
        p.setPen(QPen(Theme::c().focusRing, 2));
        p.drawRect(QRectF(rect()).adjusted(1, 1, -1, -1));
    } else {
        p.setPen(dark ? QColor(0x1a, 0x1a, 0x1a) : QColor(0xa6, 0xa6, 0xa6));
        p.drawRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        p.setPen(dark ? QColor(0x11, 0x11, 0x11) : QColor(0x8c, 0x8c, 0x8c));
        p.drawLine(QPointF(0.5, 0.5), QPointF(width() - 0.5, 0.5));
    }
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setFont(Theme::font(11));
    for (int i = 0; i < m_rects.size() && i < m_tags.size(); ++i) {
        const QRectF r = QRectF(m_rects[i]).adjusted(0.5, 0.5, -0.5, -0.5);
        if (r.left() > width())
            break;
        const bool sel = i == m_selected;
        p.setPen(QPen(sel ? Theme::c().focusRing.darker(120) : (dark ? QColor(90, 90, 94) : QColor(190, 196, 206)), 1));
        p.setBrush(sel ? Theme::c().focusRing : (dark ? QColor(70, 70, 74) : QColor(226, 232, 242)));
        p.drawRoundedRect(r, r.height() / 2, r.height() / 2);
        const bool colour = isColourTag(m_tags[i]);
        if (colour)
            Glyph::tagDot(p, QPointF(r.left() + 8.5, r.center().y()), 3.8, FileUtil::tagColor(m_tags[i]));
        p.setPen(sel ? Qt::white : (dark ? QColor(230, 230, 230) : QColor(30, 30, 30)));
        const QRectF tr = r.adjusted(colour ? 15 : 7, 0, -4, 0);
        p.drawText(tr, Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(QApplication::translate("Finder", m_tags[i].toUtf8().constData()),
                                              Qt::ElideRight, int(tr.width())));
    }
}

QStringList FilePanel::tags() const
{
    return m_tags ? m_tags->tags() : QStringList();
}

void FilePanel::tagWhenSaved(const QString &path, const QStringList &tags, int forMs)
{
    if (tags.isEmpty())
        return;
    auto *timer = new QTimer(qApp);
    auto clock = std::make_shared<QElapsedTimer>();
    clock->start();
    auto apply = [path, tags] {
        if (!QFileInfo::exists(path))
            return;
        QStringList now = FileUtil::tags(path);
        bool missing = false;
        for (const QString &t : tags)
            if (!now.contains(t, Qt::CaseInsensitive)) {
                now << t;
                missing = true;
            }
        if (missing)
            FileUtil::setTags(path, now);
    };
    QObject::connect(timer, &QTimer::timeout, timer, [timer, clock, apply, forMs] {
        apply();
        if (clock->elapsed() > forMs) {
            timer->stop();
            timer->deleteLater();
        }
    });
    timer->start(700);
}

FilePanel::FilePanel(Mode mode, QWidget *parent)
    : QDialog(parent)
    , m_mode(mode)
{
    m_shadowOn = Frame::ownShadow();
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    if (m_shadowOn)
        setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    setWindowTitle(mode == Save ? tr("Save") : tr("Open"));
    setWindowIcon(FileUtil::themeIcon(QStringLiteral("mavernix-finder"), QStringLiteral("system-file-manager")));
    QSettings s;
    m_view = qBound(0, s.value(QStringLiteral("Panel/View"), int(List)).toInt(), 2);
    m_expanded = mode == Open || s.value(QStringLiteral("Panel/Expanded"), true).toBool();
    build();
    connect(&Theme::instance(), &Theme::changed, this, &FilePanel::applyTheme);
    applyTheme();

    const QString last = s.value(QStringLiteral("Panel/LastFolder")).toString();
    go(QFileInfo(last).isDir() ? last : QDir::homePath(), false);
}

FilePanel::~FilePanel()
{
    if (m_job)
        m_job->cancel();
}

void FilePanel::build()
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(m_shadowOn ? Frame::shadowMargins() : QMargins(1, 1, 1, 1));
    auto *body = new PanelBody(this);
    body->rounded = m_shadowOn;
    m_frame = body;
    m_frame->installEventFilter(this);
    root->addWidget(m_frame);
    auto *v = new QVBoxLayout(m_frame);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);

    m_header = new PanelHeader(m_frame);
    m_header->rounded = m_shadowOn;
    m_header->title = windowTitle();
    m_header->unified = m_mode == Open;
    m_header->closeClicked = [this] { reject(); };
    auto *hv = new QVBoxLayout(m_header);
    hv->setContentsMargins(0, 22, 0, 0);
    hv->setSpacing(0);
    v->addWidget(m_header);

    if (m_mode == Save) {
        m_saveRows = new QWidget(m_frame);
        auto *sv = new QVBoxLayout(m_saveRows);
        sv->setContentsMargins(20, 14, 20, 6);
        sv->setSpacing(8);
        auto *nameRow = new QHBoxLayout;
        nameRow->addStretch();
        nameRow->addWidget(formLabel(tr("Save As:"), m_saveRows, 64));
        m_name = new QLineEdit(m_saveRows);
        m_name->setFont(Theme::font(13));
        m_name->setFixedSize(270, 22);
        nameRow->addWidget(m_name);
        m_disclose = new DiscloseButton(m_saveRows);
        m_disclose->setToolTip(tr("Show or hide the folder browser"));
        nameRow->addSpacing(6);
        nameRow->addWidget(m_disclose);
        nameRow->addStretch();
        sv->addLayout(nameRow);
        auto *tagRow = new QHBoxLayout;
        tagRow->addStretch();
        tagRow->addWidget(formLabel(tr("Tags:"), m_saveRows, 64));
        m_tags = new TagField(m_saveRows);
        m_tags->setFixedSize(270, 22);
        tagRow->addWidget(m_tags);
        tagRow->addSpacing(28);
        tagRow->addStretch();
        sv->addLayout(tagRow);
        m_whereRow = new QWidget(m_saveRows);
        auto *wr = new QHBoxLayout(m_whereRow);
        wr->setContentsMargins(0, 0, 0, 0);
        wr->addStretch();
        wr->addWidget(formLabel(tr("Where:"), m_whereRow, 64));
        m_where = new AquaPopup(m_whereRow);
        m_where->setFixedWidth(270);
        wr->addWidget(m_where);
        wr->addSpacing(28);
        wr->addStretch();
        sv->addWidget(m_whereRow);
        v->addWidget(m_saveRows);
        connect(m_name, &QLineEdit::textChanged, this, &FilePanel::updateButtons);
        connect(m_disclose, &QAbstractButton::toggled, this, &FilePanel::setExpanded);
        connect(m_where, &AquaPopup::activated, this, [this](int i) {
            const QString p = m_where->currentData().toString();
            if (p.isEmpty())
                goToFolder();
            else
                go(p);
            Q_UNUSED(i);
        });
    }

    m_toolRow = new QWidget(m_mode == Open ? static_cast<QWidget *>(m_header) : m_frame);
    auto *tr_ = new QHBoxLayout(m_toolRow);
    tr_->setContentsMargins(8, m_mode == Open ? 3 : 6, 8, m_mode == Open ? 6 : 8);
    tr_->setSpacing(8);
    m_nav = new SegButton({Glyph::Back, Glyph::Forward}, 26, m_toolRow);
    m_nav->setToolTips({tr("Back"), tr("Forward")});
    m_viewSeg = new SegButton({Glyph::ViewIcons, Glyph::ViewList, Glyph::ViewColumns}, 28, m_toolRow);
    m_viewSeg->setExclusive(true);
    m_viewSeg->setToolTips({tr("Icons"), tr("List"), tr("Columns")});
    m_pathPopup = new AquaPopup(m_toolRow);
    m_pathPopup->setFixedWidth(200);
    m_search = new SearchField(m_toolRow);
    m_search->setFixedWidth(180);
    tr_->addWidget(m_nav);
    tr_->addWidget(m_viewSeg);
    tr_->addStretch();
    tr_->addWidget(m_pathPopup);
    tr_->addStretch();
    tr_->addWidget(m_search);
    if (m_mode == Open)
        hv->addWidget(m_toolRow);
    else
        v->addWidget(m_toolRow);
    connect(m_nav, &SegButton::clicked, this, [this](int seg) {
        QStringList &from = seg == 0 ? m_back : m_fwd;
        QStringList &to = seg == 0 ? m_fwd : m_back;
        if (from.isEmpty())
            return;
        to.append(m_dir);
        const QString target = from.takeLast();
        go(target, false);
    });
    connect(m_viewSeg, &SegButton::clicked, this, &FilePanel::setView);
    connect(m_pathPopup, &AquaPopup::activated, this, [this](int) {
        const QString p = m_pathPopup->currentData().toString();
        if (p.isEmpty())
            goToFolder();
        else
            go(p);
    });
    connect(m_search, &SearchField::textEdited, this, [this] { m_searchDelay.start(); });
    connect(m_search, &SearchField::cleared, this, [this] { go(m_dir, false); });
    m_searchDelay.setSingleShot(true);
    m_searchDelay.setInterval(300);
    connect(&m_searchDelay, &QTimer::timeout, this, &FilePanel::startSearch);

    m_split = new QSplitter(Qt::Horizontal, m_frame);
    m_split->setHandleWidth(1);
    m_split->setChildrenCollapsible(false);
    m_sidebar = new Sidebar(m_split);
    m_sidebar->setMinimumWidth(120);
    m_stack = new QStackedWidget(m_split);
    m_split->addWidget(m_sidebar);
    m_split->addWidget(m_stack);
    m_split->setStretchFactor(1, 1);
    m_split->setSizes({160, 600});
    v->addWidget(m_split, 1);

    m_model = new FinderModel(this);
    m_model->sort(Col::Name, Qt::AscendingOrder);
    m_results = new ResultsModel(this);
    m_folderProxy = new PanelProxy(this);
    m_folderProxy->setSourceModel(m_model);
    m_resultsProxy = new PanelProxy(this);
    m_resultsProxy->setSourceModel(m_results);
    auto allow = [this](const QString &p, bool dir) { return allowed(p, dir); };
    m_folderProxy->allow = allow;
    m_resultsProxy->allow = allow;

    m_icons = new FinderIconView;
    m_list = new FinderListView;
    m_columns = new FinderColumnView;
    m_stack->addWidget(m_icons);
    m_stack->addWidget(m_list);
    m_stack->addWidget(m_columns);
    m_icons->setModel(m_folderProxy);
    m_list->setModel(m_folderProxy);
    m_columns->setModel(m_folderProxy);
    m_list->applyColumnLayout();
    m_list->header()->setSortIndicator(Col::Name, Qt::AscendingOrder);
    m_icons->setIconPixels(qBound(32, QSettings().value(QStringLiteral("View/IconSize"), 64).toInt(), 128));
    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_icons), static_cast<QAbstractItemView *>(m_list),
                                    static_cast<QAbstractItemView *>(m_columns)}) {
        view->setDragEnabled(false);
        view->setEditTriggers(QAbstractItemView::NoEditTriggers);
        view->installEventFilter(this);
        connect(view, &QAbstractItemView::doubleClicked, this, &FilePanel::activate);
    }
    connect(m_list, &FinderListView::sortRequested, this, &FilePanel::sortBy);
    QTimer::singleShot(0, this, &FilePanel::buildMenus);
    for (QAbstractItemView *view : {static_cast<QAbstractItemView *>(m_icons), static_cast<QAbstractItemView *>(m_list)}) {
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint &pos) { showViewMenu(view, pos); });
    }
    connect(m_columns, &FinderColumnView::columnCreated, this, [this](QAbstractItemView *col) {
        col->installEventFilter(this);
        col->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(col, &QWidget::customContextMenuRequested, this, [this, col](const QPoint &pos) { showViewMenu(col, pos); });
        col->setEditTriggers(QAbstractItemView::NoEditTriggers);
        connect(col, &QAbstractItemView::doubleClicked, this, &FilePanel::activate);
    });
    watchSelection(m_icons);
    watchSelection(m_list);
    connect(m_columns->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &cur) { followColumns(cur); });
    watchSelection(m_columns);
    connect(m_model->fs(), &QFileSystemModel::directoryLoaded, this, [this] {
        updateButtons();
        fitColumns();
    });
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    connect(m_sidebar, &Sidebar::placeActivated, this, [this](const QString &p) {
        if (p == QLatin1String(Sidebar::RecentsToken)) {
            showResults(recentFiles());
            m_pathPopup->setItems({{FileUtil::themeIcon(QStringLiteral("document-open-recent"), QStringLiteral("folder")),
                                    (Theme::mojave() ? tr("Recents") : tr("All My Files")), QVariant()}},
                                  0);
        } else if (SmartQuery::isSmartFolder(p)) {
            if (m_job)
                m_job->cancel();
            showResults({});
            m_sidebar->selectPath(p);
            const SmartQuery q = SmartQuery::load(p);
            m_pathPopup->setItems({{FileUtil::themeIcon(QStringLiteral("folder-saved-search"), QStringLiteral("folder")), q.name,
                                    QVariant()}},
                                  0);
            auto *job = new SearchJob(q.searchRoot(), q.matcher(), false);
            m_job = job;
            connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
                if (m_job == job)
                    m_results->append(paths);
            });
            connect(job, &QThread::finished, job, &QObject::deleteLater);
            job->start();
        } else {
            go(p);
        }
    });
    connect(m_sidebar, &Sidebar::tagActivated, this, [this](const QString &t) {
        if (m_job)
            m_job->cancel();
        showResults({});
        m_sidebar->selectTag(t);
        auto *job = new SearchJob(QDir::homePath(), t, SearchJob::ByTag, false, this);
        m_job = job;
        connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
            if (m_job == job)
                m_results->append(paths);
        });
        connect(job, &QThread::finished, job, &QObject::deleteLater);
        job->start();
    });

    auto *bottom = new QWidget(m_frame);
    auto *bv = new QVBoxLayout(bottom);
    bv->setContentsMargins(20, 10, 20, 14);
    bv->setSpacing(10);
    m_accessory = new QWidget(bottom);
    m_accessoryLayout = new QHBoxLayout(m_accessory);
    m_accessoryLayout->setContentsMargins(0, 0, 0, 0);
    m_accessoryLayout->setSpacing(8);
    m_accessoryLayout->addStretch();
    m_filterLabel = formLabel(m_mode == Save ? tr("Format:") : tr("Show:"), m_accessory);
    m_filterPopup = new AquaPopup(m_accessory);
    m_filterPopup->setMinimumWidth(200);
    m_accessoryLayout->addWidget(m_filterLabel);
    m_accessoryLayout->addWidget(m_filterPopup);
    m_accessoryLayout->addStretch();
    m_accessory->hide();
    bv->addWidget(m_accessory);
    connect(m_filterPopup, &AquaPopup::activated, this, &FilePanel::filterChanged);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(12);
    m_newFolder = new AquaButton(tr("New Folder"), bottom);
    m_cancel = new AquaButton(tr("Cancel"), bottom);
    m_accept = new AquaButton(m_mode == Save ? tr("Save") : tr("Open"), bottom);
    m_accept->setDefault(true);
    buttons->addWidget(m_newFolder);
    buttons->addStretch();
    buttons->addWidget(m_cancel);
    buttons->addWidget(m_accept);
    bv->addLayout(buttons);
    v->addWidget(bottom);
    connect(m_newFolder, &QPushButton::clicked, this, &FilePanel::newFolder);
    connect(m_cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_accept, &QPushButton::clicked, this, &FilePanel::choose);
    m_newFolder->setVisible(m_mode == Save);

    setView(m_view);
    QSettings s;
    const QSize frameSize = s.value(m_mode == Save ? QStringLiteral("Panel/SaveSize") : QStringLiteral("Panel/OpenSize"),
                                    QSize(780, 470)).toSize();
    resize(frameSize.grownBy(root->contentsMargins()));
    m_expandedSize = frameSize;
    if (m_disclose) {
        QSignalBlocker b(m_disclose);
        m_disclose->setChecked(m_expanded);
    }
    if (!m_expanded)
        setExpanded(false);
    else if (m_whereRow)
        m_whereRow->hide();
}

void FilePanel::applyTheme()
{
    FileUtil::clearCaches();
    m_shadow = QImage();
    m_list->applyTheme();
    m_icons->applyTheme();
    m_columns->applyTheme();
    m_sidebar->applyTheme();
    m_split->setStyleSheet(QStringLiteral("QSplitter::handle{background:%1;}").arg(Theme::c().sidebarBorder.name()));
    if (m_name)
        m_name->setStyleSheet(fieldStyle());
    if (m_tags)
        m_tags->applyTheme();
    QPalette pal = m_frame->palette();
    pal.setColor(QPalette::WindowText, Theme::dark() ? QColor(230, 230, 230) : Qt::black);
    m_frame->setPalette(pal);
    update();
    for (QWidget *w : findChildren<QWidget *>())
        w->update();
}

void FilePanel::setTitle(const QString &title)
{
    if (title.isEmpty())
        return;
    setWindowTitle(title);
    m_header->title = title;
    m_header->update();
}

void FilePanel::setAcceptLabel(const QString &label)
{
    if (label.isEmpty())
        return;
    QString l = label;
    l.replace(QLatin1String("__"), QLatin1String("\x01")).replace(QLatin1Char('_'), QLatin1Char('&')).replace(QLatin1Char('\x01'), QLatin1Char('_'));
    m_accept->setText(l);
    m_accept->updateGeometry();
}

void FilePanel::setMultiple(bool on)
{
    m_multiple = on;
    const auto mode = on ? QAbstractItemView::ExtendedSelection : QAbstractItemView::SingleSelection;
    m_icons->setSelectionMode(mode);
    m_list->setSelectionMode(mode);
    m_columns->setSelectionMode(mode);
}

void FilePanel::setDirectoryMode(bool on)
{
    m_directory = on;
    m_newFolder->setVisible(on || m_mode == Save);
    if (on && m_mode == Open && m_accept->text() == tr("Open"))
        m_accept->setText(tr("Choose"));
    m_folderProxy->refresh();
    updateButtons();
}

void FilePanel::setFilters(const QVector<PanelFilter> &filters, int current)
{
    m_filters = filters;
    QVector<AquaPopup::Item> items;
    for (const PanelFilter &f : filters)
        items.append({QIcon(), f.name, QVariant()});
    m_filterPopup->setItems(items, filters.isEmpty() ? -1 : qBound(0, current, filters.size() - 1));
    m_filterLabel->setVisible(!filters.isEmpty());
    m_filterPopup->setVisible(!filters.isEmpty());
    m_accessory->setVisible(filters.size() > 1 || !m_choices.isEmpty());
    m_folderProxy->refresh();
    m_resultsProxy->refresh();
    updateButtons();
}

void FilePanel::setChoices(const QVector<PanelChoice> &choices)
{
    qDeleteAll(m_choiceWidgets);
    m_choiceWidgets.clear();
    m_choices = choices;
    int at = m_accessoryLayout->count() - 1;
    for (int i = 0; i < m_choices.size(); ++i) {
        const PanelChoice &c = m_choices[i];
        if (c.options.isEmpty()) {
            auto *box = new QCheckBox(c.label, m_accessory);
            box->setFont(Theme::font(13));
            box->setChecked(c.value == QLatin1String("true"));
            connect(box, &QCheckBox::toggled, this, [this, i](bool on) { m_choices[i].value = on ? QStringLiteral("true") : QStringLiteral("false"); });
            m_accessoryLayout->insertWidget(at++, box);
            m_choiceWidgets << box;
        } else {
            auto *label = formLabel(c.label.endsWith(QLatin1Char(':')) || c.label.isEmpty() ? c.label : c.label + QLatin1Char(':'), m_accessory);
            auto *pop = new AquaPopup(m_accessory);
            QVector<AquaPopup::Item> items;
            int cur = 0;
            for (int k = 0; k < c.options.size(); ++k) {
                items.append({QIcon(), c.options[k].second, c.options[k].first});
                if (c.options[k].first == c.value)
                    cur = k;
            }
            pop->setItems(items, cur);
            m_choices[i].value = c.options.value(cur).first;
            connect(pop, &AquaPopup::activated, this, [this, i, pop](int) { m_choices[i].value = pop->currentData().toString(); });
            m_accessoryLayout->insertSpacing(at++, 12);
            m_accessoryLayout->insertWidget(at++, label);
            m_accessoryLayout->insertWidget(at++, pop);
            m_choiceWidgets << label << pop;
        }
    }
    m_accessory->setVisible(m_filters.size() > 1 || !m_choices.isEmpty());
}

void FilePanel::setFolder(const QString &dir)
{
    if (QFileInfo(dir).isDir())
        go(QFileInfo(dir).absoluteFilePath(), false);
}

void FilePanel::setFileName(const QString &name)
{
    if (!m_name)
        return;
    m_name->setText(name);
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    m_name->setSelection(0, dot > 0 ? dot : name.size());
}

void FilePanel::selectFile(const QString &path)
{
    const QFileInfo fi(path);
    setFolder(fi.absolutePath());
    setFileName(fi.fileName());
}

int FilePanel::currentFilter() const
{
    return m_filterPopup->current();
}

QVector<PanelChoice> FilePanel::choices() const
{
    return m_choices;
}

void FilePanel::fitColumns()
{
    QHeaderView *h = m_list->header();
    if (h->count() != Col::Count)
        return;
    const int w = m_list->viewport()->width();
    const int name = qMax(160, w - 80 - 140 - 120);
    h->resizeSection(Col::Size, 80);
    h->resizeSection(Col::Date, 140);
    h->resizeSection(Col::Name, name);
    h->resizeSection(Col::Kind, qMax(100, w - name - 80 - 140));
}

void FilePanel::watchSelection(QAbstractItemView *view)
{
    connect(view->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this, view] {
        if (view != activeView())
            return;
        const QStringList sel = selectedInView();
        if (m_mode == Save && sel.size() == 1 && QFileInfo(sel.first()).isFile())
            m_name->setText(QFileInfo(sel.first()).fileName());
        updateButtons();
    });
}

bool FilePanel::allowed(const QString &path, bool isDir) const
{
    if (isDir)
        return true;
    if (m_directory)
        return false;
    const int f = m_filterPopup ? m_filterPopup->current() : -1;
    if (f < 0 || f >= m_filters.size())
        return true;
    return m_filters[f].matches(QFileInfo(path).fileName());
}

void FilePanel::filterChanged()
{
    m_folderProxy->refresh();
    m_resultsProxy->refresh();
    const int f = m_filterPopup->current();
    if (m_mode == Save && f >= 0 && f < m_filters.size()) {
        QString ext;
        for (const QString &g : m_filters[f].globs)
            if (g.startsWith(QLatin1String("*.")) && g.indexOf(QLatin1Char('*'), 1) < 0 && !g.contains(QLatin1Char('['))
                && !g.contains(QLatin1Char('?'))) {
                ext = g.mid(2);
                break;
            }
        if (ext.isEmpty() && !m_filters[f].mimes.isEmpty()) {
            QMimeDatabase db;
            ext = db.mimeTypeForName(m_filters[f].mimes.first()).preferredSuffix();
        }
        QString name = m_name->text();
        if (!ext.isEmpty() && !name.isEmpty() && !m_filters[f].matches(name)) {
            const int dot = name.lastIndexOf(QLatin1Char('.'));
            name = (dot > 0 ? name.left(dot) : name) + QLatin1Char('.') + ext;
            setFileName(name);
        }
    }
    updateButtons();
}

void FilePanel::go(const QString &dir, bool record)
{
    if (!QFileInfo(dir).isDir())
        return;
    if (record && !m_dir.isEmpty() && dir != m_dir) {
        m_back.append(m_dir);
        m_fwd.clear();
    }
    m_dir = QFileInfo(dir).absoluteFilePath();
    if (m_job)
        m_job->cancel();
    m_job = nullptr;
    if (!m_search->text().isEmpty()) {
        QSignalBlocker b(m_search);
        m_search->clear();
    }
    m_showingResults = false;
    for (QAbstractItemView *v : {static_cast<QAbstractItemView *>(m_icons), static_cast<QAbstractItemView *>(m_list)}) {
        if (v->model() != m_folderProxy) {
            QItemSelectionModel *old = v->selectionModel();
            v->setModel(m_folderProxy);
            delete old;
            watchSelection(v);
        }
    }
    if (m_list->model() == m_folderProxy) {
        m_list->applyColumnLayout();
        QTimer::singleShot(0, this, &FilePanel::fitColumns);
    }
    m_model->setOpenPath(m_dir);
    const QModelIndex idx = m_folderProxy->mapFromSource(m_model->mapFromSource(m_model->fs()->setRootPath(m_dir)));
    for (QAbstractItemView *v : {static_cast<QAbstractItemView *>(m_icons), static_cast<QAbstractItemView *>(m_list)}) {
        v->selectionModel()->clear();
        v->setRootIndex(idx);
    }
    if (m_view != Columns || m_columns->rootIndex() != idx)
        m_columns->setRootIndex(idx);
    if (m_view == Columns && m_stack->currentWidget() != m_columns)
        m_stack->setCurrentWidget(m_columns);
    m_sidebar->selectPath(m_dir);
    updatePlaces();
    updateButtons();
    QSettings().setValue(QStringLiteral("Panel/LastFolder"), m_dir);
}

void FilePanel::followColumns(const QModelIndex &current)
{
    if (m_view != Columns || !current.isValid())
        return;
    QModelIndex up = current.parent();
    while (up.isValid() && up != m_columns->rootIndex())
        up = up.parent();
    if (up != m_columns->rootIndex() || !m_columns->rootIndex().isValid())
        return;
    const QString path = ViewKit::pathOf(current);
    const QString dir = ViewKit::isDir(current) ? path : QFileInfo(path).absolutePath();
    if (dir.isEmpty() || dir == m_dir)
        return;
    m_dir = dir;
    m_sidebar->selectPath(m_dir);
    updatePlaces();
    updateButtons();
}

void FilePanel::setView(int view)
{
    m_view = qBound(0, view, 2);
    m_viewSeg->setChecked(m_view);
    updateMenuChecks();
    QSettings().setValue(QStringLiteral("Panel/View"), m_view);
    if (m_view == Columns && m_showingResults) {
        m_stack->setCurrentWidget(m_list);
        return;
    }
    QWidget *w = m_view == Icons ? static_cast<QWidget *>(m_icons) : m_view == List ? static_cast<QWidget *>(m_list) : m_columns;
    if (m_view == Columns) {
        const QModelIndex idx = m_folderProxy->mapFromSource(m_model->indexForPath(m_dir));
        m_columns->setRootIndex(idx);
        const QModelIndex first = m_folderProxy->index(0, 0, idx);
        if (first.isValid())
            m_columns->selectionModel()->setCurrentIndex(first, QItemSelectionModel::NoUpdate);
    }
    m_stack->setCurrentWidget(w);
    if (isVisible() && !(m_name && m_name->hasFocus()))
        w->setFocus();
    updateButtons();
}

void FilePanel::showResults(const QStringList &paths)
{
    m_showingResults = true;
    for (QAbstractItemView *v : {static_cast<QAbstractItemView *>(m_icons), static_cast<QAbstractItemView *>(m_list)}) {
        if (v->model() != m_resultsProxy) {
            QItemSelectionModel *old = v->selectionModel();
            v->setModel(m_resultsProxy);
            delete old;
            watchSelection(v);
        }
        v->setRootIndex(QModelIndex());
    }
    m_list->applyColumnLayout();
    {
        QTimer::singleShot(0, this, &FilePanel::fitColumns);
    }
    m_results->clear();
    m_results->append(paths);
    if (m_view == Columns)
        m_stack->setCurrentWidget(m_list);
    updateButtons();
}

void FilePanel::startSearch()
{
    const QString q = m_search->text().trimmed();
    if (q.isEmpty()) {
        go(m_dir, false);
        return;
    }
    if (m_job)
        m_job->cancel();
    showResults({});
    auto *job = new SearchJob(m_dir, q, SearchJob::ByName, m_model->showHidden(), this);
    m_job = job;
    connect(job, &SearchJob::found, this, [this, job](const QStringList &paths) {
        if (m_job == job)
            m_results->append(paths);
    });
    connect(job, &QThread::finished, job, &QObject::deleteLater);
    job->start();
}

void FilePanel::updatePlaces()
{
    QVector<AquaPopup::Item> items;
    QString p = m_dir;
    while (!p.isEmpty()) {
        const QFileInfo fi(p);
        const QString name = p == QLatin1String("/") ? FileUtil::rootDiskName() : FileUtil::displayName(fi);
        items.append({FileUtil::icon(fi), name, p});
        if (p == QLatin1String("/"))
            break;
        p = fi.absolutePath();
    }
    QVector<AquaPopup::Item> places = items;
    places.append({QIcon(), QString(), QVariant(), true});
    const QPair<QStandardPaths::StandardLocation, QString> favs[] = {
        {QStandardPaths::HomeLocation, QString()},
        {QStandardPaths::DesktopLocation, QString()},
        {QStandardPaths::DocumentsLocation, QString()},
        {QStandardPaths::DownloadLocation, QString()},
        {QStandardPaths::PicturesLocation, QString()},
    };
    for (const auto &f : favs) {
        const QString d = QStandardPaths::writableLocation(f.first);
        if (QFileInfo(d).isDir())
            places.append({FileUtil::icon(QFileInfo(d)), FileUtil::displayName(QFileInfo(d)), d});
    }
    places.append({QIcon(), QString(), QVariant(), true});
    places.append({QIcon(), tr("Other…"), QString()});
    m_pathPopup->setItems(places, 0);
    if (m_where)
        m_where->setItems(places, 0);
}

QAbstractItemView *FilePanel::activeView() const
{
    if (m_stack->currentWidget() == m_icons)
        return m_icons;
    if (m_stack->currentWidget() == m_columns)
        return m_columns;
    return m_list;
}

QStringList FilePanel::selectedInView() const
{
    QStringList out;
    QAbstractItemView *v = activeView();
    if (!v->selectionModel())
        return out;
    for (const QModelIndex &i : v->selectionModel()->selectedIndexes()) {
        if (i.column() != 0)
            continue;
        const QString p = ViewKit::pathOf(i);
        if (!p.isEmpty() && !out.contains(p))
            out << p;
    }
    if (v == m_columns && out.isEmpty()) {
        const QModelIndex cur = m_columns->currentIndex();
        if (cur.isValid() && m_columns->selectionModel()->isSelected(cur))
            out << ViewKit::pathOf(cur);
    }
    return out;
}

void FilePanel::updateButtons()
{
    m_nav->setSegmentEnabled(0, !m_back.isEmpty());
    m_nav->setSegmentEnabled(1, !m_fwd.isEmpty());
    bool ok;
    if (m_mode == Save) {
        ok = !m_name->text().trimmed().isEmpty() && !m_showingResults;
    } else if (m_directory) {
        ok = !m_showingResults || !selectedInView().isEmpty();
    } else {
        ok = false;
        for (const QString &p : selectedInView())
            ok = ok || allowed(p, QFileInfo(p).isDir());
    }
    m_accept->setEnabled(ok);
}

void FilePanel::activate(const QModelIndex &index)
{
    if (!index.isValid() || !(index.flags() & Qt::ItemIsEnabled))
        return;
    const QString path = ViewKit::pathOf(index);
    if (QFileInfo(path).isDir()) {
        if (activeView() != m_columns)
            go(path);
        return;
    }
    if (m_mode == Open)
        choose();
    else
        setFileName(QFileInfo(path).fileName());
}

void FilePanel::choose()
{
    if (!m_accept->isEnabled())
        return;
    if (m_mode == Open) {
        QStringList sel = selectedInView();
        if (m_directory) {
            QStringList dirs;
            for (const QString &p : sel)
                if (QFileInfo(p).isDir())
                    dirs << p;
            if (dirs.isEmpty())
                dirs << m_dir;
            m_result = m_multiple ? dirs : QStringList{dirs.first()};
        } else {
            if (sel.size() == 1 && QFileInfo(sel.first()).isDir()) {
                go(sel.first());
                return;
            }
            QStringList files;
            for (const QString &p : sel)
                if (!QFileInfo(p).isDir() && allowed(p, false))
                    files << p;
            if (files.isEmpty())
                return;
            m_result = m_multiple ? files : QStringList{files.first()};
        }
        accept();
        return;
    }

    QString name = m_name->text().trimmed();
    if (name.startsWith(QLatin1Char('~')))
        name = QDir::homePath() + name.mid(1);
    const QString path = QDir::isAbsolutePath(name) ? QDir::cleanPath(name) : QDir(m_dir).filePath(name);
    const QFileInfo fi(path);
    if (fi.isDir()) {
        go(path);
        m_name->clear();
        return;
    }
    if (!QFileInfo(fi.absolutePath()).isDir()) {
        Alerts::warning(this, tr("The folder “%1” doesn’t exist.").arg(fi.absolutePath()));
        return;
    }
    if (!QFileInfo(fi.absolutePath()).isWritable()) {
        Alerts::warning(this, tr("You don’t have permission to save in “%1”.").arg(FileUtil::displayName(QFileInfo(fi.absolutePath()))));
        return;
    }
    if (fi.exists()) {
        FinderAlert box(this);
        box.setStandard(true);
        box.setCaution(true);
        box.setMessage(tr("“%1” already exists. Do you want to replace it?").arg(fi.fileName()));
        box.setInformativeText(tr("A file or folder with the same name already exists in the folder %1. "
                                  "Replacing it will overwrite its current contents.")
                                   .arg(FileUtil::displayName(QFileInfo(fi.absolutePath()))));
        const int cancel = box.addButton(tr("Cancel"));
        const int replace = box.addButton(tr("Replace"));
        box.setCancelButton(cancel);
        if (box.run() != replace)
            return;
    }
    m_result = QStringList{fi.absoluteFilePath()};
    if (!tags().isEmpty())
        tagWhenSaved(m_result.first(), tags());
    accept();
}

void FilePanel::newFolder()
{
    bool ok = false;
    const QString name = Alerts::getText(this, tr("New Folder"), tr("Name of new folder:"), tr("untitled folder"), &ok).trimmed();
    if (!ok || name.isEmpty())
        return;
    const QString path = QDir(m_dir).filePath(name);
    if (QFileInfo::exists(path)) {
        Alerts::warning(this, tr("The name “%1” is already taken.").arg(name));
        return;
    }
    if (!QDir().mkdir(path)) {
        Alerts::warning(this, tr("The folder couldn’t be created here."));
        return;
    }
    go(path);
}

void FilePanel::goToFolder(const QString &start)
{
    bool ok = false;
    QString target = Alerts::getText(this, tr("Go to Folder"), tr("Go to the folder:"), start.isEmpty() ? m_dir : start, &ok).trimmed();
    updatePlaces();
    if (!ok || target.isEmpty())
        return;
    if (target.startsWith(QLatin1Char('~')))
        target = QDir::homePath() + target.mid(1);
    if (QDir::isRelativePath(target))
        target = QDir(m_dir).filePath(target);
    const QFileInfo fi(target);
    if (fi.isDir()) {
        go(fi.absoluteFilePath());
    } else if (fi.exists()) {
        go(fi.absolutePath());
        if (m_mode == Save)
            setFileName(fi.fileName());
    } else {
        Alerts::warning(this, tr("The folder can’t be found."));
    }
}

void FilePanel::setExpanded(bool on)
{
    if (m_mode != Save)
        return;
    const QMargins m = layout()->contentsMargins();
    if (!on && m_expanded)
        m_expandedSize = m_frame->size();
    m_expanded = on;
    QSettings().setValue(QStringLiteral("Panel/Expanded"), on);
    m_toolRow->setVisible(on);
    m_split->setVisible(on);
    m_newFolder->setVisible(on);
    m_whereRow->setVisible(!on);
    if (on) {
        setMinimumSize(0, 0);
        setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        resize(m_expandedSize.grownBy(m));
    } else {
        layout()->activate();
        const int h = m_frame->layout()->sizeHint().height();
        const int w = qMax(520, m_frame->width());
        setFixedSize(QSize(w, h).grownBy(m));
    }
    if (m_name)
        m_name->setFocus();
}

void FilePanel::showEvent(QShowEvent *e)
{
    QDialog::showEvent(e);
    if (!parentWidget()) {
        QScreen *s = QGuiApplication::screenAt(QCursor::pos());
        if (!s)
            s = QGuiApplication::primaryScreen();
        const QRect a = s->availableGeometry();
        move(a.x() + (a.width() - width()) / 2, a.y() + qMax(0, (a.height() - height()) / 3));
    }
    if (m_name) {
        m_name->setFocus();
    } else {
        activeView()->setFocus();
    }
    if (QWindow *w = windowHandle())
        w->installEventFilter(this);
    publishMenus();
    QTimer::singleShot(0, this, &FilePanel::publishMenus);
    QTimer::singleShot(250, this, &FilePanel::publishMenus);
    QTimer::singleShot(1000, this, &FilePanel::publishMenus);
}

void FilePanel::done(int r)
{
    if (m_job)
        m_job->cancel();
    if (m_expanded) {
        QSettings().setValue(m_mode == Save ? QStringLiteral("Panel/SaveSize") : QStringLiteral("Panel/OpenSize"), m_frame->size());
    }
    QDialog::done(r);
}

void FilePanel::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers mods = e->modifiers() & ~Qt::KeypadModifier;
    const int key = e->key();
    if ((mods == (Qt::ControlModifier | Qt::ShiftModifier) && (key == Qt::Key_Period || key == Qt::Key_Greater))
        || (mods == Qt::ControlModifier && key == Qt::Key_H)) {
        toggleHidden();
        return;
    }
    if ((mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_G) || (mods == Qt::ControlModifier && key == Qt::Key_L)) {
        goToFolder();
        return;
    }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_N) {
        newFolder();
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_F) {
        m_search->focusField();
        return;
    }
    if (mods == Qt::ControlModifier && key == Qt::Key_Up) {
        go(QFileInfo(m_dir).absolutePath());
        return;
    }
    if ((mods == Qt::ControlModifier && key == Qt::Key_BracketLeft) || (mods == Qt::AltModifier && key == Qt::Key_Left)) {
        emit m_nav->clicked(0);
        return;
    }
    if ((mods == Qt::ControlModifier && key == Qt::Key_BracketRight) || (mods == Qt::AltModifier && key == Qt::Key_Right)) {
        emit m_nav->clicked(1);
        return;
    }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_D) {
        go(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation));
        return;
    }
    if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && key == Qt::Key_H) {
        go(QDir::homePath());
        return;
    }
    if (mods == Qt::ControlModifier && key >= Qt::Key_1 && key <= Qt::Key_3) {
        setView(key - Qt::Key_1);
        return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
        choose();
        return;
    }
    QDialog::keyPressEvent(e);
}

bool FilePanel::eventFilter(QObject *o, QEvent *e)
{
    if (o == windowHandle() && (e->type() == QEvent::Expose || e->type() == QEvent::PlatformSurface)) {
        QTimer::singleShot(0, this, &FilePanel::publishMenus);
        return false;
    }
    if (o == m_list && e->type() == QEvent::Resize) {
        QHeaderView *h = m_list->header();
        if (h->count() == Col::Count) {
            h->resizeSection(Col::Size, 80);
            h->resizeSection(Col::Date, 140);
            const int w = m_list->viewport()->width();
            const int name = qMax(160, w - 80 - 140 - 120);
            h->resizeSection(Col::Name, name);
            h->resizeSection(Col::Kind, qMax(100, w - name - 80 - 140));
        }
        return false;
    }
    if (o == m_frame) {
        if (e->type() == QEvent::Enter)
            unsetCursor();
        return false;
    }
    if (e->type() != QEvent::KeyPress)
        return false;
    auto *k = static_cast<QKeyEvent *>(e);
    const Qt::KeyboardModifiers mods = k->modifiers() & ~(Qt::KeypadModifier | Qt::ShiftModifier);
    if (mods == Qt::NoModifier && (k->text() == QLatin1String("/") || k->text() == QLatin1String("~"))) {
        goToFolder(k->text() == QLatin1String("~") ? QStringLiteral("~/") : QStringLiteral("/"));
        return true;
    }
    if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && mods == Qt::NoModifier) {
        auto *view = qobject_cast<QAbstractItemView *>(o);
        const QStringList sel = selectedInView();
        if (view && sel.size() == 1 && QFileInfo(sel.first()).isDir() && !(m_mode == Open && m_directory)) {
            if (view == m_columns || m_stack->currentWidget() == m_columns)
                return false;
            go(sel.first());
            return true;
        }
        choose();
        return true;
    }
    if (mods == Qt::ControlModifier && k->key() == Qt::Key_Down) {
        const QStringList sel = selectedInView();
        if (sel.size() == 1 && QFileInfo(sel.first()).isDir())
            go(sel.first());
        else
            choose();
        return true;
    }
    return false;
}

void FilePanel::paintEvent(QPaintEvent *)
{
    const QMargins m = layout()->contentsMargins();
    QPainter p(this);
    const FinderColors &c = Theme::c();
    const QRect f = m_frame->geometry();
    if (!m_shadowOn) {
        p.fillRect(rect(), c.dark ? QColor(10, 10, 10) : QColor(120, 120, 120));
        return;
    }
    Q_UNUSED(m);
    const bool active = isActiveWindow();
    if (m_shadow.isNull() || m_shadowActive != active) {
        m_shadowActive = active;
        m_shadow = Frame::makeShadow(active ? (c.dark ? 200 : 150) : (c.dark ? 150 : 90));
    }
    const QMargins sm = Frame::shadowMargins();
    const QMargins slices(sm.left() + 12, sm.top() + 12, sm.right() + 12, sm.bottom() + 12);
    Frame::drawNinePatch(p, f.marginsAdded(sm), m_shadow, slices);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(QPen(c.windowHairline, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(f).adjusted(-0.5, -0.5, 0.5, 0.5), 5, 5);
}

Qt::Edges FilePanel::edgesAt(const QPoint &p) const
{
    if (m_mode == Save && !m_expanded)
        return {};
    const QRect f = m_frame->geometry();
    const int reach = 10, corner = 16;
    if (!f.adjusted(-reach, -reach, reach, reach).contains(p) || f.contains(p))
        return {};
    const bool l = p.x() < f.left(), r = p.x() > f.right(), t = p.y() < f.top(), b = p.y() > f.bottom();
    Qt::Edges e;
    if (l || ((t || b) && p.x() < f.left() + corner))
        e |= Qt::LeftEdge;
    if (r || ((t || b) && p.x() > f.right() - corner))
        e |= Qt::RightEdge;
    if (t || ((l || r) && p.y() < f.top() + corner))
        e |= Qt::TopEdge;
    if (b || ((l || r) && p.y() > f.bottom() - corner))
        e |= Qt::BottomEdge;
    return e;
}

void FilePanel::mousePressEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->pos());
    if (e->button() == Qt::LeftButton && edges && windowHandle())
        windowHandle()->startSystemResize(edges);
}

void FilePanel::mouseMoveEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->pos());
    if (!edges)
        unsetCursor();
    else if (edges == Qt::LeftEdge || edges == Qt::RightEdge)
        setCursor(Qt::SizeHorCursor);
    else if (edges == Qt::TopEdge || edges == Qt::BottomEdge)
        setCursor(Qt::SizeVerCursor);
    else if (edges == (Qt::TopEdge | Qt::LeftEdge) || edges == (Qt::BottomEdge | Qt::RightEdge))
        setCursor(Qt::SizeFDiagCursor);
    else
        setCursor(Qt::SizeBDiagCursor);
}

void FilePanel::leaveEvent(QEvent *)
{
    unsetCursor();
}

void FilePanel::changeEvent(QEvent *e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::ActivationChange) {
        if (isActiveWindow())
            publishMenus();
        update();
        for (QWidget *w : findChildren<QWidget *>())
            w->update();
    }
}

void FilePanel::toggleHidden()
{
    m_model->setShowHidden(!m_model->showHidden());
    updateMenuChecks();
}

void FilePanel::sortBy(int column, Qt::SortOrder order)
{
    m_model->sort(column, order);
    m_results->sort(column, order);
    QSignalBlocker b(m_list->header());
    m_list->header()->setSortIndicator(column, order);
    m_list->header()->viewport()->update();
    updateMenuChecks();
}

void FilePanel::updateMenuChecks()
{
    if (m_hiddenAction)
        m_hiddenAction->setChecked(m_model && m_model->showHidden());
    for (int i = 0; i < m_viewActions.size(); ++i)
        m_viewActions[i]->setChecked(i == m_view);
    const int sorted = m_list ? m_list->header()->sortIndicatorSection() : -1;
    for (QAction *a : m_sortActions)
        a->setChecked(a->data().toInt() == sorted);
}

void FilePanel::buildMenus()
{
    const QString mode = QSettings().value(QStringLiteral("Window/MenuBar"), QStringLiteral("auto")).toString();
    if (mode == QLatin1String("hidden"))
        return;
#ifdef HAVE_WAYLAND_APPMENU
    const bool viaCompositor = mode == QLatin1String("auto") && WaylandAppMenu::available();
    if (viaCompositor)
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar, true);
#else
    const bool viaCompositor = false;
#endif
    m_menuBar = new QMenuBar(m_frame);
    m_menuBar->setNativeMenuBar(mode == QLatin1String("auto") && !viaCompositor);
    auto add = [](QMenu *menu, const QString &text, const QKeySequence &key, std::function<void()> fn) {
        QAction *a = menu->addAction(text);
        if (!key.isEmpty()) {
            a->setShortcut(key);
            a->setShortcutContext(Qt::WidgetShortcut);
        }
        QObject::connect(a, &QAction::triggered, menu, fn);
        return a;
    };
    auto key = [](const char *k) { return QKeySequence(QString::fromLatin1(k)); };

    QMenu *file = m_menuBar->addMenu(tr("File"));
    add(file, tr("New Folder"), key("Ctrl+Shift+N"), [this] { newFolder(); });
    file->addSeparator();
    add(file, tr("Go to Folder…"), key("Ctrl+Shift+G"), [this] { goToFolder(); });

    m_viewMenu = m_menuBar->addMenu(tr("View"));
    const QString views[] = {tr("as Icons"), tr("as List"), tr("as Columns")};
    auto *viewGroup = new QActionGroup(m_viewMenu);
    for (int i = 0; i < 3; ++i) {
        QAction *a = add(m_viewMenu, views[i], QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)), [this, i] { setView(i); });
        a->setCheckable(true);
        viewGroup->addAction(a);
        m_viewActions << a;
    }
    m_viewMenu->addSeparator();
    QMenu *arrange = m_viewMenu->addMenu(tr("Arrange By"));
    auto *sortGroup = new QActionGroup(arrange);
    const QPair<int, QString> cols[] = {{Col::Name, tr("Name")}, {Col::Kind, tr("Kind")}, {Col::Date, tr("Date Modified")}, {Col::Size, tr("Size")}};
    for (const auto &c : cols) {
        const int col = c.first;
        QAction *a = add(arrange, c.second, {}, [this, col] {
            sortBy(col, col == Col::Date || col == Col::Size ? Qt::DescendingOrder : Qt::AscendingOrder);
        });
        a->setCheckable(true);
        a->setData(col);
        sortGroup->addAction(a);
        m_sortActions << a;
    }
    m_viewMenu->addSeparator();
    m_hiddenAction = add(m_viewMenu, tr("Show Hidden Files"), key("Ctrl+Shift+."), [this] { toggleHidden(); });
    m_hiddenAction->setCheckable(true);

    QMenu *goMenu = m_menuBar->addMenu(tr("Go"));
    add(goMenu, tr("Back"), key("Ctrl+["), [this] { emit m_nav->clicked(0); });
    add(goMenu, tr("Forward"), key("Ctrl+]"), [this] { emit m_nav->clicked(1); });
    add(goMenu, tr("Enclosing Folder"), key("Ctrl+Up"), [this] { go(QFileInfo(m_dir).absolutePath()); });
    goMenu->addSeparator();
    add(goMenu, tr("Home"), key("Ctrl+Shift+H"), [this] { go(QDir::homePath()); });
    add(goMenu, tr("Desktop"), key("Ctrl+Shift+D"), [this] { go(QStandardPaths::writableLocation(QStandardPaths::DesktopLocation)); });
    add(goMenu, tr("Documents"), {}, [this] { go(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)); });
    add(goMenu, tr("Downloads"), {}, [this] { go(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)); });
    goMenu->addSeparator();
    add(goMenu, tr("Go to Folder…"), key("Ctrl+Shift+G"), [this] { goToFolder(); });
    updateMenuChecks();

    if (m_menuBar->isNativeMenuBar())
        return;
    m_menuBar->setStyleSheet(Theme::menuBarStyleSheet(m_shadowOn));
    static_cast<QVBoxLayout *>(m_frame->layout())->insertWidget(0, m_menuBar);
    m_header->rounded = false;
#ifdef HAVE_WAYLAND_APPMENU
    if (viaCompositor) {
        static int serial = 0;
        m_menuPath = QStringLiteral("/org/mavernix/Finder/Panel%1").arg(++serial);
        QList<QMenu *> menus;
        for (QAction *top : m_menuBar->actions())
            if (top->menu())
                menus << top->menu();
        auto *exporter = new DBusMenuExporter(menus, m_menuBar);
        exporter->publish(m_menuPath);
        m_menuExport = exporter;
        m_menuBar->hide();
        m_header->rounded = m_shadowOn;
        publishMenus();
    }
#endif
}

void FilePanel::publishMenus()
{
#ifdef HAVE_WAYLAND_APPMENU
    if (!m_menuExport || !windowHandle() || !isVisible())
        return;
    QDBusConnection shell = WaylandAppMenu::shellBus();
    if (shell.name() != QDBusConnection::sessionBus().name() && !m_menuExport->property("onShellBus").toBool()) {
        static_cast<DBusMenuExporter *>(m_menuExport)->publish(m_menuPath, shell);
        m_menuExport->setProperty("onShellBus", true);
    }
    const bool sent = WaylandAppMenu::publish(windowHandle(), shell.baseService(), m_menuPath);
    m_menuBar->setVisible(!sent);
    m_header->rounded = m_shadowOn && sent;
    m_header->update();
#endif
}

void FilePanel::showViewMenu(QAbstractItemView *view, const QPoint &pos)
{
    QMenu menu(this);
    const QString views[] = {tr("as Icons"), tr("as List"), tr("as Columns")};
    for (int i = 0; i < 3; ++i) {
        QAction *a = menu.addAction(views[i], this, [this, i] { setView(i); });
        a->setCheckable(true);
        a->setChecked(i == m_view);
    }
    menu.addSeparator();
    QMenu *arrange = menu.addMenu(tr("Arrange By"));
    const int sorted = m_list->header()->sortIndicatorSection();
    const QPair<int, QString> cols[] = {{Col::Name, tr("Name")}, {Col::Kind, tr("Kind")}, {Col::Date, tr("Date Modified")}, {Col::Size, tr("Size")}};
    for (const auto &c : cols) {
        const int col = c.first;
        QAction *a = arrange->addAction(c.second, this, [this, col] {
            sortBy(col, col == Col::Date || col == Col::Size ? Qt::DescendingOrder : Qt::AscendingOrder);
        });
        a->setCheckable(true);
        a->setChecked(col == sorted);
    }
    menu.addSeparator();
    QAction *hidden = menu.addAction(tr("Show Hidden Files"), this, [this] { toggleHidden(); });
    hidden->setCheckable(true);
    hidden->setChecked(m_model->showHidden());
    menu.addSeparator();
    menu.addAction(tr("New Folder"), this, [this] { newFolder(); });
    menu.exec(view->viewport()->mapToGlobal(pos));
}

QString FilePanel::getOpenFileName(QWidget *parent, const QString &title, const QString &dir, const QVector<PanelFilter> &filters)
{
    FilePanel panel(Open, parent);
    panel.setTitle(title);
    panel.setFolder(dir);
    panel.setFilters(filters);
    return panel.exec() == QDialog::Accepted ? panel.selectedPaths().value(0) : QString();
}

QString FilePanel::getExistingDirectory(QWidget *parent, const QString &title, const QString &dir)
{
    FilePanel panel(Open, parent);
    panel.setTitle(title);
    panel.setDirectoryMode(true);
    panel.setFolder(dir);
    return panel.exec() == QDialog::Accepted ? panel.selectedPaths().value(0) : QString();
}

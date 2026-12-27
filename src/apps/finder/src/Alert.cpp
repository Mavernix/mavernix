#include "Alert.h"

#include "Chrome.h"
#include "FilePanel.h"
#include "FileUtil.h"
#include "Glyphs.h"
#include "Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QSettings>
#include <QVBoxLayout>

MacDialog::MacDialog(QWidget *parent, bool whiteBody)
    : QDialog(parent ? parent->window() : nullptr, Qt::Dialog | Qt::FramelessWindowHint)
    , m_body(new QWidget(this))
    , m_white(whiteBody)
{
    m_shadowOn = Frame::ownShadow();
    if (m_shadowOn)
        setAttribute(Qt::WA_TranslucentBackground);
    setMouseTracking(true);
    auto *v = new QVBoxLayout(this);
    const QMargins m = m_shadowOn ? Frame::shadowMargins() : QMargins(1, 1, 1, 1);
    v->setContentsMargins(m.left(), m.top() + titleHeight(), m.right(), m.bottom());
    v->setSpacing(0);
    v->addWidget(m_body);
    QPalette pal = m_body->palette();
    pal.setColor(QPalette::WindowText, Theme::dark() ? QColor(236, 236, 236) : Qt::black);
    m_body->setPalette(pal);
}

void MacDialog::setLightsEnabled(bool close, bool minimize, bool zoom)
{
    m_enabled[0] = close;
    m_enabled[1] = minimize;
    m_enabled[2] = zoom;
    update();
}

void MacDialog::setWhiteBody(bool on)
{
    m_white = on;
    update();
}

QRect MacDialog::frameRect() const
{
    return rect().marginsRemoved(m_shadowOn ? Frame::shadowMargins() : QMargins());
}

QRectF MacDialog::lightRect(int i) const
{
    const QRect f = frameRect();
    return QRectF(f.left() + 8 + i * 20, f.top() + 5, 12, 12);
}

void MacDialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const FinderColors &c = Theme::c();
    const QRect f = frameRect();
    const bool active = isActiveWindow();
    if (m_shadowOn) {
        if (m_shadow.isNull() || m_shadowActive != active) {
            m_shadowActive = active;
            m_shadow = Frame::makeShadow(active ? (c.dark ? 200 : 150) : (c.dark ? 150 : 90));
        }
        const QMargins sm = Frame::shadowMargins();
        Frame::drawNinePatch(p, f.marginsAdded(sm), m_shadow, QMargins(sm.left() + 12, sm.top() + 12, sm.right() + 12, sm.bottom() + 12));
    }
    p.setRenderHint(QPainter::Antialiasing, true);
    const qreal rad = m_shadowOn ? 5 : 0;
    QPainterPath shape;
    shape.addRoundedRect(QRectF(f), rad, rad);
    const QColor body = m_white ? (c.dark ? QColor(44, 44, 46) : QColor(255, 255, 255))
                                : (c.dark ? QColor(52, 52, 54) : QColor(236, 236, 236));
    p.fillPath(shape, body);
    QPainterPath title;
    title.moveTo(f.left(), f.top() + titleHeight());
    title.lineTo(f.left(), f.top() + rad);
    title.quadTo(f.left(), f.top(), f.left() + rad, f.top());
    title.lineTo(f.right() + 1 - rad, f.top());
    title.quadTo(f.right() + 1, f.top(), f.right() + 1, f.top() + rad);
    title.lineTo(f.right() + 1, f.top() + titleHeight());
    title.closeSubpath();
    QLinearGradient g(0, f.top(), 0, f.top() + titleHeight());
    g.setColorAt(0, active ? c.toolbarTop : c.toolbarTopInactive);
    g.setColorAt(1, active ? c.toolbarTop.darker(108) : c.toolbarBottomInactive);
    p.fillPath(title, g);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(QRect(f.left() + 1, f.top(), f.width() - 2, 1), c.toolbarHighlight);
    if (!m_unified)
        p.fillRect(QRect(f.left(), f.top() + titleHeight() - 1, f.width(), 1), c.toolbarLine);
    p.setRenderHint(QPainter::Antialiasing, true);
    for (int i = 0; i < 3; ++i)
        Glyph::trafficLight(p, lightRect(i), Glyph::Light(i), active, m_hoverLights && m_enabled[i], m_pressed == i,
                            !m_enabled[i]);
    p.setFont(Theme::font(13));
    p.setPen(active ? c.titleText : c.titleText.lighter(c.dark ? 70 : 160));
    const int textW = p.fontMetrics().horizontalAdvance(windowTitle());
    if (textW <= f.width() - 140)
        p.drawText(QRect(f.left() + 70, f.top(), f.width() - 140, titleHeight()), Qt::AlignCenter, windowTitle());
    else
        p.drawText(QRect(f.left() + 68, f.top(), f.width() - 76, titleHeight()), Qt::AlignCenter,
                   p.fontMetrics().elidedText(windowTitle(), Qt::ElideMiddle, f.width() - 76));
    p.setPen(QPen(c.windowHairline, 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(f).adjusted(-0.5, -0.5, 0.5, 0.5), rad, rad);
}

void MacDialog::mousePressEvent(QMouseEvent *e)
{
    for (int i = 0; i < 3; ++i)
        if (m_enabled[i] && lightRect(i).adjusted(-2, -2, 2, 2).contains(e->pos())) {
            m_pressed = i;
            update();
            return;
        }
    if (e->pos().y() < frameRect().top() + titleHeight()) {
        m_pressPos = e->pos();
        m_dragArmed = true;
    }
}

void MacDialog::mouseMoveEvent(QMouseEvent *e)
{
    const QRectF lights = lightRect(0).united(lightRect(2)).adjusted(-3, -3, 3, 3);
    const bool hover = lights.contains(e->pos());
    if (hover != m_hoverLights) {
        m_hoverLights = hover;
        update();
    }
    if (e->buttons() & Qt::LeftButton)
        startWindowMoveIfDragged(this, m_pressPos, e->pos(), m_dragArmed);
}

void MacDialog::mouseReleaseEvent(QMouseEvent *e)
{
    m_dragArmed = false;
    const int pressed = m_pressed;
    m_pressed = -1;
    update();
    if (pressed < 0 || !lightRect(pressed).adjusted(-2, -2, 2, 2).contains(e->pos()))
        return;
    if (pressed == 0)
        reject();
    else if (pressed == 1)
        showMinimized();
    else
        isMaximized() ? showNormal() : showMaximized();
}

void MacDialog::leaveEvent(QEvent *e)
{
    m_hoverLights = false;
    update();
    QDialog::leaveEvent(e);
}

void MacDialog::changeEvent(QEvent *e)
{
    QDialog::changeEvent(e);
    if (e->type() == QEvent::ActivationChange) {
        update();
        for (QWidget *w : findChildren<QWidget *>())
            w->update();
    }
}

namespace {
const int kWidth = 420;
const int kLeft = 16;
const int kRight = 16;
const int kTop = 14;
const int kBottom = 14;
const int kButtonGap = 10;
const int kButtonMin = 82;

QString fieldSheet();
}
QString Alerts::fieldStyle()
{
    return fieldSheet();
}
namespace {
QString fieldSheet()
{
    const bool dark = Theme::dark();
    return QStringLiteral("QLineEdit{background:%1;color:%2;border:1px solid %3;border-top-color:%4;padding:1px 3px;"
                          "selection-background-color:%5;selection-color:%2;}"
                          "QLineEdit:focus{border:2px solid %6;padding:0px 2px;}")
        .arg(dark ? QStringLiteral("#2b2b2d") : QStringLiteral("#ffffff"), dark ? QStringLiteral("#ececec") : QStringLiteral("#000000"),
             dark ? QStringLiteral("#1a1a1a") : QStringLiteral("#a6a6a6"), dark ? QStringLiteral("#111111") : QStringLiteral("#8c8c8c"),
             dark ? QStringLiteral("#2f5fa6") : QStringLiteral("#b3d7ff"), Theme::c().focusRing.name());
}

void cautionBadge(QPainter &p, const QRectF &r)
{
    p.save();
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath tri;
    tri.moveTo(r.center().x(), r.top());
    tri.lineTo(r.right(), r.bottom());
    tri.lineTo(r.left(), r.bottom());
    tri.closeSubpath();
    QLinearGradient g(r.topLeft(), r.bottomLeft());
    g.setColorAt(0, QColor(255, 222, 70));
    g.setColorAt(1, QColor(240, 180, 0));
    p.setPen(QPen(QColor(150, 110, 0), 1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.setBrush(g);
    p.drawPath(tri);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(40, 30, 0));
    const qreal cx = r.center().x(), w = r.width();
    p.drawRoundedRect(QRectF(cx - w * 0.055, r.top() + r.height() * 0.33, w * 0.11, r.height() * 0.36), w * 0.05, w * 0.05);
    p.drawEllipse(QPointF(cx, r.top() + r.height() * 0.82), w * 0.065, w * 0.065);
    p.restore();
}
}

FinderAlert::FinderAlert(QWidget *parent)
    : MacDialog(parent, true)
    , m_message(new QLabel(body()))
    , m_informative(new QLabel(body()))
{
    setWindowModality(Qt::ApplicationModal);
    setLightsEnabled(true, false, false);
    setWindowTitle(QApplication::translate("Finder", "Finder"));
    m_icon = FileUtil::themeIcon(QStringLiteral("mavernix-finder"), QStringLiteral("system-file-manager"));
    if (!QApplication::windowIcon().isNull())
        m_icon = QApplication::windowIcon();
    for (QLabel *l : {m_message, m_informative}) {
        l->setWordWrap(true);
        l->setTextFormat(Qt::PlainText);
        l->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    }
    m_message->setFont(Theme::font(13));
    m_informative->setFont(Theme::font(11));
    m_informative->hide();
}

void FinderAlert::setTitle(const QString &title)
{
    setWindowTitle(title);
    update();
}

void FinderAlert::setMessage(const QString &text)
{
    m_message->setText(text);
    relayout();
}

QString FinderAlert::message() const
{
    return m_message->text();
}

void FinderAlert::setInformativeText(const QString &text)
{
    m_informative->setText(text);
    m_informative->setVisible(!text.isEmpty());
    relayout();
}

void FinderAlert::setCheckBox(const QString &text)
{
    if (!m_check) {
        m_check = new QCheckBox(body());
        m_check->setFont(Theme::font(12));
        m_check->setFocusPolicy(Qt::NoFocus);
    }
    m_check->setText(text);
    relayout();
}

bool FinderAlert::isChecked() const
{
    return m_check && m_check->isChecked();
}

void FinderAlert::setIcon(const QIcon &icon)
{
    m_icon = icon;
    update();
}

void FinderAlert::setStandard(bool on)
{
    m_iconSize = on ? 64 : 48;
    m_message->setFont(Theme::font(13, on));
    relayout();
}

void FinderAlert::setIconVisible(bool on)
{
    m_iconVisible = on;
    relayout();
}

void FinderAlert::setCaution(bool on)
{
    m_caution = on;
    update();
}

QLineEdit *FinderAlert::addTextField(const QString &text, bool password)
{
    if (!m_field) {
        m_field = new QLineEdit(body());
        m_field->setFont(Theme::font(13));
        m_field->setStyleSheet(fieldSheet());
    }
    m_field->setText(text);
    m_field->setEchoMode(password ? QLineEdit::Password : QLineEdit::Normal);
    m_field->selectAll();
    relayout();
    return m_field;
}

QString FinderAlert::textValue() const
{
    return m_field ? m_field->text() : QString();
}

int FinderAlert::addButton(const QString &text, Place place, const QString &toolTip)
{
    auto *b = new AquaButton(text, body());
    b->setFocusPolicy(Qt::NoFocus);
    if (!toolTip.isEmpty())
        b->setToolTip(toolTip);
    const int index = m_buttons.size();
    if (index == 0)
        b->setDefault(true);
    connect(b, &QPushButton::clicked, this, [this, index] {
        m_clicked = index;
        accept();
    });
    m_buttons.append({b, place});
    relayout();
    return index;
}

void FinderAlert::relayout()
{
    const int kIcon = m_iconVisible ? m_iconSize : 0;
    const int kTextX = m_iconVisible ? kLeft + kIcon + 14 : 20;
    int buttonsW = 0, leftW = 0;
    for (const Button &b : m_buttons) {
        const int w = qMax(kButtonMin, b.button->sizeHint().width());
        if (b.place == Left)
            leftW = w;
        else
            buttonsW += w + kButtonGap;
    }
    const int width = qMax(kWidth, kTextX + leftW + (leftW ? 24 : 0) + buttonsW - kButtonGap + kRight);
    const int textW = width - kTextX - kRight;
    int y = kTop;
    m_message->setGeometry(kTextX, y, textW, m_message->heightForWidth(textW));
    y += m_message->height();
    if (!m_informative->text().isEmpty()) {
        y += 6;
        m_informative->setGeometry(kTextX, y, textW, m_informative->heightForWidth(textW));
        y += m_informative->height();
    }
    if (m_field) {
        y += 10;
        m_field->setGeometry(kTextX, y, textW, 22);
        y += 22;
    }
    if (m_check) {
        y += 8;
        m_check->setGeometry(kTextX, y, textW, m_check->sizeHint().height());
        y += m_check->height();
    }
    y = qMax(y, kTop + kIcon);
    const int bh = m_buttons.isEmpty() ? 0 : m_buttons.first().button->sizeHint().height();
    const int by = y + 14;
    int x = width - kRight;
    for (const Button &b : m_buttons) {
        if (b.place != Right)
            continue;
        const int w = qMax(kButtonMin, b.button->sizeHint().width());
        x -= w;
        b.button->setGeometry(x, by, w, bh);
        x -= kButtonGap;
    }
    for (const Button &b : m_buttons)
        if (b.place == Left)
            b.button->setGeometry(kTextX, by, qMax(kButtonMin, b.button->sizeHint().width()), bh);
    const QMargins m = m_shadowOn ? Frame::shadowMargins() : QMargins(1, 1, 1, 1);
    setFixedSize(width + m.left() + m.right(), by + bh + kBottom + m.top() + m.bottom() + titleHeight());
    update();
}

void FinderAlert::paintEvent(QPaintEvent *e)
{
    MacDialog::paintEvent(e);
    QPainter p(this);
    const QRect f = frameRect();
    if (!m_iconVisible)
        return;
    const QRect icon(f.left() + kLeft, f.top() + titleHeight() + kTop, m_iconSize, m_iconSize);
    m_icon.paint(&p, icon);
    if (m_caution) {
        const qreal b = m_iconSize * 0.45;
        cautionBadge(p, QRectF(icon.right() - b, icon.bottom() - b * 0.87, b, b * 0.87));
    }
}

void FinderAlert::keyPressEvent(QKeyEvent *e)
{
    if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && !m_buttons.isEmpty()) {
        m_buttons.first().button->click();
        return;
    }
    if (e->key() == Qt::Key_Escape || (e->key() == Qt::Key_Period && (e->modifiers() & Qt::ControlModifier))) {
        if (m_cancel >= 0 && m_cancel < m_buttons.size())
            m_buttons[m_cancel].button->click();
        else
            reject();
        return;
    }
    MacDialog::keyPressEvent(e);
}

void FinderAlert::showEvent(QShowEvent *e)
{
    MacDialog::showEvent(e);
    QRect area;
    if (parentWidget())
        area = parentWidget()->window()->frameGeometry();
    else if (QScreen *s = QGuiApplication::screenAt(QCursor::pos()))
        area = s->availableGeometry();
    else if (QGuiApplication::primaryScreen())
        area = QGuiApplication::primaryScreen()->availableGeometry();
    if (area.isValid())
        move(area.center().x() - width() / 2, area.top() + qMax(0, (area.height() - height()) / 4));
    if (m_field)
        m_field->setFocus();
}

int FinderAlert::run()
{
    m_clicked = m_cancel;
    relayout();
    exec();
    return m_clicked;
}

namespace Alerts {
void warning(QWidget *parent, const QString &message, const QString &informative)
{
    FinderAlert alert(parent);
    alert.setStandard(true);
    alert.setMessage(message);
    alert.setInformativeText(informative);
    alert.setCaution(true);
    const int ok = alert.addButton(QApplication::translate("Finder", "OK"));
    alert.setCancelButton(ok);
    alert.run();
}

bool confirm(QWidget *parent, const QString &message, const QString &informative, const QString &confirmText, bool caution,
             const QIcon &icon)
{
    FinderAlert alert(parent);
    alert.setStandard(true);
    if (!icon.isNull())
        alert.setIcon(icon);
    alert.setMessage(message);
    alert.setInformativeText(informative);
    alert.setCaution(caution);
    const int yes = alert.addButton(confirmText);
    const int cancel = alert.addButton(QApplication::translate("Finder", "Cancel"));
    alert.setCancelButton(cancel);
    return alert.run() == yes;
}

QString getText(QWidget *parent, const QString &title, const QString &message, const QString &text, bool *ok, bool password,
                const QString &acceptText)
{
    FinderAlert alert(parent);
    alert.setStandard(true);
    alert.setTitle(title);
    if (password)
        alert.setIcon(FileUtil::themeIcon(QStringLiteral("dialog-password"), QStringLiteral("changes-prevent")));
    else
        alert.setIconVisible(false);
    alert.setMessage(message);
    alert.addTextField(text, password);
    const int go = alert.addButton(acceptText.isEmpty() ? QApplication::translate("Finder", "OK") : acceptText);
    const int cancel = alert.addButton(QApplication::translate("Finder", "Cancel"));
    alert.setCancelButton(cancel);
    const bool accepted = alert.run() == go;
    if (ok)
        *ok = accepted;
    return accepted ? alert.textValue() : QString();
}
}

#include "ICal.h"
#include "AquaFileDialog.h"
#include "Icon.h"
#include "Views.h"

#include "AquaApp.h"
#include "AquaPaint.h"
#include "AquaPopUp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QColorDialog>
#include <QDateEdit>
#include <QDateTimeEdit>
#include <QDir>
#include <QFileDialog>
#include <QFileSystemWatcher>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPrintDialog>
#include <QPrinter>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QRandomGenerator>
#include <QTimer>
#include <QToolButton>
#include <QPointer>
#include <QTreeWidget>
#include <QVBoxLayout>
#ifdef HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif

using namespace Aqua;

static bool lion() { return Theme::mountainLion(); }
static bool cal7() { return Theme::mavericks() || lion(); }

class TornEdge : public QWidget {
public:
    TornEdge(QWidget *window, QWidget *under)
        : QWidget(window), m_under(under)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        under->installEventFilter(this);
        place();
    }

protected:
    bool eventFilter(QObject *, QEvent *e) override
    {
        if (e->type() == QEvent::Resize || e->type() == QEvent::Move || e->type() == QEvent::Show)
            place();
        return false;
    }
    void paintEvent(QPaintEvent *) override
    {
        static const QPixmap torn = [] {
            const QString tp = Theme::assetPath(QStringLiteral("ical/ml-torn@2x.png"));
            QPixmap pm = tp.isEmpty() ? QPixmap() : QPixmap(tp);
            pm.setDevicePixelRatio(2);
            return pm;
        }();
        QPainter p(this);
        p.drawTiledPixmap(rect(), torn);
        if (Theme::dark()) {
            p.setCompositionMode(QPainter::CompositionMode_SourceAtop);
            p.fillRect(rect(), QColor(30, 30, 32, 200));
        }
    }

private:
    void place()
    {
        const QPoint at = m_under->mapTo(parentWidget(), QPoint(0, 0));
        setGeometry(at.x(), at.y(), m_under->width(), 10);
        raise();
    }
    QWidget *m_under;
};

static const int IdRole = Qt::UserRole + 1;

static QIcon checkIcon(const QColor &c, bool on)
{
    QPixmap pm(32, 32);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(2, 2);
    if (Theme::mavericks() && !Theme::mojave()) {
        auto mix = [&c](qreal white) {
            return QColor::fromRgbF(c.redF() + (1 - c.redF()) * white, c.greenF() + (1 - c.greenF()) * white,
                                    c.blueF() + (1 - c.blueF()) * white);
        };
        QLinearGradient g(0, 2, 0, 14);
        g.setColorAt(0, mix(0.75));
        g.setColorAt(1, mix(0.5));
        p.setPen(QPen(c.darker(190), 0.9));
        p.setBrush(g);
        p.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 2, 2);
        if (on) {
            p.setPen(QPen(QColor(53, 53, 53), 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            QPainterPath ck;
            ck.moveTo(4.8, 7.6);
            ck.lineTo(7.2, 10.4);
            ck.lineTo(12.6, 2.6);
            p.setBrush(Qt::NoBrush);
            p.drawPath(ck);
        }
        p.end();
        pm.setDevicePixelRatio(2);
        return QIcon(pm);
    }
    QLinearGradient g(0, 2, 0, 14);
    g.setColorAt(0, c.lighter(135));
    g.setColorAt(1, c);
    p.setPen(QPen(c.darker(150), 0.8));
    p.setBrush(g);
    p.drawRoundedRect(QRectF(2.5, 2.5, 11, 11), 2, 2);
    if (on) {
        p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPainterPath ck;
        ck.moveTo(4.8, 8);
        ck.lineTo(7.2, 10.6);
        ck.lineTo(11.6, 4.6);
        p.setBrush(Qt::NoBrush);
        p.drawPath(ck);
    }
    p.end();
    pm.setDevicePixelRatio(2);
    return QIcon(pm);
}

static QIcon colorDot(const QColor &c)
{
    QPixmap pm(24, 24);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(c.darker(140), 1.2));
    p.setBrush(c);
    p.drawRoundedRect(QRectF(4, 4, 16, 16), 3, 3);
    p.end();
    pm.setDevicePixelRatio(2);
    return QIcon(pm);
}

static QStringList colorNames()
{
    return {QObject::tr("Blue"), QObject::tr("Green"), QObject::tr("Red"), QObject::tr("Orange"), QObject::tr("Pink"), QObject::tr("Purple"),
            QObject::tr("Brown")};
}

static QString appTitle()
{
    return Aqua::Theme::appDisplayName(QStringLiteral("mavernix-ical"), QStringLiteral("Calendar"));
}

ICalWindow *ICalWindow::instance()
{
    static QPointer<ICalWindow> w;
    if (!w)
        w = new ICalWindow;
    return w;
}

ICalWindow::ICalWindow()
{
    QGuiApplication::setApplicationDisplayName(appTitle());
    setTitle(appTitle());
    m_date = QDate::currentDate();
    buildToolbar();

    auto *side = new QWidget;
    m_side = side;
    auto *sv = new QVBoxLayout(side);
    sv->setContentsMargins(0, 0, 0, 0);
    sv->setSpacing(0);
    m_cals = new SourceList;
    if (cal7() && !Theme::mojave()) {
        auto shade = [this] {
            m_cals->setBackground(Theme::dark() ? QColor(40, 40, 42) : QColor(245, 245, 245));
            m_cals->viewport()->update();
        };
        shade();
        connect(&Theme::instance(), &Theme::changed, this, shade);
        m_cals->setPlainGroupTitles(true);
        m_cals->setGroupTitleColor(Theme::dark() ? QColor(140, 140, 144) : QColor(lion() ? 159 : 156, lion() ? 159 : 156, lion() ? 159 : 156));
        m_cals->setItemInset(lion() ? 18 : 19);
    }
    if (Theme::mojave()) {
        m_cals->setItemHeight(24);
        m_cals->setItemInset(18);
        m_cals->setIconGap(25);
    }
    m_cals->setContextMenuPolicy(Qt::CustomContextMenu);
    m_cals->viewport()->installEventFilter(this);
    sv->addWidget(m_cals, 1);
    m_mini = new MiniMonth;
    m_mini->setFixedHeight(m_mini->sizeHint().height());
    sv->addWidget(m_mini);
    side->setMinimumWidth(150);

    m_day = new TimeView(1);
    m_week = new TimeView(7);
    m_month = new MonthView;
    m_stack = new QStackedWidget;
    m_stack->addWidget(m_day);
    m_stack->addWidget(m_week);
    m_stack->addWidget(m_month);
    m_year = new YearView;
    m_stack->addWidget(m_year);
    connect(m_year, &YearView::dayActivated, this, [this](const QDate &d) {
        setDate(d);
        setMode(Day);
    });
    m_results = new QTreeWidget;
    m_results->setHeaderLabels({tr("Title"), tr("Start Date"), tr("Calendar")});
    m_results->setRootIsDecorated(false);
    m_results->setAlternatingRowColors(true);
    m_results->setFrameShape(QFrame::NoFrame);
    m_results->header()->setStretchLastSection(true);
    m_results->setColumnWidth(0, 260);
    m_results->setColumnWidth(1, 200);
    m_results->hide();
    auto *vsplit = new QSplitter(Qt::Vertical);
    vsplit->setHandleWidth(1);
    QWidget *views = m_stack;
    if (cal7()) {
        auto *box = new QWidget;
        box->setAutoFillBackground(true);
        QPalette pal = box->palette();
        pal.setColor(QPalette::Window, Theme::dark() ? QColor(34, 34, 36) : QColor(Qt::white));
        box->setPalette(pal);
        auto *bv = new QVBoxLayout(box);
        bv->setContentsMargins(0, 0, 0, 0);
        bv->setSpacing(0);
        auto *head = new QWidget;
        auto *hl = new QHBoxLayout(head);
        hl->setContentsMargins(56, 8, 16, 2);
        hl->setSpacing(10);
        auto flat = [](const QString &text, auto paint) {
            auto *b = new QToolButton;
            b->setAutoRaise(true);
            b->setText(text);
            b->setFont(Theme::mavericks() && !Theme::mojave() ? Theme::helvetica(13, true) : Theme::font(13, true));
            if (text.isEmpty()) {
                QPixmap pm(QSize(12, 12) * 2);
                pm.setDevicePixelRatio(2);
                pm.fill(Qt::transparent);
                QPainter pp(&pm);
                pp.setRenderHint(QPainter::Antialiasing);
                paint(pp);
                b->setIcon(QIcon(pm));
                b->setIconSize(QSize(12, 12));
            }
            return b;
        };
        const QColor glyph = Theme::dark() ? QColor(210, 210, 210) : QColor(60, 60, 60);
        const bool cal7Only = Theme::mavericks() && !lion() && !Theme::mojave();
        auto *back = flat(QString(), [glyph](QPainter &pp) { Paint::triangle(pp, QPointF(6, 6), 10, Qt::LeftArrow, glyph); });
        auto *today = flat(tr("Today"), [](QPainter &) {});
        auto *fwd = flat(QString(), [glyph](QPainter &pp) { Paint::triangle(pp, QPointF(6, 6), 10, Qt::RightArrow, glyph); });
        connect(back, &QToolButton::clicked, this, [this] { navigate(-1); });
        connect(fwd, &QToolButton::clicked, this, [this] { navigate(1); });
        connect(today, &QToolButton::clicked, this, [this] {
            setDate(QDate::currentDate());
            m_day->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
            m_week->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
        });
        m_heading = new QLabel;
        m_heading->setTextFormat(Qt::RichText);
        if (Theme::mojave()) {
            delete back;
            delete today;
            delete fwd;
            hl->setContentsMargins(15, 11, 13, 2);
            hl->setSpacing(1);
            hl->addWidget(m_heading);
            hl->addStretch();
            auto chevron = [](bool left) {
                return [left](QPainter &p, const QRectF &r, const QColor &c) {
                    p.save();
                    p.setRenderHint(QPainter::Antialiasing);
                    p.setPen(QPen(c, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                    const QPointF m = r.center();
                    const qreal d = left ? 1 : -1;
                    p.drawPolyline(QPolygonF({m + QPointF(d * 2, -4.5), m + QPointF(-d * 2.5, 0), m + QPointF(d * 2, 4.5)}));
                    p.restore();
                };
            };
            auto *mb = new Segmented(Segmented::Momentary);
            mb->addSegment(chevron(true), 20);
            auto *mt = new Segmented(Segmented::Momentary);
            mt->addSegment(tr("Today"), 63);
            auto *mf = new Segmented(Segmented::Momentary);
            mf->addSegment(chevron(false), 20);
            connect(mb, &Segmented::clicked, this, [this] { navigate(-1); });
            connect(mf, &Segmented::clicked, this, [this] { navigate(1); });
            connect(mt, &Segmented::clicked, this, [this] {
                setDate(QDate::currentDate());
                m_day->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
                m_week->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
            });
            hl->addWidget(mb);
            hl->addWidget(mt);
            hl->addWidget(mf);
        } else if (lion()) {
            delete back;
            delete today;
            delete fwd;
            hl->setContentsMargins(48, 10, 16, 5);
            hl->addWidget(m_heading);
            hl->addStretch();
            auto *nav = new Segmented(Segmented::Momentary, Segmented::Textured);
            nav->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { Paint::triangle(p, r.center(), 8, Qt::LeftArrow, c); }, 30);
            nav->addSegment(tr("Today"), 64);
            nav->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { Paint::triangle(p, r.center(), 8, Qt::RightArrow, c); }, 30);
            connect(nav, &Segmented::clicked, this, [this](int seg) {
                if (seg != 1) {
                    navigate(seg == 0 ? -1 : 1);
                    return;
                }
                setDate(QDate::currentDate());
                m_day->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
                m_week->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
            });
            hl->addWidget(nav);
        } else {
            hl->setContentsMargins(57, 12, 16, 3);
            if (cal7Only && !Theme::dark()) {
                QPalette tp = today->palette();
                tp.setColor(QPalette::ButtonText, QColor(51, 51, 51));
                today->setPalette(tp);
            }
            hl->setSpacing(0);
            back->setFixedWidth(20);
            today->setFixedWidth(56);
            fwd->setFixedWidth(20);
            hl->addWidget(back);
            hl->addWidget(today);
            hl->addWidget(fwd);
            hl->addStretch();
            hl->addWidget(m_heading);
        }
        bv->addWidget(head);
        bv->addWidget(m_stack, 1);
        views = box;
    }
    vsplit->addWidget(views);
    vsplit->addWidget(m_results);
    vsplit->setStretchFactor(0, 3);
    vsplit->setStretchFactor(1, 1);

    m_split = new QSplitter;
    m_split->setHandleWidth(1);
    m_split->addWidget(side);
    m_split->addWidget(vsplit);
    m_split->setStretchFactor(1, 1);
    m_split->setCollapsible(1, false);
    setCentralWidget(m_split);
    if (lion())
        new TornEdge(this, m_split);

    BottomBar *bar = bottomBar(24);
    if (cal7())
        bar->hide();
    auto *plus = new GradientButton(GradientButton::plus());
    plus->setToolTip(tr("Add a calendar"));
    auto *miniBtn = new GradientButton([](QPainter &p, const QRectF &r, const QColor &c) {
        p.save();
        p.setRenderHint(QPainter::Antialiasing);
        const QRectF b(r.center().x() - 6, r.center().y() - 5, 12, 10);
        p.setPen(QPen(c, 1));
        p.setBrush(Qt::NoBrush);
        p.drawRect(b);
        p.fillRect(QRectF(b.left(), b.top(), b.width(), 2.5), c);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 2; ++j)
                p.fillRect(QRectF(b.left() + 2 + i * 3.2, b.top() + 4 + j * 2.8, 1.6, 1.6), c);
        p.restore();
    });
    miniBtn->setToolTip(tr("Show or hide the mini-month"));
    bar->layout()->addWidget(plus);
    bar->layout()->addWidget(miniBtn);
    bar->layout()->addStretch();
    connect(plus, &GradientButton::clicked, this, &ICalWindow::newCalendar);
    connect(miniBtn, &GradientButton::clicked, this, [this] {
        m_mini->setVisible(!m_mini->isVisible());
        QSettings().setValue(QStringLiteral("MiniMonth"), m_mini->isVisible());
    });
    m_mini->setVisible(cal7() || QSettings().value(QStringLiteral("MiniMonth"), true).toBool());
    if (cal7())
        m_side->setVisible(QSettings().value(QStringLiteral("ShowCalendars"), true).toBool());

    buildMenus();
    publishMenus();
    restoreFrame(QStringLiteral("Window"), QSize(980, 660));
    m_split->setSizes({lion() ? 163 : Theme::mojave() ? 165 : 168, 810});

    ViewEvents &ve = ViewEvents::instance();
    connect(&ve, &ViewEvents::createRequested, this, &ICalWindow::createEvent);
    connect(&ve, &ViewEvents::moveRequested, this, &ICalWindow::moveOccurrence);
    connect(&ve, &ViewEvents::deleteRequested, this, &ICalWindow::deleteSelected);
    connect(&ve, &ViewEvents::activated, this, &ICalWindow::showInspector);
    connect(&ve, &ViewEvents::dayActivated, this, [this](const QDate &d) {
        setDate(d);
        setMode(Day);
    });
    connect(m_month, &MonthView::navigate, this, &ICalWindow::navigate);
    connect(m_mini, &MiniMonth::dateClicked, this, &ICalWindow::setDate);
    connect(&Store::instance(), &Store::changed, this, &ICalWindow::fillCalendars);
    connect(m_cals, &QWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QModelIndex idx = m_cals->indexAt(pos);
        const QString id = idx.data(IdRole).toString();
        QMenu menu(this);
        menu.addAction(tr("New Calendar"), this, &ICalWindow::newCalendar);
        if (!id.isEmpty()) {
            m_cals->setCurrentIndex(idx);
            menu.addAction(tr("Get Info"), this, [this, id] { calendarInfo(id); });
            if (Store::instance().calendar(id)->subscribed())
                menu.addAction(tr("Refresh"), this, [] { Store::instance().refreshSubscriptions(true); });
            menu.addAction(tr("Export…"), this, &ICalWindow::exportCalendar);
            menu.addSeparator();
            menu.addAction(tr("Delete"), this, [this, id] {
                const Calendar *c = Store::instance().calendar(id);
                if (alert(this, tr("Are you sure you want to delete the calendar “%1”?").arg(c->name),
                          tr("All of the events in it will be deleted. The calendar's file is moved to the Trash."), {tr("Delete"), tr("Cancel")},
                          1) == 0)
                    Store::instance().removeCalendar(id);
            });
        }
        menu.exec(m_cals->viewport()->mapToGlobal(pos));
    });
    connect(m_results, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) {
        const QDateTime s = it->data(0, Qt::UserRole + 1).toDateTime();
        setDate(s.date());
        setMode(Day);
        Occurrence o;
        o.uid = it->data(0, Qt::UserRole).toString();
        o.original = s;
        ViewEvents::instance().select(o);
        m_day->scrollToHour(qMax(0, s.time().hour() - 1));
    });

    fillCalendars();
    {
        int mode = QSettings().value(QStringLiteral("Mode"), int(Week)).toInt();
        if (mode == Year && !cal7())
            mode = Month;
        setMode(Mode(qBound(0, mode, 3)));
    }
    m_day->scrollToHour(Prefs::dayStart());
    m_week->scrollToHour(Prefs::dayStart());

    Store::instance().refreshSubscriptions(false);
    auto *refresh = new QTimer(this);
    refresh->setInterval(15 * 60 * 1000);
    connect(refresh, &QTimer::timeout, this, [] { Store::instance().refreshSubscriptions(false); });
    refresh->start();
    auto *midnight = new QTimer(this);
    midnight->setInterval(60 * 1000);
    connect(midnight, &QTimer::timeout, this, [this] {
        static QDate last = QDate::currentDate();
        if (QDate::currentDate() != last) {
            last = QDate::currentDate();
            QApplication::setWindowIcon(DateIcon::icon(last));
            setDate(m_date);
        }
    });
    midnight->start();

    connect(&Theme::instance(), &Theme::designChanged, this, [this] {
        saveFrame(QStringLiteral("Window"));
        QSettings().setValue(QStringLiteral("Mode"), int(m_mode == Year && !cal7() ? Month : m_mode));
        const bool shown = isVisible();
        const QDate date = m_date;
        QPointer<ICalWindow> old(this);
        QTimer::singleShot(0, qApp, [old, shown, date] {
            if (old) {
                old->hide();
                delete old.data();
            }
            ICalWindow *w = ICalWindow::instance();
            w->setDate(date);
            if (shown)
                w->show();
        });
    });
}

void ICalWindow::resizeEvent(QResizeEvent *e)
{
    Aqua::Window::resizeEvent(e);
    if (m_left)
        QTimer::singleShot(0, this, &ICalWindow::centreModes);
}

void ICalWindow::centreModes()
{
    const QWidget *c = centralWidget() ? centralWidget() : this;
    const int mid = c->mapTo(this, QPoint(c->width() / 2, 0)).x();
    const int x = m_modes->mapTo(this, QPoint(m_modes->width() / 2, 0)).x();
    const int w = qMax(m_left->minimumSizeHint().width(), m_left->width() + mid - x);
    if (w != m_left->width() || m_left->maximumWidth() != w)
        m_left->setFixedWidth(w);
}

void ICalWindow::closeEvent(QCloseEvent *e)
{
    saveFrame(QStringLiteral("Window"));
    QSettings().setValue(QStringLiteral("Mode"), int(m_mode));
    Window::closeEvent(e);
}

bool ICalWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_cals->viewport() && e->type() == QEvent::MouseButtonPress) {
        auto *me = static_cast<QMouseEvent *>(e);
        const QModelIndex idx = m_cals->indexAt(me->position().toPoint());
        const QString id = idx.data(IdRole).toString();
        if (!id.isEmpty() && me->position().x() < 34) {
            const Calendar *c = Store::instance().calendar(id);
            Store::instance().setVisible(id, !c->visible);
            return true;
        }
    }
    return Window::eventFilter(o, e);
}

void ICalWindow::buildToolbar()
{
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    if (cal7()) {
        auto *cals = new Segmented(Segmented::Momentary);
        cals->addSegment(tr("Calendars"), lion() ? 72 : 76);
        connect(cals, &Segmented::clicked, this, [this] {
            m_side->setVisible(!m_side->isVisible());
            QSettings().setValue(QStringLiteral("ShowCalendars"), m_side->isVisible());
        });
        auto *add = new Segmented(Segmented::Momentary);
        add->addSegment([](QPainter &p, const QRectF &r, const QColor &c) {
            const qreal t = lion() ? 1.9 : 1.5, l = lion() ? 10.5 : 10;
            p.fillRect(QRectF(r.center().x() - l / 2, r.center().y() - t / 2, l, t), c);
            p.fillRect(QRectF(r.center().x() - t / 2, r.center().y() - l / 2, t, l), c);
        }, Theme::mojave() ? 37 : 28);
        connect(add, &Segmented::clicked, this, [this] {
            const QDateTime s(m_date, QTime(qMax(8, QTime::currentTime().hour() + 1) % 24, 0));
            createEvent(s, s.addSecs(3600), false);
        });
        auto *left = new QWidget;
        auto *ll = new QHBoxLayout(left);
        ll->setContentsMargins(0, 0, 0, 0);
        ll->setSpacing(lion() ? 7 : 6);
        ll->addWidget(cals);
        ll->addWidget(add);
        ll->addStretch();
        auto *right = new QWidget;
        auto *rl = new QHBoxLayout(right);
        rl->setContentsMargins(0, 0, 0, 0);
        rl->addStretch();
        tl->addWidget(left, 1);
        m_modes = new Segmented(Segmented::SelectOne);
        m_modes->addSegment(tr("Day"), 62);
        m_modes->addSegment(tr("Week"), 62);
        m_modes->addSegment(tr("Month"), 62);
        m_modes->addSegment(tr("Year"), 62);
        connect(m_modes, &Segmented::clicked, this, [this](int s) { setMode(Mode(s)); });
        tl->addWidget(m_modes);
        tl->addWidget(right, 1);
        if (Theme::mojave()) {
            m_left = left;
            left->setMinimumWidth(left->minimumSizeHint().width());
        }
        m_search = new SearchField;
        m_search->setPlaceholder(Theme::mojave() ? tr("Search") : QString());
        m_search->setPreferredWidth(200);
        m_search->setFocusPolicy(Qt::ClickFocus);
        connect(m_search, &SearchField::textChanged, this, &ICalWindow::search);
        rl->addWidget(m_search);
        titleBar()->setToolbarVisible(true);
        titleBar()->setCompact(Theme::mojave());
        if (lion()) {
            for (Segmented *s : {cals, add, m_modes})
                s->setLeather(true);
            m_search->setPreferredWidth(202);
            titleBar()->toolbar()->setMinimumHeight(37);
            titleBar()->toolbarLayout()->setContentsMargins(7, 1, 8, 12);
            titleBar()->setToolbarVisible(true);
            titleBar()->setBackground(
                [](QPainter &p, const QRectF &r, bool active) {
                    static const QPixmap hide = [] {
                        const QString lp = Theme::assetPath(QStringLiteral("ical/ml-leather@2x.png"));
                        QPixmap pm = lp.isEmpty() ? QPixmap() : QPixmap(lp);
                        pm.setDevicePixelRatio(2);
                        return pm;
                    }();
                    const qreal h = hide.height() / 2.0;
                    p.save();
                    p.translate(r.topLeft());
                    p.scale(1, r.height() / h);
                    p.drawTiledPixmap(QRectF(0, 0, r.width(), h), hide);
                    p.restore();
                    if (Theme::dark())
                        p.fillRect(r, QColor(20, 14, 8, 120));
                    if (!active)
                        p.fillRect(r, Theme::dark() ? QColor(40, 40, 42, 110) : QColor(232, 226, 216, 120));
                },
                Theme::dark() ? QColor(236, 226, 212) : QColor(60, 44, 28));
        }
        return;
    }
    auto *today = new Segmented(Segmented::Momentary);
    today->addSegment(tr("Today"), 52);
    connect(today, &Segmented::clicked, this, [this] {
        setDate(QDate::currentDate());
        m_day->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
        m_week->scrollToHour(qMax(0, QTime::currentTime().hour() - 2));
    });
    tl->addWidget(today);
    tl->addStretch();
    auto *prev = new Segmented(Segmented::Momentary);
    prev->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { Paint::triangle(p, r.center(), 8, Qt::LeftArrow, c); }, 24);
    connect(prev, &Segmented::clicked, this, [this] { navigate(-1); });
    m_modes = new Segmented(Segmented::SelectOne);
    m_modes->addSegment(tr("Day"), 56);
    m_modes->addSegment(tr("Week"), 56);
    m_modes->addSegment(tr("Month"), 56);
    connect(m_modes, &Segmented::clicked, this, [this](int s) { setMode(Mode(s)); });
    auto *next = new Segmented(Segmented::Momentary);
    next->addSegment([](QPainter &p, const QRectF &r, const QColor &c) { Paint::triangle(p, r.center(), 8, Qt::RightArrow, c); }, 24);
    connect(next, &Segmented::clicked, this, [this] { navigate(1); });
    tl->addWidget(prev);
    tl->addSpacing(6);
    tl->addWidget(m_modes);
    tl->addSpacing(6);
    tl->addWidget(next);
    tl->addStretch();
    m_search = new SearchField;
    m_search->setPlaceholder(QString());
    m_search->setPreferredWidth(170);
    connect(m_search, &SearchField::textChanged, this, &ICalWindow::search);
    tl->addWidget(m_search);
    titleBar()->setToolbarVisible(true);
}

void ICalWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = appTitle();
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = cal7() ? tr("Mavernix Calendar\nDrawn after Calendar 7.0 for OS X 10.9")
                                        : tr("Mavernix iCal\nDrawn after iCal 4.0 for Mac OS X 10.6");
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
    act(file, QString(), tr("New Event"), QKeySequence::New, [this] {
        QDateTime s(m_date, QTime(qMax(Prefs::dayStart(), QTime::currentTime().hour() + 1) % 24, 0));
        createEvent(s, s.addSecs(3600), false);
    });
    act(file, QString(), tr("New Calendar"), seq("Ctrl+Alt+N"), [this] { newCalendar(); });
    file->addSeparator();
    act(file, QString(), tr("Import…"), QKeySequence(), [this] { importFile(); });
    act(file, QString(), tr("Export…"), QKeySequence(), [this] { exportCalendar(); });
    file->addSeparator();
    act(file, QString(), tr("Close"), QKeySequence::Close, [this] { close(); });
    act(file, QString(), tr("Print…"), QKeySequence::Print, [this] { print(); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    act(edit, QString(), tr("Undo"), QKeySequence::Undo, [] {})->setEnabled(false);
    act(edit, QString(), tr("Redo"), QKeySequence::Redo, [] {})->setEnabled(false);
    edit->addSeparator();
    act(edit, QString(), tr("Cut"), QKeySequence::Cut, [this] {
        if (const Event *e = Store::instance().event(ViewEvents::instance().selUid)) {
            m_clipboard = *e;
            m_haveClipboard = true;
            deleteSelected();
        }
    });
    act(edit, QString(), tr("Copy"), QKeySequence::Copy, [this] {
        if (const Event *e = Store::instance().event(ViewEvents::instance().selUid)) {
            m_clipboard = *e;
            m_clipboard.start = ViewEvents::instance().selOriginal;
            m_clipboard.end = m_clipboard.start.addSecs(e->start.secsTo(e->end));
            m_haveClipboard = true;
        }
    });
    act(edit, QString(), tr("Paste"), QKeySequence::Paste, [this] {
        if (!m_haveClipboard)
            return;
        Event e = m_clipboard;
        e.uid.clear();
        e.rule = Recurrence();
        e.exdates.clear();
        const qint64 dur = e.start.secsTo(e.end);
        e.start = QDateTime(m_date, e.start.time());
        e.end = e.start.addSecs(dur);
        e.created = QDateTime();
        const Calendar *c = Store::instance().calendar(selectedCalendar());
        e.calendar = c && !c->subscribed() ? c->id : Store::instance().defaultCalendar();
        Store::instance().addEvent(e);
    });
    act(edit, QString(), tr("Duplicate"), seq("Ctrl+D"), [this] {
        if (const Event *src = Store::instance().event(ViewEvents::instance().selUid)) {
            Event e = *src;
            e.uid.clear();
            e.created = QDateTime();
            if (Store::instance().calendar(e.calendar)->subscribed())
                e.calendar = Store::instance().defaultCalendar();
            Store::instance().addEvent(e);
        }
    });
    act(edit, QString(), tr("Delete"), QKeySequence(), [this] { deleteSelected(); });
    edit->addSeparator();
    act(edit, QString(), tr("Find"), QKeySequence::Find, [this] { m_search->setFocus(); });
    act(edit, QString(), tr("Get Info"), seq("Ctrl+I"), [this] {
        const Occurrence o = selectedOccurrence();
        if (!o.uid.isEmpty())
            showInspector(o, QRect(mapToGlobal(rect().center()), QSize(1, 1)));
        else if (!selectedCalendar().isEmpty())
            calendarInfo(selectedCalendar());
    });

    QMenu *cal = bar->addMenu(tr("Calendar"));
    act(cal, QString(), tr("Subscribe…"), seq("Ctrl+Alt+S"), [this] { subscribe(); });
    act(cal, QString(), tr("Refresh All"), seq("Ctrl+R"), [] { Store::instance().refreshSubscriptions(true); });
    cal->addSeparator();
    act(cal, QString(), tr("Get Info"), QKeySequence(), [this] {
        if (!selectedCalendar().isEmpty())
            calendarInfo(selectedCalendar());
    });

    QMenu *view = bar->addMenu(tr("View"));
    auto *g = new QActionGroup(this);
    const char *names[] = {"by Day", "by Week", "by Month", "by Year"};
    for (int i = 0; i < (cal7() ? 4 : 3); ++i) {
        QAction *a = act(view, QStringLiteral("mode%1").arg(i), tr(names[i]), QKeySequence(QStringLiteral("Ctrl+%1").arg(i + 1)),
                         [this, i] { setMode(Mode(i)); });
        a->setCheckable(true);
        g->addAction(a);
    }
    view->addSeparator();
    act(view, QString(), tr("Next"), seq("Ctrl+Right"), [this] { navigate(1); });
    act(view, QString(), tr("Previous"), seq("Ctrl+Left"), [this] { navigate(-1); });
    act(view, QString(), tr("Go to Today"), seq("Ctrl+T"), [this] { setDate(QDate::currentDate()); });
    act(view, QString(), tr("Go to Date…"), seq("Ctrl+Shift+T"), [this] { goToDate(); });
    view->addSeparator();
    act(view, QString(), tr("Show Mini-Month"), seq("Ctrl+Alt+M"), [this] {
        m_mini->setVisible(!m_mini->isVisible());
        QSettings().setValue(QStringLiteral("MiniMonth"), m_mini->isVisible());
    });

    addWindowMenu(bar, this);
    addHelpMenu(bar, appTitle(),
                tr("<h2>iCal Help</h2><p><b>Making events.</b> Double-click in the calendar, or drag down through the hours. "
                   "Double-click an event to change its details. Drag an event to move it, or its bottom edge to change its length.</p>"
                   "<p><b>Calendars</b> are kept as .ics files in ~/.local/share/Mavernix/iCal. Click a calendar's box to show or hide it. "
                   "Calendar &gt; Subscribe takes a calendar's web address (webcal:// or https://), such as a Google Calendar's "
                   "secret iCal address.</p><p><b>Alarms</b> come from iCal Helper, which runs in the background from login.</p>"));
}

QString ICalWindow::selectedCalendar() const
{
    return m_cals->currentIndex().data(IdRole).toString();
}

Occurrence ICalWindow::selectedOccurrence() const
{
    Occurrence o;
    const ViewEvents &ve = ViewEvents::instance();
    const Event *e = Store::instance().event(ve.selUid);
    if (!e)
        return o;
    o.uid = e->uid;
    o.calendar = e->calendar;
    o.event = e;
    o.original = ve.selOriginal.isValid() ? ve.selOriginal : e->start;
    o.start = o.original;
    o.end = o.start.addSecs(e->start.secsTo(e->end));
    o.repeating = e->rule.isSet();
    return o;
}

void ICalWindow::fillCalendars()
{
    const QString cur = selectedCalendar();
    QStandardItemModel *m = m_cals->model();
    m->clear();
    QStandardItem *own = m_cals->addGroup(cal7() ? tr("On My Mac") : tr("ON MY MAC"));
    QStandardItem *subs = nullptr;
    for (const Calendar &c : Store::instance().calendars()) {
        QStandardItem *group = own;
        if (c.subscribed()) {
            if (!subs)
                subs = m_cals->addGroup(lion() ? tr("Subscriptions") : cal7() ? tr("Other") : tr("SUBSCRIPTIONS"));
            group = subs;
        }
        QStandardItem *it = m_cals->addItem(group, checkIcon(c.color, c.visible), c.name, c.id);
        it->setData(c.id, IdRole);
        it->setEditable(false);
    }
    m_cals->expandAll();
    for (int g = 0; g < m->rowCount(); ++g)
        for (int r = 0; r < m->item(g)->rowCount(); ++r)
            if (m->item(g)->child(r)->data(IdRole).toString() == cur)
                m_cals->setCurrentIndex(m->item(g)->child(r)->index());
}

void ICalWindow::setMode(Mode m)
{
    m_mode = m;
    m_modes->setSelected(int(m));
    if (QAction *a = m_act.value(QStringLiteral("mode%1").arg(int(m))))
        a->setChecked(true);
    m_stack->setCurrentIndex(int(m));
    setDate(m_date);
}

void ICalWindow::setDate(const QDate &d)
{
    m_date = d;
    switch (m_mode) {
    case Day:
        m_day->setDate(d);
        m_mini->setRange(d, d);
        break;
    case Week:
        m_week->setDate(d);
        m_mini->setRange(m_week->firstDay(), m_week->firstDay().addDays(m_week->days() - 1));
        break;
    case Month:
        m_month->setDate(d);
        m_mini->setRange(QDate(d.year(), d.month(), 1), QDate(d.year(), d.month(), d.daysInMonth()));
        break;
    case Year:
        m_year->setDate(d);
        m_mini->setRange(QDate(d.year(), 1, 1), QDate(d.year(), 12, 31));
        break;
    }
    m_mini->setMonth(d);
    updateTitle();
}

void ICalWindow::updateTitle()
{
    setTitle(appTitle());
    if (!m_heading)
        return;
    const QLocale loc;
    const QString fg = Theme::dark() ? QStringLiteral("#eeeeee") : QStringLiteral("#000000");
    const QString year = QString::number(m_date.year());
    QString main;
    if (m_mode == Year)
        main = year;
    else if (m_mode == Day)
        main = loc.toString(m_date, QStringLiteral("MMMM d,"));
    else
        main = loc.monthName(m_date.month());
    if (lion()) {
        QString t;
        if (m_mode == Year) {
            t = year;
        } else if (m_mode == Month) {
            t = loc.monthName(m_date.month()) + QLatin1Char(' ') + year;
        } else if (m_mode == Day) {
            t = loc.toString(m_date, QStringLiteral("MMMM d, yyyy"));
        } else {
            const QDate a = Prefs::startOfWeek(m_date), b = a.addDays(Prefs::daysPerWeek() - 1);
            if (a.month() == b.month())
                t = QStringLiteral("%1 %2 - %3, %4").arg(loc.monthName(a.month())).arg(a.day()).arg(b.day()).arg(b.year());
            else if (a.year() == b.year())
                t = QStringLiteral("%1 %2 - %3 %4, %5").arg(loc.monthName(a.month())).arg(a.day()).arg(loc.monthName(b.month())).arg(b.day()).arg(b.year());
            else
                t = QStringLiteral("%1 %2, %3 - %4 %5, %6").arg(loc.monthName(a.month())).arg(a.day()).arg(a.year()).arg(loc.monthName(b.month())).arg(b.day()).arg(b.year());
        }
        m_heading->setText(QStringLiteral("<span style='font-family:\"%1\"; font-size:24px; color:%2'>%3</span>")
                               .arg(Theme::helveticaFamily(), Theme::dark() ? fg : QStringLiteral("#333333"), t.toHtmlEscaped()));
        return;
    }
    if (Theme::mojave()) {
        m_heading->setText(QStringLiteral("<span style='font-family:\"%1\"; font-size:30px; color:%2'><b>%3</b>%4</span>")
                               .arg(Theme::family(), fg, main.toHtmlEscaped(),
                                    m_mode == Year ? QString() : QStringLiteral(" <span style='font-weight:400'>%1</span>").arg(year)));
        return;
    }
    m_heading->setText(QStringLiteral("<span style='font-family:\"%1\"; font-size:26px; color:%2'>%3%4</span>")
                           .arg(Theme::helveticaFamily(), fg, main.toHtmlEscaped(),
                                m_mode == Year ? QString() : QStringLiteral(" <span style='font-weight:300; color:%1'>%2</span>").arg(fg, year)));
}

void ICalWindow::navigate(int dir)
{
    switch (m_mode) {
    case Day:
        setDate(m_date.addDays(dir));
        break;
    case Week:
        setDate(m_date.addDays(7 * dir));
        break;
    case Month:
        setDate(m_date.addMonths(dir));
        break;
    case Year:
        setDate(m_date.addYears(dir));
        break;
    }
}

void ICalWindow::createEvent(const QDateTime &s, const QDateTime &e, bool allDay)
{
    Event ev;
    ev.summary = tr("New Event");
    ev.start = s;
    ev.end = e;
    ev.allDay = allDay;
    const Calendar *c = Store::instance().calendar(selectedCalendar());
    ev.calendar = c && !c->subscribed() ? c->id : Store::instance().defaultCalendar();
    if (ev.calendar.isEmpty()) {
        alert(this, tr("There is no calendar to add the event to."), tr("Create a calendar with File > New Calendar first."), {tr("OK")});
        return;
    }
    const QString uid = Store::instance().addEvent(ev);
    Occurrence o;
    o.uid = uid;
    o.calendar = ev.calendar;
    o.start = o.original = s;
    o.end = e;
    o.event = Store::instance().event(uid);
    ViewEvents::instance().select(o);
    showInspector(o, QRect(QCursor::pos(), QSize(1, 1)));
}

void ICalWindow::moveOccurrence(const Occurrence &o, const QDateTime &s, const QDateTime &e)
{
    const Event *src = Store::instance().event(o.uid);
    if (!src)
        return;
    if (o.repeating) {
        const int r = alert(this, tr("You're changing a repeating event."),
                            tr("Do you want to change only this occurrence of the event, or this and all future occurrences?"),
                            {tr("Only This Event"), tr("All Future Events"), tr("Cancel")}, 2);
        if (r == 0) {
            Event single;
            Store::instance().detachOccurrence(o, s, e, &single);
            Occurrence n;
            n.uid = single.uid;
            n.original = s;
            ViewEvents::instance().select(n);
        } else if (r == 1) {
            Store::instance().splitSeries(o, s, e);
        }
        return;
    }
    Event ev = *src;
    ev.start = s;
    ev.end = e;
    Store::instance().updateEvent(ev);
    Occurrence n = o;
    n.original = s;
    ViewEvents::instance().select(n);
}

void ICalWindow::deleteSelected()
{
    const Occurrence o = selectedOccurrence();
    if (o.uid.isEmpty())
        return;
    const Calendar *c = Store::instance().calendar(o.calendar);
    if (c && c->subscribed())
        return;
    if (o.repeating) {
        const int r = alert(this, tr("You're deleting an event in a repeating series."),
                            tr("Do you want to delete only this occurrence of the event, or this and all future occurrences?"),
                            {tr("Delete Only This Event"), tr("Delete All Future Events"), tr("Cancel")}, 2);
        if (r == 0)
            Store::instance().removeOccurrence(o);
        else if (r == 1)
            Store::instance().removeFuture(o);
        else
            return;
    } else {
        Store::instance().removeEvent(o.uid);
    }
    ViewEvents::instance().clear();
}

void ICalWindow::showInspector(const Occurrence &o, const QRect &near)
{
    EventInspector::open(o, near, this);
}

void ICalWindow::search(const QString &text)
{
    m_results->clear();
    if (text.trimmed().isEmpty()) {
        m_results->hide();
        return;
    }
    QLocale loc;
    int n = 0;
    for (const Event &e : Store::instance().search(text.trimmed())) {
        auto *it = new QTreeWidgetItem(m_results, {e.summary, e.allDay ? loc.toString(e.start.date(), QLocale::ShortFormat)
                                                                       : loc.toString(e.start, QLocale::ShortFormat),
                                                   Store::instance().calendar(e.calendar)->name});
        it->setIcon(2, colorDot(Store::instance().color(e.calendar)));
        it->setData(0, Qt::UserRole, e.uid);
        it->setData(0, Qt::UserRole + 1, e.start);
        if (++n >= 500)
            break;
    }
    m_results->show();
}

void ICalWindow::newCalendar()
{
    const int n = int(Store::instance().calendars().size());
    const QString id = Store::instance().addCalendar(tr("Untitled"), Store::palette().value(n % Store::palette().size()));
    calendarInfo(id);
}

void ICalWindow::calendarInfo(const QString &id)
{
    const Calendar *c = Store::instance().calendar(id);
    if (!c)
        return;
    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);
    auto *name = new QLineEdit(c->name);
    name->setMinimumWidth(240);
    form->addRow(tr("Name:"), name);
    auto *color = new PopUp;
    const QList<QColor> pal = Store::palette();
    const QStringList names = colorNames();
    int cur = -1;
    for (int i = 0; i < pal.size(); ++i) {
        color->addItem(names[i], pal[i]);
        if (pal[i] == c->color)
            cur = i;
    }
    color->addSeparator();
    color->addItem(tr("Other…"), QColor());
    if (cur < 0) {
        color->addItem(c->color.name(), c->color);
        cur = color->count() - 1;
    }
    color->setCurrentIndex(cur);
    QColor chosen = c->color;
    connect(color, &PopUp::activated, sheet, [&, color] {
        const QColor v = color->currentData().value<QColor>();
        if (v.isValid()) {
            chosen = v;
            return;
        }
        const QColor o = QColorDialog::getColor(chosen, this);
        if (o.isValid()) {
            chosen = o;
            color->addItem(o.name(), o);
            color->setCurrentIndex(color->count() - 1);
        }
    });
    form->addRow(tr("Color:"), color);
    if (c->subscribed()) {
        auto *url = new QLabel(c->url);
        url->setFont(Theme::font(11));
        url->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(tr("Subscribed to:"), url);
        auto *last = new QLabel(c->refreshed.isValid() ? QLocale().toString(c->refreshed, QLocale::ShortFormat) : tr("Never"));
        last->setFont(Theme::font(11));
        form->addRow(tr("Last updated:"), last);
    }
    auto *count = new QLabel(tr("%n event(s)", nullptr, int(c->events.size())));
    count->setFont(Theme::font(11));
    form->addRow(QString(), count);
    v->addLayout(form);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *ok = new QPushButton(tr("OK"));
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    v->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
    connect(ok, &QPushButton::clicked, sheet, [sheet] { sheet->done(1); });
    name->setFocus();
    name->selectAll();
    const int r = sheet->exec();
    const QString newName = name->text().trimmed();
    sheet->deleteLater();
    if (r == 1 && !newName.isEmpty())
        Store::instance().updateCalendar(id, newName, chosen);
}

void ICalWindow::subscribe()
{
    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    auto *title = new QLabel(tr("Enter the URL of the calendar you want to subscribe to."));
    title->setFont(Theme::font(13, true));
    v->addWidget(title);
    auto *form = new QFormLayout;
    auto *url = new QLineEdit;
    url->setPlaceholderText(QStringLiteral("webcal://"));
    url->setMinimumWidth(360);
    form->addRow(tr("Calendar URL:"), url);
    v->addLayout(form);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *ok = new QPushButton(tr("Subscribe"));
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    v->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
    connect(ok, &QPushButton::clicked, sheet, [sheet] { sheet->done(1); });
    url->setFocus();
    const int r = sheet->exec();
    const QString u = url->text().trimmed();
    sheet->deleteLater();
    if (r != 1 || u.isEmpty())
        return;
    const QUrl parsed(u);
    if (!parsed.isValid() || parsed.host().isEmpty()) {
        alert(this, tr("The URL “%1” is not valid.").arg(u), tr("Check the address and try again."), {tr("OK")});
        return;
    }
    const int n = int(Store::instance().calendars().size());
    Store::instance().addCalendar(parsed.host(), Store::palette().value(n % Store::palette().size()), u);
}

void ICalWindow::importFile()
{
    const QString file = Aqua::getOpenFileName(this, tr("Import"), QDir::homePath(), tr("Calendar files (*.ics *.ical *.ifb);;All Files (*)"));
    if (file.isEmpty())
        return;
    QString cal = selectedCalendar();
    const Calendar *c = Store::instance().calendar(cal);
    if (!c || c->subscribed()) {
        QFile f(file);
        QString name;
        QColor color;
        if (f.open(QIODevice::ReadOnly))
            Ics::parse(f.readAll(), &name, &color);
        if (name.isEmpty())
            name = QFileInfo(file).completeBaseName();
        cal = Store::instance().addCalendar(name, color.isValid() ? color : Store::palette()[int(Store::instance().calendars().size()) % 7]);
    }
    QString err;
    const int n = Store::instance().import(file, cal, &err);
    if (n < 0)
        alert(this, tr("The file couldn't be imported."), err, {tr("OK")});
}

void ICalWindow::exportCalendar()
{
    QString id = selectedCalendar();
    if (id.isEmpty() && !Store::instance().calendars().isEmpty())
        id = Store::instance().calendars().first().id;
    const Calendar *c = Store::instance().calendar(id);
    if (!c)
        return;
    const QString file = Aqua::getSaveFileName(this, tr("Export"), QDir::home().filePath(c->name + QStringLiteral(".ics")),
                                                      tr("Calendar files (*.ics)"));
    if (!file.isEmpty() && !Store::instance().exportCalendar(id, file))
        alert(this, tr("The calendar couldn't be exported."), file, {tr("OK")});
}

void ICalWindow::goToDate()
{
    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    auto *row = new QHBoxLayout;
    row->addWidget(new QLabel(tr("Date:")));
    auto *date = new QDateEdit(m_date);
    date->setCalendarPopup(true);
    row->addWidget(date);
    v->addLayout(row);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *ok = new QPushButton(tr("Show"));
    ok->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(ok);
    v->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
    connect(ok, &QPushButton::clicked, sheet, [sheet] { sheet->done(1); });
    const int r = sheet->exec();
    const QDate d = date->date();
    sheet->deleteLater();
    if (r == 1)
        setDate(d);
}

void ICalWindow::print()
{
    QPrinter printer(QPrinter::HighResolution);
    printer.setPageOrientation(QPageLayout::Landscape);
    QPrintDialog dlg(&printer, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    QWidget *w = m_stack->currentWidget();
    const QImage img = w->grab().toImage();
    QPainter p(&printer);
    const QRect page = printer.pageLayout().paintRectPixels(printer.resolution());
    QSize s = img.size();
    s.scale(page.size(), Qt::KeepAspectRatio);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRect(QPoint(0, 0), s), img);
}

void ICalWindow::showPrefs()
{
    static QPointer<Panel> panel;
    if (panel) {
        panel->show();
        panel->raise();
        return;
    }
    panel = new Panel(nullptr, false);
    panel->setTitle(tr("General"));
    auto *body = new QWidget;
    auto *f = new QFormLayout(body);
    f->setContentsMargins(24, 18, 24, 18);
    f->setLabelAlignment(Qt::AlignRight);
    QLocale loc;
    auto changed = [] { emit Store::instance().changed(); };
    auto *days = new PopUp;
    days->setItems({QStringLiteral("5"), QStringLiteral("7")});
    days->setCurrentIndex(Prefs::daysPerWeek() == 5 ? 0 : 1);
    connect(days, &PopUp::activated, panel, [this, changed](int i) {
        QSettings().setValue(QStringLiteral("DaysPerWeek"), i == 0 ? 5 : 7);
        changed();
        setDate(m_date);
    });
    f->addRow(tr("Days per week:"), days);
    auto *start = new PopUp;
    for (int d = 1; d <= 7; ++d)
        start->addItem(loc.dayName(d), d);
    start->setCurrentIndex(start->findData(Prefs::weekStart()));
    connect(start, &PopUp::activated, panel, [this, start, changed] {
        QSettings().setValue(QStringLiteral("WeekStart"), start->currentData());
        changed();
        setDate(m_date);
    });
    f->addRow(tr("Start week on:"), start);
    auto hours = [&loc](PopUp *p) {
        for (int h = 0; h <= 24; ++h)
            p->addItem(h == 24 ? QObject::tr("Midnight") : loc.toString(QTime(h, 0), shortTimeFormat()), h);
    };
    auto *ds = new PopUp, *de = new PopUp;
    hours(ds);
    hours(de);
    ds->setCurrentIndex(Prefs::dayStart());
    de->setCurrentIndex(Prefs::dayEnd());
    auto *dayRow = new QHBoxLayout;
    dayRow->addWidget(ds);
    dayRow->addWidget(new QLabel(tr("and ends at:")));
    dayRow->addWidget(de);
    dayRow->addStretch();
    f->addRow(tr("Day starts at:"), dayRow);
    connect(ds, &PopUp::activated, panel, [ds, changed] {
        QSettings().setValue(QStringLiteral("DayStart"), ds->currentData());
        changed();
    });
    connect(de, &PopUp::activated, panel, [de, changed] {
        QSettings().setValue(QStringLiteral("DayEnd"), de->currentData());
        changed();
    });
    auto *shown = new PopUp;
    for (int h : {6, 8, 10, 12, 14, 16, 18, 20, 22, 24})
        shown->addItem(QString::number(h), h);
    shown->setCurrentIndex(shown->findData(Prefs::hoursShown()));
    connect(shown, &PopUp::activated, panel, [this, shown] {
        QSettings().setValue(QStringLiteral("HoursShown"), shown->currentData());
        m_day->refresh();
        m_week->refresh();
        QResizeEvent ev(m_week->size(), m_week->size());
        QApplication::sendEvent(m_week, &ev);
        QApplication::sendEvent(m_day, &ev);
    });
    auto *shownRow = new QHBoxLayout;
    shownRow->addWidget(shown);
    shownRow->addWidget(new QLabel(tr("hours at a time")));
    shownRow->addStretch();
    f->addRow(tr("Show:"), shownRow);
    auto *def = new PopUp;
    for (const Calendar &c : Store::instance().calendars())
        if (!c.subscribed())
            def->addItem(c.name, c.id);
    def->setCurrentIndex(qMax(0, def->findData(Store::instance().defaultCalendar())));
    connect(def, &PopUp::activated, panel, [def] { QSettings().setValue(QStringLiteral("DefaultCalendar"), def->currentData()); });
    f->addRow(tr("Default Calendar:"), def);
    auto *timeMonth = new QCheckBox(tr("Show time in month view"));
    timeMonth->setChecked(Prefs::timeInMonth());
    connect(timeMonth, &QCheckBox::toggled, panel, [changed](bool on) {
        QSettings().setValue(QStringLiteral("TimeInMonth"), on);
        changed();
    });
    f->addRow(QString(), timeMonth);
    auto *alarmsOff = new QCheckBox(tr("Turn off all alarms"));
    alarmsOff->setChecked(QSettings().value(QStringLiteral("AlarmsOff"), false).toBool());
    connect(alarmsOff, &QCheckBox::toggled, panel, [](bool on) { QSettings().setValue(QStringLiteral("AlarmsOff"), on); });
    f->addRow(QString(), alarmsOff);
    panel->setCentralWidget(body);
    panel->resize(470, 300);
    panel->show();
}

void ICalWindow::devShow(const QString &what)
{
    if (what == QLatin1String("day"))
        setMode(Day);
    else if (what == QLatin1String("week"))
        setMode(Week);
    else if (what == QLatin1String("month"))
        setMode(Month);
    else if (what == QLatin1String("prefs"))
        showPrefs();
    else if (what.startsWith(QLatin1String("date:")))
        setDate(QDate::fromString(what.mid(5), Qt::ISODate));
    else if (what.startsWith(QLatin1String("search:")))
        m_search->setFocus(), search(what.mid(7));
    else if (what == QLatin1String("inspect")) {
        const QList<Occurrence> occ = Store::instance().occurrences(QDateTime(m_date, QTime(0, 0)), QDateTime(m_date.addDays(7), QTime(0, 0)));
        for (const Occurrence &o : occ)
            if (!o.event->allDay) {
                ViewEvents::instance().select(o);
                showInspector(o, QRect(mapToGlobal(QPoint(width() / 2, 200)), QSize(1, 1)));
                break;
            }
    }
}

void EventInspector::open(const Occurrence &o, const QRect &near, QWidget *parent)
{
    static QPointer<EventInspector> current;
    if (current)
        current->close();
    auto *w = new EventInspector(o, parent);
    current = w;
    w->adjustSize();
    const QRect avail = parent->screen() ? parent->screen()->availableGeometry() : QRect(0, 0, 1600, 1000);
    QPoint pos(near.right() + 12, near.top() - 40);
    if (pos.x() + w->width() > avail.right())
        pos.setX(near.left() - w->width() - 12);
    pos.setX(qBound(avail.left(), pos.x(), avail.right() - w->width()));
    pos.setY(qBound(avail.top(), pos.y(), avail.bottom() - w->height()));
    w->move(pos);
    w->show();
    w->raise();
    w->activateWindow();
    w->m_title->setFocus();
    w->m_title->selectAll();
}

EventInspector::EventInspector(const Occurrence &o, QWidget *parent)
    : Panel(parent, true)
    , m_occ(o)
{
    setAttribute(Qt::WA_DeleteOnClose);
    const Event *e = Store::instance().event(o.uid);
    const Calendar *cal = e ? Store::instance().calendar(e->calendar) : nullptr;
    m_readOnly = cal && cal->subscribed();
    setTitle(tr("Info"));
    auto *body = new QWidget;
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(14, 10, 14, 12);
    v->setSpacing(6);
    m_title = new QLineEdit(e ? e->summary : QString());
    m_title->setFont(Theme::font(14, true));
    m_title->setFrame(false);
    m_title->setPlaceholderText(tr("New Event"));
    v->addWidget(m_title);
    m_location = new QLineEdit(e ? e->location : QString());
    m_location->setPlaceholderText(tr("location"));
    m_location->setFrame(false);
    m_location->setFont(Theme::font(11));
    v->addWidget(m_location);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    v->addWidget(line);

    auto *f = new QFormLayout;
    f->setLabelAlignment(Qt::AlignRight);
    f->setHorizontalSpacing(8);
    f->setVerticalSpacing(5);
    auto label = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setFont(Theme::font(11));
        QPalette p = l->palette();
        p.setColor(QPalette::WindowText, Theme::c().secondaryText);
        l->setPalette(p);
        return l;
    };
    m_allDay = new QCheckBox;
    m_allDay->setChecked(e && e->allDay);
    f->addRow(label(tr("all-day:")), m_allDay);
    m_from = new QDateTimeEdit(o.start);
    m_to = new QDateTimeEdit(e && e->allDay ? o.end.addDays(-1) : o.end);
    for (QDateTimeEdit *d : {m_from, m_to}) {
        d->setCalendarPopup(true);
        d->setFont(Theme::font(11));
    }
    f->addRow(label(tr("from:")), m_from);
    f->addRow(label(tr("to:")), m_to);
    auto syncAllDay = [this] {
        const QString date = QLocale().dateFormat(QLocale::ShortFormat);
        const QString fmt = m_allDay->isChecked() ? date : date + QLatin1Char(' ') + shortTimeFormat();
        m_from->setDisplayFormat(fmt);
        m_to->setDisplayFormat(fmt);
    };
    syncAllDay();
    connect(m_allDay, &QCheckBox::toggled, this, syncAllDay);
    connect(m_from, &QDateTimeEdit::dateTimeChanged, this, [this, e, o](const QDateTime &dt) {
        const qint64 dur = e ? (e->allDay ? o.start.secsTo(o.end) - 86400 : o.start.secsTo(o.end)) : 3600;
        QSignalBlocker b(m_to);
        m_to->setDateTime(dt.addSecs(qMax<qint64>(0, dur)));
    });

    m_repeat = new PopUp(nullptr, PopUp::Small);
    m_repeat->setItems({tr("None"), tr("Every Day"), tr("Every Week"), tr("Every Month"), tr("Every Year")});
    m_repeat->setCurrentIndex(e ? int(e->rule.freq) : 0);
    f->addRow(label(tr("repeat:")), m_repeat);
    auto *endRow = new QHBoxLayout;
    m_end = new PopUp(nullptr, PopUp::Small);
    m_end->setItems({tr("Never"), tr("After"), tr("On Date")});
    m_count = new QSpinBox;
    m_count->setRange(1, 999);
    m_count->setSuffix(tr(" times"));
    m_until = new QDateTimeEdit(QDateTime(o.start.date().addMonths(1), QTime(0, 0)));
    m_until->setDisplayFormat(QLocale().dateFormat(QLocale::ShortFormat));
    m_until->setCalendarPopup(true);
    endRow->addWidget(m_end);
    endRow->addWidget(m_count);
    endRow->addWidget(m_until);
    endRow->addStretch();
    if (e && e->rule.count > 0) {
        m_end->setCurrentIndex(1);
        m_count->setValue(e->rule.count);
    } else if (e && e->rule.until.isValid()) {
        m_end->setCurrentIndex(2);
        m_until->setDate(e->rule.until);
    }
    auto *endLabel = label(tr("end:"));
    f->addRow(endLabel, endRow);
    auto syncRepeat = [this, endLabel] {
        const bool rep = m_repeat->currentIndex() > 0;
        endLabel->setVisible(rep);
        m_end->setVisible(rep);
        m_count->setVisible(rep && m_end->currentIndex() == 1);
        m_until->setVisible(rep && m_end->currentIndex() == 2);
        adjustSize();
    };
    connect(m_repeat, &PopUp::activated, this, syncRepeat);
    connect(m_end, &PopUp::activated, this, syncRepeat);

    m_calendar = new PopUp(nullptr, PopUp::Small);
    for (const Calendar &c : Store::instance().calendars())
        if (!c.subscribed() || c.id == (e ? e->calendar : QString()))
            m_calendar->addItem(c.name, c.id);
    m_calendar->setCurrentIndex(qMax(0, m_calendar->findData(e ? e->calendar : QString())));
    f->addRow(label(tr("calendar:")), m_calendar);
    m_alarm = new PopUp(nullptr, PopUp::Small);
    const QList<int> alarms{-1, 0, 5, 15, 30, 60, 120, 1440, 2880};
    for (int a : alarms) {
        QString t = a < 0 ? tr("None") : a == 0 ? tr("Message at time of event") : a < 60 ? tr("Message %1 minutes before").arg(a)
                                                                         : a < 1440 ? tr("Message %n hour(s) before", nullptr, a / 60)
                                                                                    : tr("Message %n day(s) before", nullptr, a / 1440);
        m_alarm->addItem(t, a);
    }
    if (e && !alarms.contains(e->alarm))
        m_alarm->addItem(tr("Message %1 minutes before").arg(e->alarm), e->alarm);
    m_alarm->setCurrentIndex(qMax(0, m_alarm->findData(e ? e->alarm : -1)));
    f->addRow(label(tr("alarm:")), m_alarm);
    m_url = new QLineEdit(e ? e->url : QString());
    m_url->setPlaceholderText(tr("None"));
    m_url->setFont(Theme::font(11));
    f->addRow(label(tr("url:")), m_url);
    m_notes = new QPlainTextEdit(e ? e->notes : QString());
    m_notes->setPlaceholderText(tr("None"));
    m_notes->setFont(Theme::font(11));
    m_notes->setFixedHeight(64);
    f->addRow(label(tr("note:")), m_notes);
    v->addLayout(f);

    auto *buttons = new QHBoxLayout;
    auto *del = new QPushButton(tr("Delete"));
    auto *done = new QPushButton(tr("Done"));
    done->setDefault(true);
    buttons->addWidget(del);
    buttons->addStretch();
    buttons->addWidget(done);
    v->addLayout(buttons);
    setCentralWidget(body);
    connect(done, &QPushButton::clicked, this, &QWidget::close);
    connect(m_title, &QLineEdit::returnPressed, this, &QWidget::close);
    connect(del, &QPushButton::clicked, this, [this] {
        m_deleted = true;
        close();
        ViewEvents::instance().select(m_occ);
        if (auto *w = ICalWindow::instance())
            QMetaObject::invokeMethod(w, [] { emit ViewEvents::instance().deleteRequested(); }, Qt::QueuedConnection);
    });
    if (m_readOnly) {
        for (QWidget *w : body->findChildren<QWidget *>())
            if (w != done && !qobject_cast<QLabel *>(w))
                w->setEnabled(false);
        del->hide();
    }
    syncRepeat();
    setFixedWidth(330);
}

void EventInspector::closeEvent(QCloseEvent *e)
{
    if (!m_deleted && !m_readOnly)
        apply();
    Panel::closeEvent(e);
    if (QWidget *p = parentWidget(); p && e->isAccepted())
        QTimer::singleShot(0, p->window(), [w = QPointer<QWidget>(p->window())] {
            if (w && w->isVisible() && !QApplication::activeModalWidget())
                w->activateWindow();
        });
}

void EventInspector::apply()
{
    const Event *src = Store::instance().event(m_occ.uid);
    if (!src)
        return;
    Event e = *src;
    e.summary = m_title->text().isEmpty() ? tr("New Event") : m_title->text();
    e.location = m_location->text();
    e.url = m_url->text().trimmed();
    e.notes = m_notes->toPlainText();
    e.alarm = m_alarm->currentData().toInt();
    e.calendar = m_calendar->currentData().toString();
    const bool allDay = m_allDay->isChecked();
    QDateTime from = m_from->dateTime(), to = m_to->dateTime();
    if (allDay) {
        from = QDateTime(from.date(), QTime(0, 0));
        to = QDateTime(qMax(to.date(), from.date()).addDays(1), QTime(0, 0));
    } else {
        if (e.allDay && from.time() == QTime(0, 0) && to.date() == from.date()) {
            from.setTime(QTime(9, 0));
            to = from.addSecs(3600);
        }
        if (to <= from)
            to = from.addSecs(3600);
    }
    const qint64 shift = m_occ.start.secsTo(from);
    if (e.rule.isSet() && m_occ.original.isValid() && m_occ.start != e.start) {
        e.start = e.start.addSecs(shift);
        e.end = e.start.addSecs(from.secsTo(to));
    } else {
        e.start = from;
        e.end = to;
    }
    e.allDay = allDay;
    const Recurrence::Freq freq = Recurrence::Freq(m_repeat->currentIndex());
    if (freq != e.rule.freq) {
        e.rule = Recurrence();
        e.rule.freq = freq;
    }
    if (freq != Recurrence::None) {
        e.rule.count = m_end->currentIndex() == 1 ? m_count->value() : 0;
        e.rule.until = m_end->currentIndex() == 2 ? m_until->date() : QDate();
    }
    Store::instance().updateEvent(e);
    Occurrence n = m_occ;
    n.original = e.rule.isSet() ? m_occ.original.addSecs(shift) : e.start;
    ViewEvents::instance().select(n);
}

static void notify(const QString &title, const QString &body, const QString &icon)
{
#ifdef HAVE_DBUS
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    m << appTitle() << uint(0) << icon << title << body << QStringList() << QVariantMap() << int(-1);
    if (QDBusConnection::sessionBus().send(m))
        return;
#endif
    QProcess::startDetached(QStringLiteral("notify-send"), {QStringLiteral("-a"), appTitle(), QStringLiteral("-i"), icon, title, body});
}

Helper::Helper()
{
    m_last = QDateTime::currentDateTime();
    auto *watch = new QFileSystemWatcher({Store::directory()}, this);
    auto *debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(400);
    connect(watch, &QFileSystemWatcher::directoryChanged, debounce, qOverload<>(&QTimer::start));
    connect(debounce, &QTimer::timeout, this, [] { Store::instance().load(); });
    auto *t = new QTimer(this);
    t->setInterval(15000);
    connect(t, &QTimer::timeout, this, &Helper::check);
    connect(t, &QTimer::timeout, this, [] {
        static QDate shown = QDate::currentDate();
        static bool style = DateIcon::mojaveStyle();
        const bool nowStyle = DateIcon::mojaveStyle();
        if (QDate::currentDate() != shown || nowStyle != style) {
            shown = QDate::currentDate();
            style = nowStyle;
            DateIcon::updateLauncher();
        }
    });
    t->start();
    DateIcon::updateLauncher();
    scheduleMidnight();
}

void Helper::scheduleMidnight()
{
    const QDateTime now = QDateTime::currentDateTime();
    const QDateTime next(now.date().addDays(1), QTime(0, 0, 5));
    QTimer::singleShot(qMin<qint64>(now.msecsTo(next), 3600 * 1000), this, [this] {
        DateIcon::updateLauncher();
        scheduleMidnight();
    });
}

void Helper::check()
{
    const QDateTime now = QDateTime::currentDateTime();
    QSettings s;
    s.sync();
    if (s.value(QStringLiteral("AlarmsOff"), false).toBool()) {
        m_last = now;
        return;
    }
    const QList<Occurrence> occ = Store::instance().occurrences(m_last.addSecs(-60), now.addDays(3), false);
    for (const Occurrence &o : occ) {
        if (!o.event || o.event->alarm < 0)
            continue;
        const QDateTime trigger = o.start.addSecs(-60 * qint64(o.event->alarm));
        if (trigger > m_last && trigger <= now)
            fire(o);
    }
    m_last = now;
}

void Helper::fire(const Occurrence &o)
{
    QLocale loc;
    QString when = o.event->allDay ? loc.toString(o.start.date(), QLocale::LongFormat)
                                   : loc.toString(o.start.date(), QLocale::ShortFormat) + QStringLiteral(" ") + timeText(o.start.time())
                                         + QStringLiteral(" – ") + timeText(o.end.time());
    if (!o.event->location.isEmpty())
        when += QLatin1Char('\n') + o.event->location;
    QString icon;
    DateIcon::updateLauncher(&icon);
    notify(o.event->summary, when, icon);

    auto *panel = new Panel(nullptr, true);
    panel->setAttribute(Qt::WA_DeleteOnClose);
    panel->setTitle(tr("%1 Alarm").arg(appTitle()));
    auto *body = new QWidget;
    auto *h = new QHBoxLayout(body);
    h->setContentsMargins(14, 12, 14, 12);
    auto *pic = new QLabel;
    pic->setPixmap(QPixmap::fromImage(DateIcon::draw(o.start.date(), 64)));
    pic->setAlignment(Qt::AlignTop);
    h->addWidget(pic);
    auto *v = new QVBoxLayout;
    auto *t = new QLabel(o.event->summary);
    t->setFont(Theme::font(13, true));
    t->setWordWrap(true);
    v->addWidget(t);
    auto *w = new QLabel(when);
    w->setFont(Theme::font(11));
    w->setWordWrap(true);
    v->addWidget(w);
    v->addStretch();
    auto *buttons = new QHBoxLayout;
    auto *snooze = new PopUp(nullptr, PopUp::Small);
    snooze->setItems({tr("5 minutes"), tr("10 minutes"), tr("15 minutes"), tr("1 hour"), tr("1 day")});
    auto *snoozeBtn = new QPushButton(tr("Snooze"));
    auto *close = new QPushButton(tr("Close"));
    close->setDefault(true);
    buttons->addWidget(snooze);
    buttons->addWidget(snoozeBtn);
    buttons->addStretch();
    buttons->addWidget(close);
    v->addLayout(buttons);
    h->addLayout(v, 1);
    panel->setCentralWidget(body);
    panel->resize(380, 150);
    connect(close, &QPushButton::clicked, panel, &QWidget::close);
    const Occurrence copy = o;
    connect(snoozeBtn, &QPushButton::clicked, panel, [this, panel, snooze, copy] {
        static const int mins[] = {5, 10, 15, 60, 1440};
        const QString uid = copy.uid;
        const QDateTime original = copy.original;
        QTimer::singleShot(mins[snooze->currentIndex()] * 60 * 1000, this, [this, uid, original] {
            for (const Occurrence &o : Store::instance().occurrences(original.addSecs(-1), original.addDays(1), false))
                if (o.uid == uid && o.original == original) {
                    fire(o);
                    break;
                }
        });
        panel->close();
    });
    panel->show();
    panel->raise();
    QApplication::beep();
}

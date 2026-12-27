#include "Account.h"
#include "Compose.h"
#include "Notes.h"
#include "Paper.h"
#include "Store.h"

#include "AquaApp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAction>
#include <QActionGroup>
#include <QMouseEvent>
#include <QPainter>
#include <QApplication>
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLocale>
#include <QMenu>
#include <QScrollBar>
#include <QSettings>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItem>
#include <QStandardItemModel>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QTimer>
#include <QTreeWidget>

using namespace Aqua;

static const int IdRole = Qt::UserRole;
static const int SortRole = Qt::UserRole + 1;
static const int BoxRole = Qt::UserRole + 3;
static const int UidRole = Qt::UserRole + 4;
static const int SnippetRole = Qt::UserRole + 5;

enum Column { ColStatus, ColFlag, ColFrom, ColSubject, ColClip, ColDate };

static const char *const kRoles[] = {"inbox", "drafts", "sent", "trash", "junk"};

static bool isStandardRole(const QString &role)
{
    for (const char *r : kRoles)
        if (role == QLatin1String(r))
            return true;
    return false;
}

static QString roleTitle(const QString &role)
{
    if (role == QLatin1String("inbox"))
        return MailWindow::tr("Inbox");
    if (role == QLatin1String("drafts"))
        return MailWindow::tr("Drafts");
    if (role == QLatin1String("sent"))
        return MailWindow::tr("Sent");
    if (role == QLatin1String("trash"))
        return MailWindow::tr("Trash");
    if (role == QLatin1String("junk"))
        return MailWindow::tr("Junk");
    return role;
}

static QString listDate(const QDateTime &utc)
{
    const QDateTime d = utc.toLocalTime();
    const QString time = NotesUi::shortTime(d.time());
    if (d.date() == QDate::currentDate())
        return time;
    if (d.date() == QDate::currentDate().addDays(-1))
        return MailWindow::tr("Yesterday");
    return QLocale().toString(d.date(), QLocale::ShortFormat);
}

static QString subjectKey(QString s)
{
    static const QRegularExpression prefix(QStringLiteral("^\\s*((re|fwd?|aw|wg|sv|antw)\\s*(\\[\\d+\\])?\\s*:\\s*)+"),
                                           QRegularExpression::CaseInsensitiveOption);
    return s.remove(prefix).toLower();
}

static QString names(const QList<Mime::Address> &list, bool full)
{
    QStringList out;
    for (const Mime::Address &a : list)
        out << (full ? a.display() : a.shortName());
    return out.join(QStringLiteral(", "));
}

namespace {
class MessageItem : public QTreeWidgetItem {
public:
    bool operator<(const QTreeWidgetItem &o) const override
    {
        const int col = treeWidget() ? treeWidget()->sortColumn() : ColDate;
        const QVariant a = data(col, SortRole), b = o.data(col, SortRole);
        if (a.isValid() && b.isValid() && a != b)
            return QVariant::compare(a, b) == QPartialOrdering::Less;
        return data(ColDate, SortRole).toDateTime() < o.data(ColDate, SortRole).toDateTime();
    }
};

class MessageDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QSize s = QStyledItemDelegate::sizeHint(opt, idx);
        s.setHeight(qMax(s.height(), 19));
        return s;
    }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        QStyleOptionViewItem o(opt);
        o.state &= ~QStyle::State_HasFocus;
        if (idx.column() <= ColFlag || idx.column() == ColClip)
            o.decorationAlignment = Qt::AlignCenter;
        QStyledItemDelegate::paint(p, o, idx);
    }
};

class MavericksMessageDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override { return QSize(200, 76); }
    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &idx) const override
    {
        const QModelIndex row = idx.siblingAtColumn(ColStatus);
        auto text = [&](int c) { return idx.siblingAtColumn(c).data().toString(); };
        const bool sel = opt.state & QStyle::State_Selected;
        const bool active = opt.state & QStyle::State_Active;
        const bool dark = Theme::dark();
        const bool mojave = Theme::mojave();
        const QRect r = opt.rect;
        p->save();
        if (sel)
            p->fillRect(r, active ? QColor(53, 117, 222) : (dark ? QColor(80, 80, 80) : QColor(212, 212, 212)));
        else
            p->fillRect(r, opt.palette.base());
        const QColor fg = sel && active ? Qt::white : opt.palette.color(QPalette::Text);
        const QColor dim = sel && active ? QColor(255, 255, 255, 210) : (dark ? QColor(150, 150, 150) : QColor(128, 128, 128));
        const bool unread = row.data(SortRole).toInt() == 3;
        if (unread) {
            p->setRenderHint(QPainter::Antialiasing);
            p->setPen(Qt::NoPen);
            p->setBrush(sel && active ? QColor(Qt::white) : QColor(66, 140, 242));
            p->drawEllipse(QPointF(r.left() + 11, r.top() + 15), 4, 4);
        }
        const int x = r.left() + 22, w = r.width() - 32;
        QFont bold = Theme::font(13, true), plain = Theme::font(12), small = Theme::font(11);
        p->setFont(small);
        const QString date = text(ColDate);
        const int dw = QFontMetrics(small).horizontalAdvance(date);
        p->setPen(sel && active ? fg : QColor(66, 140, 242));
        if (dark && !(sel && active))
            p->setPen(QColor(110, 170, 250));
        if (mojave)
            p->setPen(sel && active ? fg : dim);
        p->drawText(QRect(x + w - dw, r.top() + 6, dw, 18), Qt::AlignRight | Qt::AlignVCenter, date);
        int right = x + w - dw - 6;
        for (int c : {ColFlag, ColClip}) {
            const QIcon ic = idx.siblingAtColumn(c).data(Qt::DecorationRole).value<QIcon>();
            if (ic.isNull())
                continue;
            ic.paint(p, QRect(right - 14, r.top() + 8, 14, 14));
            right -= 18;
        }
        p->setFont(bold);
        p->setPen(fg);
        p->drawText(QRect(x, r.top() + 5, right - x, 20), Qt::AlignLeft | Qt::AlignVCenter,
                    QFontMetrics(bold).elidedText(text(ColFrom), Qt::ElideRight, right - x));
        p->setFont(plain);
        p->drawText(QRect(x, r.top() + 24, w, 17), Qt::AlignLeft | Qt::AlignVCenter,
                    QFontMetrics(plain).elidedText(text(ColSubject), Qt::ElideRight, w));
        p->setPen(dim);
        {
            QString snip = idx.siblingAtColumn(ColSubject).data(SnippetRole).toString();
            if (snip.isEmpty())
                snip = idx.siblingAtColumn(ColFrom).data(Qt::ToolTipRole).toString();
            const QFontMetrics fm(plain);
            int cut = snip.size();
            while (cut > 0 && fm.horizontalAdvance(snip.left(cut)) > w)
                cut = snip.lastIndexOf(QLatin1Char(' '), cut - 1) > 0 ? snip.lastIndexOf(QLatin1Char(' '), cut - 1) : cut - 1;
            const QString l1 = snip.left(cut), l2 = snip.mid(cut).trimmed();
            p->drawText(QRect(x, r.top() + 40, w, 16), Qt::AlignLeft | Qt::AlignVCenter, l1);
            p->drawText(QRect(x, r.top() + 55, w, 16), Qt::AlignLeft | Qt::AlignVCenter, fm.elidedText(l2, Qt::ElideRight, w));
        }
        if (!sel) {
            p->setPen(dark ? QColor(60, 60, 60) : QColor(222, 222, 222));
            p->drawLine(QPointF(x, r.bottom() + 0.5), QPointF(r.right(), r.bottom() + 0.5));
        }
        p->restore();
    }
};

class SortBar : public QWidget {
public:
    QTreeWidget *list = nullptr;
    explicit SortBar(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setFixedHeight(19);
        setCursor(Qt::ArrowCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const bool dark = Theme::dark();
        p.fillRect(rect(), dark ? QColor(44, 44, 44) : QColor(247, 247, 247));
        p.fillRect(QRect(0, height() - 1, width(), 1), dark ? QColor(30, 30, 30) : QColor(222, 222, 222));
        const int col = list ? list->header()->sortIndicatorSection() : ColDate;
        const QString name = col == ColFrom ? tr("From") : col == ColSubject ? tr("Subject") : col == ColFlag ? tr("Flags") : tr("Date");
        QFont f = Theme::font(11, true);
        p.setFont(f);
        p.setPen(dark ? QColor(170, 170, 170) : QColor(110, 110, 110));
        const QString t = tr("Sort by %1").arg(name);
        const int w = QFontMetrics(f).horizontalAdvance(t);
        p.drawText(QRect(9, 0, w + 2, height() - 1), Qt::AlignLeft | Qt::AlignVCenter, t);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(p.pen().color().isValid() ? (dark ? QColor(170, 170, 170) : QColor(110, 110, 110)) : Qt::gray);
        const QPointF a(13 + w, height() / 2.0);
        p.drawPolygon(QPolygonF{a + QPointF(-3, -1.5), a + QPointF(3, -1.5), a + QPointF(0, 2)});
    }
    void mousePressEvent(QMouseEvent *) override
    {
        if (!list)
            return;
        QMenu menu(this);
        QHeaderView *h = list->header();
        auto *g = new QActionGroup(&menu);
        const struct {
            int col;
            const char *t;
        } by[] = {{ColDate, "Date"}, {ColFrom, "From"}, {ColSubject, "Subject"}, {ColFlag, "Flags"}};
        for (const auto &b : by) {
            QAction *a = menu.addAction(tr(b.t));
            a->setCheckable(true);
            a->setChecked(h->sortIndicatorSection() == b.col);
            g->addAction(a);
            const int col = b.col;
            connect(a, &QAction::triggered, this, [this, col] {
                const Qt::SortOrder o = col == ColDate || col == ColFlag ? Qt::DescendingOrder : Qt::AscendingOrder;
                list->sortItems(col, o);
                list->header()->setSortIndicator(col, o);
                update();
            });
        }
        menu.addSeparator();
        QAction *asc = menu.addAction(h->sortIndicatorOrder() == Qt::AscendingOrder ? tr("Descending") : tr("Ascending"));
        connect(asc, &QAction::triggered, this, [this, h] {
            const Qt::SortOrder o = h->sortIndicatorOrder() == Qt::AscendingOrder ? Qt::DescendingOrder : Qt::AscendingOrder;
            list->sortItems(h->sortIndicatorSection(), o);
            h->setSortIndicator(h->sortIndicatorSection(), o);
        });
        menu.exec(mapToGlobal(QPoint(4, height())));
    }
};

const MessageInfo *infoFor(Account *a, const QByteArray &raw, quint32 uid)
{
    Mailbox *m = a ? a->mailbox(raw) : nullptr;
    if (!m)
        return nullptr;
    auto it = m->messages.constFind(uid);
    return it == m->messages.cend() ? nullptr : &*it;
}

QString quoted(const QString &text)
{
    QStringList out;
    QString t = text;
    while (t.endsWith(QLatin1Char('\n')))
        t.chop(1);
    for (const QString &line : t.split(QLatin1Char('\n')))
        out << (line.startsWith(QLatin1Char('>')) ? QStringLiteral(">") : QStringLiteral("> ")) + line;
    return out.join(QLatin1Char('\n'));
}

ComposeWindow::Draft answer(const Mime::Message &m, int how, Account *account, bool fromSent)
{
    ComposeWindow::Draft d;
    if (account)
        d.account = account->id();
    const QString own = account ? account->info().email : QString();
    const QLocale en(QLocale::English);
    const QDateTime local = m.date.toLocalTime();
    const QString when = en.toString(local, Theme::mavericks() ? QStringLiteral("MMMM d, yyyy 'at' h:mm:ss AP t")
                                                               : QStringLiteral("MMMM d, yyyy h:mm:ss AP t"));
    const QString said = en.toString(local, QStringLiteral("MMM d, yyyy, 'at' h:mm AP"));
    if (how == 2) {
        QString s = m.subject;
        if (!s.startsWith(QLatin1String("Fwd:"), Qt::CaseInsensitive))
            s = QStringLiteral("Fwd: ") + s;
        d.subject = s;
        QStringList head;
        head << MailWindow::tr("From: %1").arg(m.from.display());
        head << MailWindow::tr("Date: %1").arg(when);
        if (!m.to.isEmpty())
            head << MailWindow::tr("To: %1").arg(names(m.to, true));
        if (!m.cc.isEmpty())
            head << MailWindow::tr("Cc: %1").arg(names(m.cc, true));
        head << MailWindow::tr("Subject: %1").arg(m.subject);
        d.body = QStringLiteral("\n\n") + MailWindow::tr("Begin forwarded message:") + QStringLiteral("\n\n") + head.join(QLatin1Char('\n'))
            + QStringLiteral("\n\n") + m.text;
        d.attachments = m.attachments;
        return d;
    }
    QList<Mime::Address> to = fromSent ? m.to : (m.replyTo.isEmpty() ? QList<Mime::Address>{m.from} : m.replyTo);
    QList<Mime::Address> cc;
    if (how == 1) {
        QSet<QString> seen;
        for (const Mime::Address &a : to)
            seen.insert(a.email.toLower());
        seen.insert(own.toLower());
        for (const auto *list : {&m.to, &m.cc})
            for (const Mime::Address &a : *list)
                if (!a.email.isEmpty() && !seen.contains(a.email.toLower())) {
                    seen.insert(a.email.toLower());
                    cc << a;
                }
        if (fromSent)
            cc.clear();
    }
    d.to = names(to, true);
    d.cc = names(cc, true);
    QString s = m.subject;
    if (!s.startsWith(QLatin1String("Re:"), Qt::CaseInsensitive))
        s = QStringLiteral("Re: ") + s;
    d.subject = s;
    d.inReplyTo = m.messageId;
    d.references = (m.references + ' ' + m.messageId).trimmed();
    d.body = QStringLiteral("\n\n") + MailWindow::tr("On %1, %2 wrote:").arg(said, m.from.display()) + QStringLiteral("\n\n")
        + quoted(m.text);
    return d;
}

ComposeWindow::Draft fromDraft(const Mime::Message &m, Account *account)
{
    ComposeWindow::Draft d;
    if (account)
        d.account = account->id();
    d.to = names(m.to, true);
    d.cc = names(m.cc, true);
    d.subject = m.subject;
    d.body = m.text;
    d.attachments = m.attachments;
    d.inReplyTo = m.inReplyTo;
    d.references = m.references;
    return d;
}

class MessageWindow : public Window {
public:
    MessageWindow(const Mime::Message &m, const QString &account, bool sent)
        : m_msg(m), m_account(account), m_sent(sent)
    {
        setAttribute(Qt::WA_DeleteOnClose);
        setTitle(m.subject.isEmpty() ? MailWindow::tr("(No Subject)") : m.subject);
        QHBoxLayout *tl = titleBar()->toolbarLayout();
        tl->addWidget(NotesUi::toolGroup({QStringLiteral("reply"), QStringLiteral("replyall"), QStringLiteral("forward")},
                                         {MailWindow::tr("Reply"), MailWindow::tr("Reply All"), MailWindow::tr("Forward")}, this,
                                         {[this] { respond(0); }, [this] { respond(1); }, [this] { respond(2); }}));
        tl->addStretch();
        titleBar()->setToolbarVisible(true);
        auto *view = new MessageView;
        view->showMessage(m, sent);
        setCentralWidget(view);
        QMenuBar *bar = menuBar();
        AppInfo info;
        info.name = MailWindow::tr("Mail");
        info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
        info.icon = QApplication::windowIcon();
        addAppMenu(bar, this, info);
        QMenu *file = bar->addMenu(MailWindow::tr("File"));
        file->addAction(MailWindow::tr("Close"), QKeySequence::Close, this, [this] { close(); });
        file->addAction(MailWindow::tr("Save Attachments…"), this, [view] { view->saveAll(); })->setEnabled(!m.attachments.isEmpty());
        QMenu *msg = bar->addMenu(MailWindow::tr("Message"));
        msg->addAction(MailWindow::tr("Reply"), QKeySequence(QStringLiteral("Ctrl+R")), this, [this] { respond(0); });
        msg->addAction(MailWindow::tr("Reply All"), QKeySequence(QStringLiteral("Ctrl+Shift+R")), this, [this] { respond(1); });
        msg->addAction(MailWindow::tr("Forward"), QKeySequence(QStringLiteral("Ctrl+Shift+F")), this, [this] { respond(2); });
        for (QMenu *menu : {file, msg})
            addActions(menu->actions());
        addWindowMenu(bar, this);
        publishMenus();
        restoreFrame(QStringLiteral("MessageWindow"), QSize(680, 620));
    }

protected:
    void closeEvent(QCloseEvent *e) override
    {
        saveFrame(QStringLiteral("MessageWindow"));
        Window::closeEvent(e);
    }

private:
    void respond(int how) { ComposeWindow::open(answer(m_msg, how, Accounts::instance().find(m_account), m_sent)); }
    Mime::Message m_msg;
    QString m_account;
    bool m_sent;
};
}

void MailWindow::buildMailPage()
{
    m_mail = new QTreeWidget;
    m_mail->setColumnCount(6);
    m_mail->setHeaderLabels({QString(), QString(), tr("From"), tr("Subject"), QString(), tr("Date Received")});
    m_mail->headerItem()->setIcon(ColStatus, NotesUi::icon(QStringLiteral("unread")));
    m_mail->headerItem()->setIcon(ColFlag, NotesUi::icon(QStringLiteral("flag")));
    m_mail->headerItem()->setIcon(ColClip, NotesUi::icon(QStringLiteral("clip-small")));
    m_mail->setRootIsDecorated(false);
    m_mail->setAlternatingRowColors(false);
    m_mail->setFrameShape(QFrame::NoFrame);
    m_mail->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_mail->setUniformRowHeights(true);
    m_mail->setItemDelegate(new MessageDelegate(m_mail));
    m_mail->setDragEnabled(true);
    m_mail->setDragDropMode(QAbstractItemView::DragOnly);
    m_mail->setContextMenuPolicy(Qt::CustomContextMenu);
    m_mail->setSortingEnabled(true);
    m_mail->setIconSize(QSize(16, 16));
    QHeaderView *h = m_mail->header();
    h->setStretchLastSection(false);
    h->setMinimumSectionSize(18);
    for (int c : {ColStatus, ColFlag, ColClip}) {
        h->setSectionResizeMode(c, QHeaderView::Fixed);
        h->resizeSection(c, 22);
    }
    h->setSectionResizeMode(ColFrom, QHeaderView::Interactive);
    h->setSectionResizeMode(ColSubject, QHeaderView::Stretch);
    h->setSectionResizeMode(ColDate, QHeaderView::Interactive);
    h->resizeSection(ColFrom, 190);
    h->resizeSection(ColDate, 130);
    h->setSortIndicatorShown(true);
    h->setSortIndicator(ColDate, Qt::DescendingOrder);
    m_mail->installEventFilter(this);

    m_viewer = new MessageView;
    if (m_mav) {
        m_mail->setItemDelegate(new MavericksMessageDelegate(m_mail));
        m_mail->setHeaderHidden(true);
        for (int c : {ColStatus, ColFlag, ColSubject, ColClip, ColDate})
            m_mail->setColumnHidden(c, true);
        h->setSectionResizeMode(ColFrom, QHeaderView::Stretch);
        m_mail->setUniformRowHeights(true);
        auto *col = new QWidget;
        auto *v = new QVBoxLayout(col);
        v->setContentsMargins(0, 0, 0, 0);
        v->setSpacing(0);
        auto *sort = new SortBar;
        sort->list = m_mail;
        v->addWidget(sort);
        v->addWidget(m_mail, 1);
        col->setMinimumWidth(240);
        m_mailSplit = new QSplitter(Qt::Horizontal);
        m_mailSplit->setHandleWidth(1);
        m_mailSplit->addWidget(col);
        m_mailSplit->addWidget(m_viewer);
        m_mailSplit->setStretchFactor(1, 1);
        m_mailSplit->setCollapsible(1, false);
        if (!m_mailSplit->restoreState(QSettings().value(QStringLiteral("MailSplitMavericks")).toByteArray()))
            m_mailSplit->setSizes({330, 560});
    } else {
        m_mailSplit = new QSplitter(Qt::Vertical);
        m_mailSplit->setHandleWidth(1);
        m_mailSplit->addWidget(m_mail);
        m_mailSplit->addWidget(m_viewer);
        m_mailSplit->setStretchFactor(1, 1);
        m_mailSplit->setCollapsible(1, false);
        if (!m_mailSplit->restoreState(QSettings().value(QStringLiteral("MailSplit")).toByteArray()))
            m_mailSplit->setSizes({220, 400});
    }
    m_stack->addWidget(m_mailSplit);

    connect(m_mail, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!m_filling)
            showMessage();
    });
    connect(m_mail, &QWidget::customContextMenuRequested, this, &MailWindow::mailContextMenu);
    connect(m_mail, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) {
        Account *a = Accounts::instance().find(it->data(0, IdRole).toString());
        const QByteArray raw = it->data(0, BoxRole).toByteArray();
        const quint32 uid = it->data(0, UidRole).toUInt();
        Mailbox *m = a ? a->mailbox(raw) : nullptr;
        if (!m)
            return;
        const QString role = m->role;
        const QString id = a->id();
        QPointer<MailWindow> self(this);
        a->fetchBody(raw, uid, [self, role, id](const QByteArray &data) {
            if (data.isEmpty() || !self)
                return;
            const Mime::Message msg = Mime::parse(data);
            if (role == QLatin1String("drafts"))
                ComposeWindow::open(fromDraft(msg, Accounts::instance().find(id)));
            else
                (new MessageWindow(msg, id, role == QLatin1String("sent")))->show();
        });
    });

    auto *refillMessages = new QTimer(this);
    refillMessages->setSingleShot(true);
    refillMessages->setInterval(120);
    connect(refillMessages, &QTimer::timeout, this, [this] {
        if (mailSource())
            fillMessages();
    });
    auto *refillSources = new QTimer(this);
    refillSources->setSingleShot(true);
    refillSources->setInterval(120);
    connect(refillSources, &QTimer::timeout, this, [this] {
        fillSources();
        if (mailSource())
            fillMessages();
    });
    auto hook = [this, refillMessages, refillSources] {
        for (Account *a : Accounts::instance().all()) {
            if (a->property("mavernixHooked").toBool())
                continue;
            a->setProperty("mavernixHooked", true);
            connect(a, &Account::mailboxesChanged, refillSources, qOverload<>(&QTimer::start));
            connect(a, &Account::messagesChanged, this, [this, a, refillMessages, refillSources](const QByteArray &raw) {
                refillSources->start();
                for (const auto &b : sourceMailboxes())
                    if (b.first == a && b.second == raw)
                        refillMessages->start();
            });
            connect(a, &Account::failed, this, [this, a](const QString &error) {
                bottomBar(24)->setText(QStringLiteral("%1: %2").arg(a->info().description, error));
                m_mailBusy = false;
            });
        }
    };
    hook();
    connect(&Accounts::instance(), &Accounts::changed, this, [this, hook, refillSources] {
        hook();
        refillSources->start();
    });
    connect(&Accounts::instance(), &Accounts::activity, this, [this](bool busy) {
        const bool was = m_mailBusy;
        m_mailBusy = busy;
        if (busy || was)
            updateMailStatus();
    });

    m_check = new QTimer(this);
    const int minutes = QSettings().value(QStringLiteral("CheckMinutes"), 5).toInt();
    if (minutes > 0) {
        m_check->setInterval(minutes * 60 * 1000);
        connect(m_check, &QTimer::timeout, this, [] { Accounts::instance().getAllMail(); });
        m_check->start();
    }
    if (!Accounts::instance().all().isEmpty()) {
        m_source = QStringLiteral("box:inbox");
        QTimer::singleShot(300, this, [] { Accounts::instance().getAllMail(); });
    }
}

void MailWindow::fillMailSources(QStandardItem *&current)
{
    const QList<Account *> accounts = Accounts::instance().all();
    if (accounts.isEmpty())
        return;
    QStandardItem *group = m_sources->addGroup(tr("Mailboxes"));
    auto badge = [](QStandardItem *it, int n) {
        if (n > 0)
            it->setData(QString::number(n), SourceList::BadgeRole);
    };
    auto count = [](Mailbox *m) {
        if (m->role == QLatin1String("drafts"))
            return int(m->messages.size());
        if (m->role == QLatin1String("sent") || m->role == QLatin1String("trash"))
            return 0;
        return m->unread();
    };
    for (const char *r : kRoles) {
        const QString role = QLatin1String(r);
        QList<QPair<Account *, Mailbox *>> boxes;
        for (Account *a : accounts)
            if (Mailbox *m = a->byRole(role))
                boxes << qMakePair(a, m);
        if (boxes.isEmpty() && role != QLatin1String("inbox"))
            continue;
        const QString id = QStringLiteral("box:") + role;
        QStandardItem *it = m_sources->addItem(group, NotesUi::icon(QStringLiteral("box-") + role), roleTitle(role), id);
        int total = 0;
        for (const auto &b : boxes)
            total += count(b.second);
        badge(it, total);
        if (m_source == id)
            current = it;
        if (accounts.size() < 2)
            continue;
        for (const auto &b : boxes) {
            const QString cid = id + QLatin1Char('\n') + b.first->id();
            QStandardItem *child = m_sources->addItem(it, NotesUi::icon(QStringLiteral("box-account")), b.first->info().description, cid);
            badge(child, count(b.second));
            if (m_source == cid)
                current = child;
        }
    }
    for (Account *a : accounts) {
        QList<Mailbox *> others;
        for (Mailbox *m : a->mailboxes())
            if (!isStandardRole(m->role))
                others << m;
        if (others.isEmpty())
            continue;
        std::sort(others.begin(), others.end(), [](Mailbox *x, Mailbox *y) { return x->name.localeAwareCompare(y->name) < 0; });
        QStandardItem *g = m_sources->addGroup(a->info().description);
        QHash<QString, QStandardItem *> byName;
        for (Mailbox *m : others) {
            const QString parentName = m->delimiter.isNull() ? QString() : m->name.section(m->delimiter, 0, -2);
            QStandardItem *parent = byName.value(parentName, g);
            const bool box = m->role == QLatin1String("archive") || m->role == QLatin1String("all");
            const QString id = QStringLiteral("mbox:") + a->id() + QLatin1Char('\n') + QString::fromLatin1(m->raw);
            QStandardItem *it = m_sources->addItem(parent, NotesUi::icon(box ? QStringLiteral("box-archive") : QStringLiteral("folder")),
                                                   m->leafName(), id);
            if (!box)
                badge(it, m->unread());
            byName.insert(m->name, it);
            if (m_source == id)
                current = it;
        }
    }
}

bool MailWindow::mailSource() const
{
    return m_source.startsWith(QLatin1String("box:")) || m_source.startsWith(QLatin1String("mbox:"));
}

QList<QPair<Account *, QByteArray>> MailWindow::sourceMailboxes() const
{
    QList<QPair<Account *, QByteArray>> out;
    if (m_source.startsWith(QLatin1String("box:"))) {
        const QString rest = m_source.mid(4);
        const QString role = rest.section(QLatin1Char('\n'), 0, 0);
        const QString only = rest.section(QLatin1Char('\n'), 1);
        for (Account *a : Accounts::instance().all()) {
            if (!only.isEmpty() && a->id() != only)
                continue;
            if (Mailbox *m = a->byRole(role))
                out << qMakePair(a, m->raw);
        }
    } else if (m_source.startsWith(QLatin1String("mbox:"))) {
        const QString rest = m_source.mid(5);
        Account *a = Accounts::instance().find(rest.section(QLatin1Char('\n'), 0, 0));
        const QByteArray raw = rest.section(QLatin1Char('\n'), 1).toLatin1();
        if (a && a->mailbox(raw))
            out << qMakePair(a, raw);
    }
    return out;
}

static QByteArray targetFor(Account *a, const QString &id)
{
    if (id.startsWith(QLatin1String("box:"))) {
        const QString rest = id.mid(4);
        const QString only = rest.section(QLatin1Char('\n'), 1);
        if (!only.isEmpty() && only != a->id())
            return QByteArray();
        Mailbox *m = a->byRole(rest.section(QLatin1Char('\n'), 0, 0));
        return m ? m->raw : QByteArray();
    }
    if (id.startsWith(QLatin1String("mbox:"))) {
        const QString rest = id.mid(5);
        if (rest.section(QLatin1Char('\n'), 0, 0) != a->id())
            return QByteArray();
        return rest.section(QLatin1Char('\n'), 1).toLatin1();
    }
    return QByteArray();
}

void MailWindow::fillMessages()
{
    m_stack->setCurrentIndex(2);
    m_filling = true;
    const QList<Ref> selected = selectedMessages();
    const Ref current = [&] {
        Ref r;
        if (QTreeWidgetItem *it = m_mail->currentItem()) {
            r.account = it->data(0, IdRole).toString();
            r.mailbox = it->data(0, BoxRole).toByteArray();
            r.uid = it->data(0, UidRole).toUInt();
        }
        return r;
    }();
    const int scroll = m_mail->verticalScrollBar()->value();
    const QString q = m_search->text().trimmed();
    const auto boxes = sourceMailboxes();
    bool toColumn = !boxes.isEmpty();
    for (const auto &b : boxes) {
        Mailbox *m = b.first->mailbox(b.second);
        if (!m || (m->role != QLatin1String("sent") && m->role != QLatin1String("drafts")))
            toColumn = false;
    }
    m_mail->headerItem()->setText(ColFrom, toColumn ? tr("To") : tr("From"));

    const QIcon unread = NotesUi::icon(QStringLiteral("unread"));
    const QIcon replied = NotesUi::icon(QStringLiteral("replied"));
    const QIcon forwarded = NotesUi::icon(QStringLiteral("forwarded"));
    const QIcon flag = NotesUi::icon(QStringLiteral("flag"));
    const QIcon clip = NotesUi::icon(QStringLiteral("clip-small"));
    const QColor dim = Theme::c().secondaryText;
    QList<QTreeWidgetItem *> items;
    for (const auto &b : boxes) {
        Mailbox *m = b.first->mailbox(b.second);
        const bool sentLike = m->role == QLatin1String("sent") || m->role == QLatin1String("drafts");
        for (const MessageInfo &mi : std::as_const(m->messages)) {
            const bool deleted = mi.has("\\Deleted");
            const QString who = sentLike ? names(mi.to, false) : mi.from.shortName();
            if (!q.isEmpty() && !who.contains(q, Qt::CaseInsensitive) && !mi.subject.contains(q, Qt::CaseInsensitive)
                && !mi.from.email.contains(q, Qt::CaseInsensitive))
                continue;
            auto *it = new MessageItem;
            it->setData(0, IdRole, b.first->id());
            it->setData(0, BoxRole, b.second);
            it->setData(0, UidRole, mi.uid);
            int status = 0;
            if (!mi.seen()) {
                it->setIcon(ColStatus, unread);
                status = 3;
            } else if (mi.has("\\Answered")) {
                it->setIcon(ColStatus, replied);
                status = 2;
            } else if (mi.has("$Forwarded")) {
                it->setIcon(ColStatus, forwarded);
                status = 1;
            }
            it->setData(ColStatus, SortRole, status);
            const bool flagged = mi.has("\\Flagged");
            if (flagged)
                it->setIcon(ColFlag, flag);
            it->setData(ColFlag, SortRole, int(flagged));
            it->setText(ColFrom, who);
            it->setData(ColFrom, SortRole, who.toLower());
            it->setText(ColSubject, mi.subject.isEmpty() ? tr("(No Subject)") : mi.subject);
            it->setData(ColSubject, SortRole, subjectKey(mi.subject));
            if (mi.attachment)
                it->setIcon(ColClip, clip);
            it->setData(ColClip, SortRole, int(mi.attachment));
            it->setText(ColDate, listDate(mi.date));
            it->setData(ColDate, SortRole, mi.date);
            it->setToolTip(ColFrom, sentLike ? names(mi.to, true) : mi.from.display());
            it->setData(ColSubject, SnippetRole, mi.snippet);
            if (deleted)
                for (int c = 0; c <= ColDate; ++c)
                    it->setForeground(c, dim);
            items << it;
        }
    }
    m_mail->setSortingEnabled(false);
    m_mail->clear();
    m_mail->addTopLevelItems(items);
    m_mail->setSortingEnabled(true);
    m_mail->sortItems(m_mail->header()->sortIndicatorSection(), m_mail->header()->sortIndicatorOrder());

    auto same = [](const Ref &r, QTreeWidgetItem *it) {
        return it->data(0, UidRole).toUInt() == r.uid && it->data(0, BoxRole).toByteArray() == r.mailbox
            && it->data(0, IdRole).toString() == r.account;
    };
    for (QTreeWidgetItem *it : std::as_const(items)) {
        for (const Ref &r : selected)
            if (same(r, it))
                it->setSelected(true);
        if (current.uid && same(current, it))
            m_mail->setCurrentItem(it, 0, QItemSelectionModel::NoUpdate);
    }
    m_mail->verticalScrollBar()->setValue(scroll);
    m_filling = false;
    showMessage();
    updateMailStatus();
}

QList<MailWindow::Ref> MailWindow::selectedMessages() const
{
    QList<Ref> out;
    if (!m_mail)
        return out;
    for (QTreeWidgetItem *it : m_mail->selectedItems())
        out << Ref{it->data(0, IdRole).toString(), it->data(0, BoxRole).toByteArray(), it->data(0, UidRole).toUInt()};
    return out;
}

void MailWindow::showMessage()
{
    const QList<Ref> sel = selectedMessages();
    if (sel.size() != 1) {
        m_shown = Ref();
        if (sel.isEmpty())
            m_viewer->showText(m_mail->topLevelItemCount() ? tr("No Message Selected") : tr("No messages"));
        else
            m_viewer->showText(tr("%1 messages selected").arg(sel.size()));
        updateMailStatus();
        return;
    }
    const Ref r = sel.first();
    if (r.account == m_shown.account && r.mailbox == m_shown.mailbox && r.uid == m_shown.uid)
        return;
    m_shown = r;
    Account *a = Accounts::instance().find(r.account);
    Mailbox *m = a ? a->mailbox(r.mailbox) : nullptr;
    if (!m)
        return;
    const bool sent = m->role == QLatin1String("sent") || m->role == QLatin1String("drafts");
    m_viewer->showText(tr("Loading…"));
    QPointer<MailWindow> self(this);
    a->fetchBody(r.mailbox, r.uid, [self, r, sent](const QByteArray &data) {
        if (!self || self->m_shown.uid != r.uid || self->m_shown.mailbox != r.mailbox || self->m_shown.account != r.account)
            return;
        if (data.isEmpty()) {
            self->m_viewer->showText(tr("This message couldn't be loaded from the server."));
            return;
        }
        self->m_viewer->showMessage(Mime::parse(data), sent);
        self->updateMailStatus();
    });
    if (const MessageInfo *mi = infoFor(a, r.mailbox, r.uid); mi && !mi->seen())
        a->setFlag(r.mailbox, {r.uid}, "\\Seen", true);
    updateMailStatus();
}

void MailWindow::updateMailStatus()
{
    const bool mail = mailSource();
    const int selected = mail ? m_mail->selectedItems().size() : 0;
    if (mail) {
        int unread = 0;
        const int n = m_mail->topLevelItemCount();
        for (int i = 0; i < n; ++i)
            if (m_mail->topLevelItem(i)->data(ColStatus, SortRole).toInt() == 3)
                ++unread;
        QString name = m_sources->currentIndex().data(Qt::DisplayRole).toString();
        if (name.isEmpty()) {
            const QString box = m_source.section(QLatin1Char(':'), 1);
            name = box == QLatin1String("drafts") ? tr("Drafts") : box == QLatin1String("sent") ? tr("Sent")
                 : box == QLatin1String("trash") ? tr("Trash") : box == QLatin1String("junk") ? tr("Junk") : tr("Inbox");
        }
        QString counts = n == 1 ? tr("1 message") : tr("%1 messages").arg(n);
        if (unread)
            counts += tr(", %1 unread").arg(unread);
        setTitle(QStringLiteral("%1 (%2)").arg(name, counts));
        bottomBar(24)->setText(m_mailBusy ? tr("Checking for new mail…") : QString());
    }
    if (auto *t = m_tools.value(QStringLiteral("delete")))
        if (auto *seg = qobject_cast<Segmented *>(t->control())) {
            const bool note = !mail && m_stack->currentIndex() == 0 && !selectedNotes().isEmpty();
            seg->setSegmentEnabled(0, selected > 0 || note);
            if (seg->count() > 1)
                seg->setSegmentEnabled(1, selected > 0);
        }
    for (const char *id : {"archive", "junk", "move", "flag"})
        if (auto *t = m_tools.value(QLatin1String(id)))
            if (auto *seg = qobject_cast<Segmented *>(t->control()))
                for (int i = 0; i < seg->count(); ++i)
                    seg->setSegmentEnabled(i, selected > 0);
    if (auto *t = m_tools.value(QStringLiteral("todo")))
        if (auto *seg = qobject_cast<Segmented *>(t->control()))
            seg->setSegmentEnabled(1, mail ? selected == 1 && m_viewer->hasMessage()
                                           : m_stack->currentIndex() == 0 && !m_paper->noteId().isEmpty());
    if (auto *t = m_tools.value(QStringLiteral("reply")))
        if (auto *seg = qobject_cast<Segmented *>(t->control()))
            for (int i = 0; i < 3; ++i)
                seg->setSegmentEnabled(i, selected == 1 && m_viewer->hasMessage());
}

void MailWindow::getMail()
{
    if (Accounts::instance().all().isEmpty()) {
        showAccounts();
        AccountsWindow::instance()->startNew();
        return;
    }
    Accounts::instance().getAllMail();
    for (const auto &b : sourceMailboxes())
        b.first->syncMailbox(b.second);
}

void MailWindow::showAccounts()
{
    AccountsWindow *w = AccountsWindow::instance();
    w->show();
    w->raise();
    w->activateWindow();
}

void MailWindow::newMessage()
{
    if (Accounts::instance().all().isEmpty()) {
        const int r = alert(this, tr("You haven't set up a mail account."),
                            tr("Add an account in Mail’s preferences to send and receive mail."), {tr("Add Account…"), tr("Cancel")}, 1);
        if (r == 0) {
            showAccounts();
            AccountsWindow::instance()->startNew();
        }
        return;
    }
    ComposeWindow::Draft d;
    const auto boxes = sourceMailboxes();
    if (boxes.size() == 1)
        d.account = boxes.first().first->id();
    ComposeWindow::open(d);
}

static QHash<QPair<QString, QByteArray>, QList<quint32>> grouped(const QList<MailWindow::Ref> &refs)
{
    QHash<QPair<QString, QByteArray>, QList<quint32>> out;
    for (const auto &r : refs)
        out[qMakePair(r.account, r.mailbox)] << r.uid;
    return out;
}

static void dropRows(QTreeWidget *list)
{
    const QList<QTreeWidgetItem *> sel = list->selectedItems();
    if (sel.isEmpty())
        return;
    int last = -1;
    for (QTreeWidgetItem *it : sel)
        last = qMax(last, list->indexOfTopLevelItem(it));
    QTreeWidgetItem *next = nullptr;
    for (int i = last + 1; i < list->topLevelItemCount() && !next; ++i)
        if (!list->topLevelItem(i)->isSelected())
            next = list->topLevelItem(i);
    for (int i = last - 1; i >= 0 && !next; --i)
        if (!list->topLevelItem(i)->isSelected())
            next = list->topLevelItem(i);
    const QSignalBlocker block(list);
    qDeleteAll(sel);
    if (next) {
        list->setCurrentItem(next);
        next->setSelected(true);
    }
}

void MailWindow::deleteMessages()
{
    const auto groups = grouped(selectedMessages());
    if (groups.isEmpty())
        return;
    dropRows(m_mail);
    m_shown = Ref();
    for (auto g = groups.begin(); g != groups.end(); ++g)
        if (Account *a = Accounts::instance().find(g.key().first))
            a->deleteMessages(g.key().second, g.value());
    showMessage();
}

void MailWindow::junkMessages()
{
    const auto groups = grouped(selectedMessages());
    if (groups.isEmpty())
        return;
    QStringList missing;
    bool moved = false;
    for (auto g = groups.begin(); g != groups.end(); ++g) {
        Account *a = Accounts::instance().find(g.key().first);
        if (!a)
            continue;
        Mailbox *from = a->mailbox(g.key().second);
        Mailbox *junk = a->byRole(QStringLiteral("junk"));
        Mailbox *inbox = a->byRole(QStringLiteral("inbox"));
        const bool notJunk = from && from->role == QLatin1String("junk");
        Mailbox *to = notJunk ? inbox : junk;
        if (!to) {
            missing << a->info().description;
            continue;
        }
        a->setFlag(g.key().second, g.value(), notJunk ? "$NotJunk" : "$Junk", true);
        if (!moved) {
            dropRows(m_mail);
            m_shown = Ref();
            moved = true;
        }
        a->moveMessages(g.key().second, g.value(), to->raw);
    }
    if (!missing.isEmpty())
        alert(this, tr("There’s no Junk mailbox."), tr("The account “%1” has no Junk mailbox to move the messages to.").arg(missing.join(QStringLiteral(", "))),
              {tr("OK")});
    showMessage();
}

void MailWindow::archiveMessages()
{
    const auto groups = grouped(selectedMessages());
    if (groups.isEmpty())
        return;
    QStringList missing;
    bool moved = false;
    for (auto g = groups.begin(); g != groups.end(); ++g) {
        Account *a = Accounts::instance().find(g.key().first);
        Mailbox *to = a ? a->byRole(QStringLiteral("archive")) : nullptr;
        if (!to) {
            if (a)
                missing << a->info().description;
            continue;
        }
        if (to->raw == g.key().second)
            continue;
        if (!moved) {
            dropRows(m_mail);
            m_shown = Ref();
            moved = true;
        }
        a->moveMessages(g.key().second, g.value(), to->raw);
    }
    if (!missing.isEmpty())
        alert(this, tr("There’s no Archive mailbox."),
              tr("The account “%1” has no Archive mailbox to move the messages to.").arg(missing.join(QStringLiteral(", "))), {tr("OK")});
    showMessage();
}

void MailWindow::fillMoveMenu(QMenu *move)
{
    move->clear();
    const QList<Ref> sel = selectedMessages();
    Account *a = sel.isEmpty() ? nullptr : Accounts::instance().find(sel.first().account);
    if (!a) {
        move->addAction(tr("No Message Selected"))->setEnabled(false);
        return;
    }
    QList<Mailbox *> boxes = a->mailboxes();
    std::sort(boxes.begin(), boxes.end(), [](Mailbox *x, Mailbox *y) {
        const bool xs = isStandardRole(x->role), ys = isStandardRole(y->role);
        if (xs != ys)
            return xs;
        return x->name.localeAwareCompare(y->name) < 0;
    });
    for (Mailbox *m : boxes) {
        if (m->flags.contains(QStringLiteral("\\Noselect"), Qt::CaseInsensitive))
            continue;
        const QString title = isStandardRole(m->role) ? roleTitle(m->role) : m->name;
        const QString icon = isStandardRole(m->role) ? QStringLiteral("box-") + m->role : QStringLiteral("folder");
        const QString id = a->id();
        const QByteArray raw = m->raw;
        move->addAction(NotesUi::icon(icon), title, this, [this, id, raw] { moveMessages(id, raw); });
    }
}

void MailWindow::reply(int how)
{
    if (!m_viewer->hasMessage() || !m_shown.uid)
        return;
    Account *a = Accounts::instance().find(m_shown.account);
    Mailbox *m = a ? a->mailbox(m_shown.mailbox) : nullptr;
    ComposeWindow::open(answer(m_viewer->message(), how, a, m && m->role == QLatin1String("sent")));
}

void MailWindow::markMessages(const QByteArray &flag, int on)
{
    const QList<Ref> sel = selectedMessages();
    if (sel.isEmpty())
        return;
    if (on < 0) {
        const MessageInfo *mi = infoFor(Accounts::instance().find(sel.first().account), sel.first().mailbox, sel.first().uid);
        on = mi && mi->has(flag.constData()) ? 0 : 1;
    }
    const auto groups = grouped(sel);
    for (auto g = groups.begin(); g != groups.end(); ++g)
        if (Account *a = Accounts::instance().find(g.key().first))
            a->setFlag(g.key().second, g.value(), flag, on != 0);
}

void MailWindow::moveMessages(const QString &account, const QByteArray &target)
{
    Account *a = Accounts::instance().find(account);
    if (!a || target.isEmpty())
        return;
    const auto groups = grouped(selectedMessages());
    bool other = false;
    QList<QPair<QByteArray, QList<quint32>>> work;
    for (auto g = groups.begin(); g != groups.end(); ++g) {
        if (g.key().first != account) {
            other = true;
            continue;
        }
        if (g.key().second != target)
            work << qMakePair(g.key().second, g.value());
    }
    if (other)
        alert(this, tr("Messages can only be moved within their account."),
              tr("Some of the selected messages belong to another account and were left where they are."), {tr("OK")});
    if (work.isEmpty())
        return;
    dropRows(m_mail);
    m_shown = Ref();
    for (const auto &w : work)
        a->moveMessages(w.first, w.second, target);
    showMessage();
}

void MailWindow::mailContextMenu(const QPoint &pos)
{
    QTreeWidgetItem *at = m_mail->itemAt(pos);
    if (!at)
        return;
    if (!at->isSelected()) {
        m_mail->clearSelection();
        m_mail->setCurrentItem(at);
    }
    const QList<Ref> sel = selectedMessages();
    QMenu menu(this);
    const bool one = sel.size() == 1;
    menu.addAction(tr("Open Message"), this, [this, at] { emit m_mail->itemDoubleClicked(at, 0); })->setEnabled(one);
    menu.addSeparator();
    menu.addAction(tr("Reply"), this, [this] { reply(0); })->setEnabled(one && m_viewer->hasMessage());
    menu.addAction(tr("Reply All"), this, [this] { reply(1); })->setEnabled(one && m_viewer->hasMessage());
    menu.addAction(tr("Forward"), this, [this] { reply(2); })->setEnabled(one && m_viewer->hasMessage());
    menu.addSeparator();
    const MessageInfo *first = infoFor(Accounts::instance().find(sel.value(0).account), sel.value(0).mailbox, sel.value(0).uid);
    const bool seen = first && first->seen();
    const bool flagged = first && first->has("\\Flagged");
    menu.addAction(seen ? tr("Mark as Unread") : tr("Mark as Read"), this, [this, seen] { markMessages("\\Seen", seen ? 0 : 1); });
    menu.addAction(flagged ? tr("Mark as Unflagged") : tr("Mark as Flagged"), this,
                   [this, flagged] { markMessages("\\Flagged", flagged ? 0 : 1); });
    Account *a = Accounts::instance().find(sel.value(0).account);
    if (a)
        fillMoveMenu(menu.addMenu(tr("Move To")));
    menu.addSeparator();
    menu.addAction(tr("Save Attachments…"), this, &MailWindow::saveAttachments)
        ->setEnabled(one && m_viewer->hasMessage() && !m_viewer->message().attachments.isEmpty());
    menu.addSeparator();
    menu.addAction(tr("Mark as Junk Mail"), this, &MailWindow::junkMessages);
    menu.addAction(tr("Delete"), this, &MailWindow::deleteMessages);
    menu.exec(m_mail->viewport()->mapToGlobal(pos));
}

static Account *chooseAccount(MailWindow *w, const QList<QPair<Account *, QByteArray>> &boxes, const QString &title)
{
    const QList<Account *> all = Accounts::instance().all();
    if (all.isEmpty())
        return nullptr;
    if (boxes.size() == 1)
        return boxes.first().first;
    if (all.size() == 1)
        return all.first();
    QStringList names;
    for (Account *a : all)
        names << a->info().description;
    bool ok = false;
    const QString pick = QInputDialog::getItem(w, title, MailWindow::tr("Account:"), names, 0, false, &ok);
    if (!ok)
        return nullptr;
    return all.value(int(names.indexOf(pick)));
}

void MailWindow::newMailbox()
{
    Account *a = chooseAccount(this, sourceMailboxes(), tr("New Mailbox"));
    if (!a) {
        if (Accounts::instance().all().isEmpty())
            newFolder();
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(this, tr("New Mailbox"), tr("Name (on “%1”):").arg(a->info().description),
                                               QLineEdit::Normal, QString(), &ok)
                             .trimmed();
    if (ok && !name.isEmpty())
        a->createMailbox(name);
}

void MailWindow::deleteMailbox()
{
    if (!m_source.startsWith(QLatin1String("mbox:"))) {
        alert(this, tr("This mailbox can’t be deleted."), tr("Select one of your own mailboxes under an account to delete it."), {tr("OK")});
        return;
    }
    const auto boxes = sourceMailboxes();
    if (boxes.isEmpty())
        return;
    Account *a = boxes.first().first;
    Mailbox *m = a->mailbox(boxes.first().second);
    if (!m)
        return;
    const int r = alert(this, tr("Are you sure you want to delete the mailbox “%1”?").arg(m->name),
                        tr("The mailbox and all the messages in it are deleted from the server. You can’t undo this action."),
                        {tr("Delete"), tr("Cancel")}, 1);
    if (r != 0)
        return;
    a->removeMailbox(m->raw);
    m_source = QStringLiteral("box:inbox");
    fillSources();
    fillList();
}

void MailWindow::eraseDeleted()
{
    const int r = alert(this, tr("Are you sure you want to permanently erase the messages in Trash?"),
                        tr("You can’t undo this action."), {tr("Erase"), tr("Cancel")}, 1);
    if (r != 0)
        return;
    for (Account *a : Accounts::instance().all()) {
        Mailbox *trash = a->byRole(QStringLiteral("trash"));
        if (!trash || trash->messages.isEmpty())
            continue;
        a->deleteMessages(trash->raw, trash->messages.keys());
    }
    for (const auto &b : sourceMailboxes())
        b.first->eraseDeleted(b.second);
}

void MailWindow::saveAttachments()
{
    if (m_viewer->hasMessage() && !m_viewer->message().attachments.isEmpty())
        m_viewer->saveAll();
}

bool mailDrop(QTreeWidget *list, const QString &target, bool really)
{
    if (!target.startsWith(QLatin1String("box:")) && !target.startsWith(QLatin1String("mbox:")))
        return false;
    QHash<QPair<QString, QByteArray>, QList<quint32>> groups;
    for (QTreeWidgetItem *it : list->selectedItems())
        groups[qMakePair(it->data(0, IdRole).toString(), it->data(0, BoxRole).toByteArray())] << it->data(0, UidRole).toUInt();
    bool any = false;
    for (auto g = groups.begin(); g != groups.end(); ++g) {
        Account *a = Accounts::instance().find(g.key().first);
        const QByteArray raw = a ? targetFor(a, target) : QByteArray();
        if (raw.isEmpty() || raw == g.key().second)
            continue;
        any = true;
        if (really)
            a->moveMessages(g.key().second, g.value(), raw);
    }
    if (any && really)
        dropRows(list);
    return any;
}

#include "MainWindow.h"
#include "ChatView.h"
#include "Chrome.h"
#include "Client.h"
#include "Composer.h"
#include "Demo.h"
#include "Images.h"
#include "Markdown.h"
#include "Notifier.h"
#include "Panels.h"
#include "Sidebar.h"
#include "Store.h"
#include "Style.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QSettings>
#include <QSplitter>
#include <QVBoxLayout>
#include <QWindow>

MainWindow::MainWindow(const Options &opts, QWidget *parent)
    : QWidget(parent)
    , m_opts(opts)
    , m_frame(new QWidget(this))
    , m_title(new TitleBar(m_frame))
    , m_split(new QSplitter(Qt::Horizontal, m_frame))
    , m_sidebar(new Sidebar(m_split))
    , m_right(new QWidget(m_split))
    , m_chat(new ChatView(m_right))
    , m_composer(new Composer(m_right))
    , m_details(new DetailsPanel(m_right))
    , m_signIn(new SignInSheet(m_frame))
    , m_notifier(new Notifier(this))
{
    setWindowTitle(tr("Messages"));
    setAcceptDrops(true);
    if (!opts.systemFrame) {
        setWindowFlags(Qt::Window | Qt::FramelessWindowHint);
        if (opts.shadow)
            setAttribute(Qt::WA_TranslucentBackground);
    }
    setMouseTracking(true);
    m_title->setSystemFrame(opts.systemFrame);

    auto *frameLay = new QVBoxLayout(m_frame);
    frameLay->setContentsMargins(0, 0, 0, 0);
    frameLay->setSpacing(0);
    frameLay->addWidget(m_title);
    frameLay->addWidget(m_split, 1);
    auto *outer = new QVBoxLayout(this);
    outer->addWidget(m_frame);

    m_split->setHandleWidth(1);
    m_split->setChildrenCollapsible(false);
    m_split->setStyleSheet(QStringLiteral("QSplitter::handle { background: %1; }").arg(Style::c().divider.name()));
    m_sidebar->setMinimumWidth(190);
    m_sidebar->setMaximumWidth(420);
    m_right->setMinimumWidth(320);
    auto *rightLay = new QHBoxLayout(m_right);
    rightLay->setContentsMargins(0, 0, 0, 0);
    rightLay->setSpacing(0);
    auto *chatCol = new QVBoxLayout;
    chatCol->setSpacing(0);
    chatCol->addWidget(m_chat, 1);
    chatCol->addWidget(m_composer);
    rightLay->addLayout(chatCol, 1);
    rightLay->addWidget(m_details);
    m_details->hide();
    const int sw = QSettings().value(QStringLiteral("Window/Sidebar"), 250).toInt();
    m_split->setSizes({sw, 600});
    m_title->setSidebarWidth(sw);
    connect(m_split, &QSplitter::splitterMoved, this, [this] {
        const int w = m_split->sizes().value(0);
        m_title->setSidebarWidth(w);
        QSettings().setValue(QStringLiteral("Window/Sidebar"), w);
    });
    applyMargins();

    connect(m_title, &TitleBar::closeClicked, this, &QWidget::close);
    connect(m_title, &TitleBar::minimizeClicked, this, &QWidget::showMinimized);
    connect(m_title, &TitleBar::zoomClicked, this, [this] {
        isMaximized() ? showNormal() : showMaximized();
    });
    connect(m_title, &TitleBar::fullscreenClicked, this, [this] {
        isFullScreen() ? showNormal() : showFullScreen();
    });
    connect(m_title->compose, &ToolButton::clicked, this, &MainWindow::newMessage);
    connect(m_title->details, &ToolButton::clicked, this, [this] {
        m_details->setVisible(m_title->details->isChecked());
        m_title->pins->setChecked(false);
        if (m_details->isVisible()) {
            m_details->setChannel(m_channel);
            m_details->setTab(DetailsPanel::Members);
        }
    });
    connect(m_title->pins, &ToolButton::clicked, this, [this] {
        const bool on = m_title->pins->isChecked();
        m_title->details->setChecked(false);
        m_details->setVisible(on);
        if (on) {
            m_details->setChannel(m_channel);
            m_details->setTab(DetailsPanel::Pins);
        }
    });
    connect(m_title->search, &SearchField::textChanged, m_sidebar, &Sidebar::setFilter);
    connect(m_title->search, &SearchField::returnPressed, this, &MainWindow::runSearch);
    connect(m_title->search, &SearchField::escapePressed, this, [this] {
        if (m_results)
            m_results->hide();
        m_composer->focusField();
    });
    connect(m_title->search, &SearchField::downPressed, m_sidebar, &Sidebar::activateFirstMatch);

    connect(m_sidebar, &Sidebar::channelActivated, this, &MainWindow::openChannel);
    connect(m_chat, &ChatView::replyRequested, m_composer, &Composer::startReply);
    connect(m_chat, &ChatView::editRequested, m_composer, &Composer::startEdit);
    connect(m_chat, &ChatView::userClicked, this, &MainWindow::showProfile);
    connect(m_chat, &ChatView::channelClicked, this, &MainWindow::openChannel);
    connect(m_chat, &ChatView::imageOpened, this, [this](const QString &preview, const QString &orig) {
        auto *v = new ImageViewer(preview, orig, this);
        v->show();
    });
    connect(m_chat, &ChatView::threadRequested, this, [this](const QString &mid) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("New Thread"), tr("Thread name:"), QLineEdit::Normal, QString(), &ok);
        if (ok && !name.trimmed().isEmpty())
            Client::instance().createThread(m_channel, mid, name.trimmed());
    });
    connect(m_composer, &Composer::editLastRequested, this, [this] {
        const QString id = m_chat->lastOwnMessage();
        if (!id.isEmpty())
            m_composer->startEdit(id);
    });
    connect(m_details, &DetailsPanel::userClicked, this, &MainWindow::showProfile);
    connect(m_details, &DetailsPanel::pinClicked, m_chat, &ChatView::jumpTo);

    Client &cl = Client::instance();
    Store &st = Store::instance();
    connect(&cl, &Client::connectionStateChanged, this, &MainWindow::updateTitle);
    connect(&cl, &Client::needsSignIn, this, [this] {
        m_channel.clear();
        m_chat->setChannel(QString());
        showSignIn(true);
    });
    connect(&cl, &Client::error, this, [this](const QString &text) {
        if (m_signIn->isVisible())
            m_signIn->showError(text);
        else
            QMessageBox::warning(this, tr("Messages"), text);
    });
    connect(m_signIn, &SignInSheet::signedIn, this, [this](const QString &token, bool remember) {
        showSignIn(false);
        Client::instance().signIn(token, remember);
    });
    connect(m_signIn, &SignInSheet::demoRequested, this, &MainWindow::startDemo);
    connect(&st, &Store::readyChanged, this, [this] {
        updateTitle();
        if (m_channel.isEmpty() || !Store::instance().hasChannel(m_channel)) {
            const QString last = QSettings().value(QStringLiteral("LastChannel")).toString();
            if (Store::instance().hasChannel(last))
                openChannel(last);
            else if (!Store::instance().privateChannels().isEmpty())
                openChannel(Store::instance().privateChannels().first());
        }
    });
    connect(&st, &Store::readStateChanged, this, &MainWindow::updateTitle);
    connect(&st, &Store::channelsChanged, this, &MainWindow::updateHeader);
    connect(&st, &Store::incoming, this, &MainWindow::incoming);
    connect(&st, &Store::messageAdded, this, [this](const QString &cid, const QString &mid) {
        const Message *m = Store::instance().message(cid, mid);
        if (m && m->pending && Prefs::sounds())
            m_notifier->playSound(false);
    });
    connect(m_notifier, &Notifier::activated, this, [this](const QString &cid) {
        showNormal();
        raise();
        activateWindow();
        if (!cid.isEmpty())
            openChannel(cid);
    });
    connect(&Style::instance(), &Style::changed, this, [this] {
        setStyleSheet(Style::instance().styleSheet());
        m_split->setStyleSheet(QStringLiteral("QSplitter::handle { background: %1; }").arg(Style::c().divider.name()));
        update();
    });
    setStyleSheet(Style::instance().styleSheet());

    buildMenus();
    resize(QSettings().value(QStringLiteral("Window/Size"), QSize(860, 600)).toSize());
    updateTitle();
    m_signIn->hide();
}

void MainWindow::applyMargins()
{
    const bool shadow = m_opts.shadow && !m_opts.systemFrame && !isMaximized() && !isFullScreen();
    const int m = shadow ? Frame::shadowMargin() : 0;
    layout()->setContentsMargins(m, m, m, m);
    m_title->setRounded(shadow);
}

void MainWindow::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const QRect body = m_frame->geometry();
    if (layout()->contentsMargins().left() > 0) {
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
        Frame::paintShadow(p, body, 5);
    }
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(Style::c().chatBottom);
    p.drawRoundedRect(QRectF(body), 5, 5);
    p.setPen(QPen(QColor(0, 0, 0, Style::dark() ? 200 : 80), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(body).adjusted(-0.5, -0.5, 0.5, 0.5), 5.5, 5.5);
}

void MainWindow::resizeEvent(QResizeEvent *e)
{
    QWidget::resizeEvent(e);
    const int top = m_title->height();
    m_signIn->setGeometry(0, top, m_frame->width(), m_frame->height() - top);
    if (!isMaximized())
        QSettings().setValue(QStringLiteral("Window/Size"), size());
}

Qt::Edges MainWindow::edgesAt(const QPoint &p) const
{
    if (m_opts.systemFrame || isMaximized())
        return {};
    const QRect body = m_frame->geometry();
    const int grip = 6;
    Qt::Edges e;
    if (p.x() < body.left() + grip)
        e |= Qt::LeftEdge;
    if (p.x() > body.right() - grip)
        e |= Qt::RightEdge;
    if (p.y() < body.top() + grip)
        e |= Qt::TopEdge;
    if (p.y() > body.bottom() - grip)
        e |= Qt::BottomEdge;
    return e;
}

void MainWindow::mousePressEvent(QMouseEvent *e)
{
    const Qt::Edges edges = edgesAt(e->position().toPoint());
    if (edges && e->button() == Qt::LeftButton && windowHandle())
        windowHandle()->startSystemResize(edges);
}

void MainWindow::mouseMoveEvent(QMouseEvent *e)
{
    const Qt::Edges ed = edgesAt(e->position().toPoint());
    Qt::CursorShape shape = Qt::ArrowCursor;
    if ((ed & Qt::LeftEdge && ed & Qt::TopEdge) || (ed & Qt::RightEdge && ed & Qt::BottomEdge))
        shape = Qt::SizeFDiagCursor;
    else if ((ed & Qt::RightEdge && ed & Qt::TopEdge) || (ed & Qt::LeftEdge && ed & Qt::BottomEdge))
        shape = Qt::SizeBDiagCursor;
    else if (ed & (Qt::LeftEdge | Qt::RightEdge))
        shape = Qt::SizeHorCursor;
    else if (ed & (Qt::TopEdge | Qt::BottomEdge))
        shape = Qt::SizeVerCursor;
    setCursor(shape);
}

void MainWindow::changeEvent(QEvent *e)
{
    if (e->type() == QEvent::WindowStateChange)
        applyMargins();
    if (e->type() == QEvent::ActivationChange) {
        m_title->update();
        if (isActiveWindow() && !m_channel.isEmpty())
            QMetaObject::invokeMethod(m_chat, "update");
    }
    QWidget::changeEvent(e);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() && !m_channel.isEmpty())
        e->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile())
            files << u.toLocalFile();
    m_composer->attachFiles(files);
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!m_channel.isEmpty())
        QSettings().setValue(QStringLiteral("LastChannel"), m_channel);
    e->accept();
}

void MainWindow::showSignIn(bool show)
{
    m_signIn->reset();
    m_signIn->setVisible(show);
    m_signIn->raise();
    if (show)
        m_signIn->setFocus();
}

void MainWindow::startDemo()
{
    showSignIn(false);
    Client::instance().setDemo(true);
    Demo::populate();
    updateTitle();
}

void MainWindow::openChannel(const QString &channelId)
{
    const Store &st = Store::instance();
    if (!st.hasChannel(channelId))
        return;
    m_channel = channelId;
    m_sidebar->setCurrentChannel(channelId);
    m_chat->setChannel(channelId);
    m_composer->setChannel(channelId);
    m_details->setChannel(channelId);
    Client::instance().viewChannel(channelId);
    updateHeader();
    m_composer->focusField();
    QSettings().setValue(QStringLiteral("LastChannel"), channelId);
}

void MainWindow::updateHeader()
{
    const Store &st = Store::instance();
    if (m_channel.isEmpty()) {
        m_title->setRecipient(QString(), QString());
        return;
    }
    const Channel ch = st.channel(m_channel);
    QString text;
    if (ChannelType::isPrivate(ch.type)) {
        text = st.channelTitle(m_channel);
    } else {
        text = QStringLiteral("#") + ch.name + QStringLiteral("  —  ") + st.guild(ch.guildId).name;
        if (!ch.topic.isEmpty())
            m_title->setToolTip(ch.topic);
    }
    m_title->setRecipient(tr("To:"), text);
}

void MainWindow::updateTitle()
{
    const Store &st = Store::instance();
    const QString state = Client::instance().connectionState();
    const int unread = st.totalUnreadDMs();
    QString t = tr("Messages");
    if (unread > 0)
        t = tr("Messages (%1 unread)").arg(unread);
    if (!state.isEmpty() && !Client::instance().demo())
        t += QStringLiteral(" — ") + state;
    m_title->setTitle(t);
    setWindowTitle(t);
}

void MainWindow::showProfile(const QString &userId, const QPoint &at)
{
    auto *card = new ProfileCard(userId, Store::instance().channel(m_channel).guildId, this);
    connect(card, &ProfileCard::messageRequested, this, [this](const QString &uid) {
        Client::instance().openDM(uid, [this](const QString &cid) { openChannel(cid); });
    });
    card->popup(at);
}

void MainWindow::incoming(const QString &channelId, const QString &messageId, bool mentioned)
{
    const Store &st = Store::instance();
    const Message *m = st.message(channelId, messageId);
    if (!m || !mentioned || st.isMuted(channelId) || st.guildMuted(st.channel(channelId).guildId) || st.myStatus() == QLatin1String("dnd"))
        return;
    const bool looking = isActiveWindow() && channelId == m_channel;
    if (Prefs::sounds())
        m_notifier->playSound(true);
    if (looking || !Prefs::notifications())
        return;
    const Channel ch = st.channel(channelId);
    QString title = st.displayName(m->authorId, ch.guildId);
    if (!ch.guildId.isEmpty())
        title += QStringLiteral(" (#%1, %2)").arg(ch.name, st.guild(ch.guildId).name);
    else if (ch.type == ChannelType::GroupDM)
        title += QStringLiteral(" (%1)").arg(st.channelTitle(channelId));
    QString body = Markdown::toPlain(m->content, ch.guildId);
    if (body.isEmpty() && !m->attachments.isEmpty())
        body = tr("Sent an attachment");
    m_notifier->notify(title, body, channelId);
}

void MainWindow::newMessage()
{
    QDialog dlg(this);
    dlg.setWindowTitle(tr("New Message"));
    auto *lay = new QVBoxLayout(&dlg);
    auto *to = new QLineEdit(&dlg);
    to->setPlaceholderText(tr("To: name or username"));
    auto *list = new QListWidget(&dlg);
    list->setIconSize(QSize(24, 24));
    lay->addWidget(to);
    lay->addWidget(list);
    const Store &st = Store::instance();
    QStringList people;
    for (auto it = st.relationships().begin(); it != st.relationships().end(); ++it)
        if (it.value() == Relationship::Friend)
            people << it.key();
    for (const QString &c : st.privateChannels())
        for (const QString &r : st.channel(c).recipientIds)
            if (!people.contains(r))
                people << r;
    auto fill = [&] {
        list->clear();
        const QString q = to->text().trimmed();
        for (const QString &id : people) {
            const User u = st.user(id);
            if (!q.isEmpty() && !u.displayName().contains(q, Qt::CaseInsensitive) && !u.username.contains(q, Qt::CaseInsensitive))
                continue;
            auto *item = new QListWidgetItem(QIcon(QPixmap::fromImage(Images::avatar(id, QString(), 24, devicePixelRatioF()))),
                                             u.displayName() + QStringLiteral("  (") + u.username + QLatin1Char(')'), list);
            item->setData(Qt::UserRole, id);
        }
        list->setCurrentRow(0);
    };
    fill();
    connect(to, &QLineEdit::textChanged, &dlg, fill);
    connect(to, &QLineEdit::returnPressed, &dlg, &QDialog::accept);
    connect(list, &QListWidget::itemActivated, &dlg, &QDialog::accept);
    dlg.resize(320, 380);
    if (dlg.exec() != QDialog::Accepted || !list->currentItem())
        return;
    Client::instance().openDM(list->currentItem()->data(Qt::UserRole).toString(), [this](const QString &cid) { openChannel(cid); });
}

void MainWindow::runSearch()
{
    const QString q = m_title->search->text().trimmed();
    if (q.isEmpty() || m_channel.isEmpty())
        return;
    const Channel ch = Store::instance().channel(m_channel);
    if (!m_results) {
        m_results = new QListWidget(this);
        m_results->setWordWrap(true);
        m_results->setStyleSheet(QStringLiteral("QListWidget { border: 1px solid %1; border-radius: 6px; padding: 3px; }"
                                                "QListWidget::item { padding: 5px; border-bottom: 1px solid %2; }"
                                                "QListWidget::item:selected { background: #3d7fd8; color: white; }")
                                     .arg(Style::c().fieldBorder.name(), Style::c().listLine.name()));
        connect(m_results, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            const QString cid = item->data(Qt::UserRole).toString();
            const QString mid = item->data(Qt::UserRole + 1).toString();
            if (cid.isEmpty())
                return;
            m_results->hide();
            openChannel(cid);
            m_chat->jumpTo(mid);
        });
    }
    m_results->clear();
    m_results->addItem(tr("Searching for “%1”…").arg(q));
    const QPoint at = m_title->mapTo(this, QPoint(m_title->search->x(), m_title->height()));
    m_results->setGeometry(at.x(), at.y() + 2, qMax(320, m_title->search->width() + 60), 360);
    m_results->show();
    m_results->raise();
    QPointer<QListWidget> results = m_results;
    Client::instance().search(ChannelType::isPrivate(ch.type) ? QString() : ch.guildId, m_channel, q,
                              [results, q](const QVector<Message> &msgs, int total) {
                                  if (!results)
                                      return;
                                  results->clear();
                                  const Store &st = Store::instance();
                                  auto *head = new QListWidgetItem((total == 1 ? QObject::tr("1 result for “%1”").arg(q) : QObject::tr("%1 results for “%2”").arg(total).arg(q)), results);
                                  head->setFlags(Qt::NoItemFlags);
                                  for (const Message &m : msgs) {
                                      const Channel c = st.channel(m.channelId);
                                      QString where = ChannelType::isPrivate(c.type) ? st.channelTitle(m.channelId) : QStringLiteral("#") + c.name;
                                      auto *item = new QListWidgetItem(
                                          QStringLiteral("%1 · %2 · %3\n%4")
                                              .arg(st.displayName(m.authorId, c.guildId), where,
                                                   QLocale().toString(m.timestamp, QLocale::ShortFormat), Markdown::toPlain(m.content, c.guildId)),
                                          results);
                                      item->setData(Qt::UserRole, m.channelId);
                                      item->setData(Qt::UserRole + 1, m.id);
                                  }
                              });
}

void MainWindow::buildMenus()
{
    m_menuBar = new QMenuBar(this);
    const QString mode = QSettings().value(QStringLiteral("Window/MenuBar"), QStringLiteral("auto")).toString();
    m_menuBar->setNativeMenuBar(mode != QLatin1String("window"));
    auto addMenu = [this](const QString &title) {
        QMenu *m = m_menuBar->addMenu(title);
        m->setStyleSheet(Style::instance().menuStyleSheet());
        return m;
    };
    auto act = [this](QMenu *menu, const QString &text, const QKeySequence &key, auto fn) {
        QAction *a = menu->addAction(text);
        a->setShortcut(key);
        a->setShortcutContext(Qt::ApplicationShortcut);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        return a;
    };

    const QString appName = Style::appDisplayName(QStringLiteral("mavernix-messages"), tr("Messages"));
    QMenu *app = addMenu(appName);
    act(app, tr("About %1").arg(appName), QKeySequence(), [this, appName] {
        QMessageBox::about(this, tr("About %1").arg(appName),
                           tr("<b>%1</b> %2<br>A classic messaging client for Mavernix.<br><br>"
                              "Not made by or affiliated with Discord.")
                               .arg(appName, QApplication::applicationVersion()));
    });
    app->addSeparator();
    act(app, tr("Preferences…"), QKeySequence(Qt::CTRL | Qt::Key_Comma), [this] { (new PreferencesDialog(this))->show(); });
    QMenu *status = app->addMenu(tr("My Status"));
    status->setStyleSheet(Style::instance().menuStyleSheet());
    auto *group = new QActionGroup(this);
    const QList<QPair<QString, QString>> statuses = {{QStringLiteral("online"), tr("Available")},
                                                     {QStringLiteral("idle"), tr("Away")},
                                                     {QStringLiteral("dnd"), tr("Do Not Disturb")},
                                                     {QStringLiteral("invisible"), tr("Invisible")}};
    for (const auto &s : statuses) {
        QAction *a = status->addAction(s.second);
        a->setCheckable(true);
        a->setData(s.first);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [k = s.first] { Client::instance().setStatus(k); });
    }
    connect(status, &QMenu::aboutToShow, this, [group] {
        for (QAction *a : group->actions())
            a->setChecked(a->data().toString() == Store::instance().myStatus());
    });
    app->addSeparator();
    act(app, tr("Sign Out"), QKeySequence(), [] { Client::instance().signOut(); });
    act(app, tr("Quit %1").arg(appName), QKeySequence(Qt::CTRL | Qt::Key_Q), [] { QApplication::quit(); });

    QMenu *file = addMenu(tr("File"));
    act(file, tr("New Message"), QKeySequence(Qt::CTRL | Qt::Key_N), [this] { newMessage(); });
    act(file, tr("Join a Server…"), QKeySequence(), [this] {
        bool ok = false;
        const QString code = QInputDialog::getText(this, tr("Join a Server"), tr("Invite link or code:"), QLineEdit::Normal, QString(), &ok);
        if (ok && !code.trimmed().isEmpty())
            Client::instance().joinInvite(code, [this](const QString &err) {
                if (!err.isEmpty())
                    QMessageBox::warning(this, tr("Join a Server"), err);
            });
    });
    act(file, tr("New Thread…"), QKeySequence(), [this] {
        if (m_channel.isEmpty() || Store::instance().channel(m_channel).guildId.isEmpty())
            return;
        bool ok = false;
        const QString name = QInputDialog::getText(this, tr("New Thread"), tr("Thread name:"), QLineEdit::Normal, QString(), &ok);
        if (ok && !name.trimmed().isEmpty())
            Client::instance().createThread(m_channel, QString(), name.trimmed());
    });
    file->addSeparator();
    act(file, tr("Send File…"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A), [this] {
        m_composer->attachFiles(QFileDialog::getOpenFileNames(this, tr("Send File")));
    });
    act(file, tr("Mark All as Read"), QKeySequence(), [] {
        Store &st = Store::instance();
        for (const QString &c : st.privateChannels())
            if (st.isUnread(c))
                Client::instance().ack(c, st.channel(c).lastMessageId);
    });
    file->addSeparator();
    act(file, tr("Close Window"), QKeySequence(Qt::CTRL | Qt::Key_W), [this] { close(); });

    QMenu *edit = addMenu(tr("Edit"));
    act(edit, tr("Undo"), QKeySequence::Undo, [this] { m_composer->field()->undo(); });
    act(edit, tr("Redo"), QKeySequence::Redo, [this] { m_composer->field()->redo(); });
    edit->addSeparator();
    act(edit, tr("Cut"), QKeySequence::Cut, [] {
        if (auto *w = qobject_cast<QPlainTextEdit *>(QApplication::focusWidget()))
            w->cut();
        else if (auto *l = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
            l->cut();
    });
    act(edit, tr("Copy"), QKeySequence::Copy, [] {
        if (auto *w = qobject_cast<QPlainTextEdit *>(QApplication::focusWidget()))
            w->copy();
        else if (auto *l = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
            l->copy();
    });
    act(edit, tr("Paste"), QKeySequence::Paste, [] {
        if (auto *w = qobject_cast<QPlainTextEdit *>(QApplication::focusWidget()))
            w->paste();
        else if (auto *l = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
            l->paste();
    });
    act(edit, tr("Select All"), QKeySequence::SelectAll, [] {
        if (auto *w = qobject_cast<QPlainTextEdit *>(QApplication::focusWidget()))
            w->selectAll();
        else if (auto *l = qobject_cast<QLineEdit *>(QApplication::focusWidget()))
            l->selectAll();
    });
    edit->addSeparator();
    act(edit, tr("Find…"), QKeySequence::Find, [this] { m_title->search->edit()->setFocus(); });
    act(edit, tr("Jump to Conversation…"), QKeySequence(Qt::CTRL | Qt::Key_K), [this] {
        m_title->search->edit()->setFocus();
        m_title->search->edit()->selectAll();
    });
    act(edit, tr("Edit Last Message"), QKeySequence(), [this] {
        const QString id = m_chat->lastOwnMessage();
        if (!id.isEmpty())
            m_composer->startEdit(id);
    });

    QMenu *view = addMenu(tr("View"));
    act(view, tr("Messages"), QKeySequence(Qt::CTRL | Qt::Key_1), [this] { m_sidebar->setMode(Sidebar::DMs); });
    act(view, tr("Servers"), QKeySequence(Qt::CTRL | Qt::Key_2), [this] { m_sidebar->setMode(Sidebar::Servers); });
    view->addSeparator();
    act(view, tr("Previous Conversation"), QKeySequence(Qt::ALT | Qt::Key_Up), [this] { m_sidebar->selectNext(-1); });
    act(view, tr("Next Conversation"), QKeySequence(Qt::ALT | Qt::Key_Down), [this] { m_sidebar->selectNext(1); });
    view->addSeparator();
    act(view, tr("Show People"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_U), [this] {
        m_title->details->setChecked(!m_title->details->isChecked());
        emit m_title->details->clicked();
    });
    act(view, tr("Show Pinned Messages"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P), [this] {
        m_title->pins->setChecked(!m_title->pins->isChecked());
        emit m_title->pins->clicked();
    });
    view->addSeparator();
    QMenu *bubbles = view->addMenu(tr("Bubble Colours"));
    bubbles->setStyleSheet(Style::instance().menuStyleSheet());
    auto *bgroup = new QActionGroup(this);
    const QStringList bnames = {tr("A Colour for Each Person"), tr("Role Colours"), tr("Classic Grey")};
    for (int i = 0; i < 3; ++i) {
        QAction *a = bubbles->addAction(bnames[i]);
        a->setCheckable(true);
        a->setChecked(int(Style::instance().bubbleColors()) == i);
        bgroup->addAction(a);
        connect(a, &QAction::triggered, this, [i] { Style::instance().setBubbleColors(Style::BubbleColors(i)); });
    }
    QMenu *look = view->addMenu(tr("Appearance"));
    look->setStyleSheet(Style::instance().menuStyleSheet());
    auto *lgroup = new QActionGroup(this);
    const QStringList lnames = {tr("Automatic"), tr("Light"), tr("Dark")};
    for (int i = 0; i < 3; ++i) {
        QAction *a = look->addAction(lnames[i]);
        a->setCheckable(true);
        a->setChecked(int(Style::instance().mode()) == i);
        lgroup->addAction(a);
        connect(a, &QAction::triggered, this, [i] { Style::instance().setMode(Style::Mode(i)); });
    }
    view->addSeparator();
    act(view, tr("Make Text Bigger"), QKeySequence(Qt::CTRL | Qt::Key_Plus), [] { Style::instance().setTextSize(Style::instance().textSize() + 1); });
    act(view, tr("Make Text Smaller"), QKeySequence(Qt::CTRL | Qt::Key_Minus), [] { Style::instance().setTextSize(Style::instance().textSize() - 1); });

    QMenu *buddies = addMenu(tr("Buddies"));
    act(buddies, tr("Show Buddy List"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B), [this] {
        if (!m_buddies) {
            m_buddies = new BuddyList(this);
            connect(m_buddies, &BuddyList::messageRequested, this, [this](const QString &uid) {
                Client::instance().openDM(uid, [this](const QString &cid) {
                    openChannel(cid);
                    raise();
                    activateWindow();
                });
            });
        }
        m_buddies->show();
        m_buddies->raise();
    });
    act(buddies, tr("Show Profile"), QKeySequence(Qt::CTRL | Qt::Key_I), [this] {
        const Channel ch = Store::instance().channel(m_channel);
        if (ch.type == ChannelType::DM)
            showProfile(ch.recipientIds.value(0), m_title->mapToGlobal(QPoint(m_title->width() - 320, m_title->height())));
    });

    QMenu *format = addMenu(tr("Format"));
    act(format, tr("Bold"), QKeySequence::Bold, [this] { m_composer->wrapSelection(QStringLiteral("**")); });
    act(format, tr("Italic"), QKeySequence::Italic, [this] { m_composer->wrapSelection(QStringLiteral("*")); });
    act(format, tr("Underline"), QKeySequence::Underline, [this] { m_composer->wrapSelection(QStringLiteral("__")); });
    act(format, tr("Strikethrough"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_X), [this] { m_composer->wrapSelection(QStringLiteral("~~")); });
    act(format, tr("Code"), QKeySequence(Qt::CTRL | Qt::Key_E), [this] { m_composer->wrapSelection(QStringLiteral("`")); });
    act(format, tr("Spoiler"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), [this] { m_composer->wrapSelection(QStringLiteral("||")); });

    QMenu *window = addMenu(tr("Window"));
    act(window, tr("Minimize"), QKeySequence(Qt::CTRL | Qt::Key_M), [this] { showMinimized(); });
    act(window, tr("Zoom"), QKeySequence(), [this] { isMaximized() ? showNormal() : showMaximized(); });

    QMenu *help = addMenu(tr("Help"));
    act(help, tr("Keyboard Shortcuts"), QKeySequence(Qt::CTRL | Qt::Key_Slash), [this] {
        QMessageBox::information(this, tr("Keyboard Shortcuts"),
                                 tr("Return — send   ·   Shift+Return — new line\n"
                                    "Up (empty field) — edit your last message\n"
                                    "Esc — cancel reply or edit\n"
                                    "Ctrl+K — jump to a conversation\n"
                                    "Alt+Up / Alt+Down — previous / next conversation\n"
                                    "Ctrl+1 / Ctrl+2 — Messages / Servers\n"
                                    "Ctrl+N — new message   ·   Ctrl+Shift+B — buddies\n"
                                    "Ctrl+B / I / U / E — bold, italic, underline, code\n"
                                    "@ # : — complete people, channels and emoji"));
    });

    if (!m_menuBar->isNativeMenuBar()) {
        m_menuBar->hide();
        connect(m_title, &TitleBar::contextMenuAt, this, [this](const QPoint &g) {
            QMenu menu(this);
            menu.setStyleSheet(Style::instance().menuStyleSheet());
            for (QAction *a : m_menuBar->actions())
                menu.addAction(a);
            menu.exec(g);
        });
    }
}

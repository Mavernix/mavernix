#include "Compose.h"
#include "AquaFileDialog.h"
#include "Account.h"
#include "Notes.h"
#include "Panels.h"

#include "AquaApp.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QSet>
#include <QTextDocumentFragment>
#include <QMimeData>
#include <QMimeDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QUrlQuery>
#include <QVBoxLayout>

using namespace Aqua;

static QString esc(const QString &s)
{
    return s.toHtmlEscaped();
}

static QString sizeText(qint64 n)
{
    return QLocale().formattedDataSize(n, 1, QLocale::DataSizeTraditionalFormat);
}

MessageView::MessageView(QWidget *parent)
    : QTextBrowser(parent)
{
    setFrameShape(QFrame::NoFrame);
    setOpenLinks(false);
    setOpenExternalLinks(false);
    document()->setDocumentMargin(14);
    connect(this, &QTextBrowser::anchorClicked, this, [this](const QUrl &url) {
        if (url.scheme() == QLatin1String("attach")) {
            const int i = url.path().toInt();
            QMenu menu(this);
            menu.addAction(tr("Open Attachment"), this, [this, i] {
                const Mime::Attachment &a = m_msg.attachments.value(i);
                const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation) + QStringLiteral("/Mavernix Mail");
                QDir().mkpath(dir);
                QFile f(dir + QLatin1Char('/') + QFileInfo(a.filename).fileName());
                if (f.open(QIODevice::WriteOnly)) {
                    f.write(a.data);
                    f.close();
                    QDesktopServices::openUrl(QUrl::fromLocalFile(f.fileName()));
                }
            });
            menu.addAction(tr("Save Attachment…"), this, [this, i] { saveAttachment(i); });
            menu.addAction(tr("Save All Attachments…"), this, &MessageView::saveAll);
            menu.exec(QCursor::pos());
        } else if (url.scheme() == QLatin1String("mavernix")) {
            m_remoteAllowed = true;
            loadRemote();
        } else if (url.scheme() == QLatin1String("mailto")) {
            ComposeWindow::Draft d;
            d.to = url.path();
            const QUrlQuery q(url);
            d.subject = q.queryItemValue(QStringLiteral("subject"), QUrl::FullyDecoded);
            d.body = q.queryItemValue(QStringLiteral("body"), QUrl::FullyDecoded);
            d.cc = q.queryItemValue(QStringLiteral("cc"), QUrl::FullyDecoded);
            ComposeWindow::open(d);
        } else if (url.scheme() == QLatin1String("http") || url.scheme() == QLatin1String("https")) {
            QDesktopServices::openUrl(url);
        }
    });
}

void MessageView::clearMessage()
{
    m_has = false;
    m_msg = Mime::Message();
    clear();
}

void MessageView::showText(const QString &text)
{
    m_has = false;
    setHtml(QStringLiteral("<div align=center style='color:#808080; margin-top:40px'>%1</div>").arg(esc(text)));
}

void MessageView::showMessage(const Mime::Message &m, bool sentMailbox)
{
    m_msg = m;
    m_has = true;
    m_sent = sentMailbox;
    m_remote.clear();
    m_remoteAllowed = QSettings().value(QStringLiteral("LoadRemoteImages"), false).toBool();
    render();
    if (m_remoteAllowed && m_hasRemote)
        loadRemote();
}

static QString linkify(const QString &escaped)
{
    static const QRegularExpression url(QStringLiteral("(https?://[^\\s<>\"']+[^\\s<>\"'.,;:!?)])"));
    static const QRegularExpression mail(QStringLiteral("([A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\\.[A-Za-z]{2,})"));
    QString s = escaped;
    s.replace(url, QStringLiteral("<a href=\"\\1\">\\1</a>"));
    QString out;
    int pos = 0;
    auto it = mail.globalMatch(s);
    while (it.hasNext()) {
        const auto m = it.next();
        const QString before = s.mid(pos, m.capturedStart() - pos);
        const bool inLink = before.lastIndexOf(QLatin1String("<a ")) > before.lastIndexOf(QLatin1String("</a>"));
        out += before;
        out += inLink ? m.captured(1) : QStringLiteral("<a href=\"mailto:%1\">%1</a>").arg(m.captured(1));
        pos = int(m.capturedEnd());
    }
    return out + s.mid(pos);
}

static QString textToHtml(const QString &text)
{
    static const QStringList colours = {QStringLiteral("#2b4cd6"), QStringLiteral("#0a8b0a"), QStringLiteral("#c4171d")};
    QString out;
    int level = 0;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        QString line = raw;
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        int q = 0;
        QString rest = line;
        while (rest.startsWith(QLatin1Char('>'))) {
            ++q;
            rest = rest.mid(1);
            if (rest.startsWith(QLatin1Char(' ')))
                rest = rest.mid(1);
        }
        while (level < q) {
            out += QStringLiteral("<blockquote style='margin:0 0 0 6px; padding-left:8px; border-left:2px solid %1; color:%1'>")
                       .arg(colours[level % 3]);
            ++level;
        }
        while (level > q) {
            out += QStringLiteral("</blockquote>");
            --level;
        }
        QString h = linkify(esc(rest));
        h.replace(QStringLiteral("  "), QStringLiteral("&nbsp; "));
        out += h + QStringLiteral("<br>");
    }
    while (level-- > 0)
        out += QStringLiteral("</blockquote>");
    return out;
}

static QString cleanHtml(const QString &html)
{
    QString h = html;
    static const QRegularExpression body(QStringLiteral("<body[^>]*>(.*)</body>"),
                                         QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    const auto m = body.match(h);
    if (m.hasMatch())
        h = m.captured(1);
    static const QRegularExpression drop(QStringLiteral("<(script|iframe|object|embed|form|style|head|title)\\b[^>]*>.*?</\\1>"),
                                         QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption);
    h.remove(drop);
    return h;
}

void MessageView::render()
{
    const Colors &c = Theme::c();
    const QString label = c.dark ? QStringLiteral("#9a9a9a") : QStringLiteral("#7f7f7f");
    const QString fg = c.dark ? QStringLiteral("#e6e6e6") : QStringLiteral("#000000");
    auto addrs = [fg](const QList<Mime::Address> &l) {
        QStringList out;
        for (const Mime::Address &a : l)
            out << QStringLiteral("<a href=\"mailto:%1\" style='color:%3; text-decoration:none'>%2</a>")
                       .arg(esc(a.email), esc(a.display()), fg);
        return out.join(QStringLiteral(", "));
    };
    QString h = QStringLiteral("<html><body style='color:%1; font-family:\"%2\"; font-size:12px'>").arg(fg, Theme::family());
    h += QStringLiteral("<table cellspacing=0 cellpadding=1 style='font-size:12px'>");
    auto row = [&](const QString &k, const QString &v, bool bold = false) {
        if (v.isEmpty())
            return;
        h += QStringLiteral("<tr><td align=right style='color:%1; font-weight:bold; padding-right:6px'>%2</td><td%3>%4</td></tr>")
                 .arg(label, esc(k), bold ? QStringLiteral(" style='font-weight:bold'") : QString(), v);
    };
    row(tr("From:"), addrs({m_msg.from}));
    row(tr("Subject:"), esc(m_msg.subject), true);
    row(tr("Date:"), esc(QLocale(QLocale::English).toString(m_msg.date.toLocalTime(), Theme::mavericks() ? QStringLiteral("MMMM d, yyyy 'at' h:mm:ss AP t")
                                                                                                 : QStringLiteral("MMMM d, yyyy h:mm:ss AP t"))));
    row(tr("To:"), addrs(m_msg.to));
    row(tr("Cc:"), addrs(m_msg.cc));
    if (!m_msg.replyTo.isEmpty() && m_msg.replyTo.value(0).email != m_msg.from.email)
        row(tr("Reply-To:"), addrs(m_msg.replyTo));
    h += QStringLiteral("</table><hr style='color:#d0d0d0'>");

    QString body;
    if (!m_msg.html.isEmpty()) {
        body = cleanHtml(m_msg.html);
        static const QRegularExpression remote(QStringLiteral("<img[^>]+src\\s*=\\s*[\"']?https?:"), QRegularExpression::CaseInsensitiveOption);
        m_hasRemote = remote.match(body).hasMatch();
    } else {
        body = textToHtml(m_msg.text);
        m_hasRemote = false;
    }
    if (m_hasRemote && !m_remoteAllowed)
        h += QStringLiteral("<table width=100% cellpadding=4 style='background:%1'><tr><td style='font-size:11px'>%2 "
                            "<a href='mavernix:load-images'>%3</a></td></tr></table><br>")
                 .arg(c.dark ? QStringLiteral("#3a3a2a") : QStringLiteral("#fff8c4"), esc(tr("Mail has blocked remote images in this message.")),
                      esc(tr("Load Images")));
    h += body;

    if (!m_msg.attachments.isEmpty()) {
        h += QStringLiteral("<br><hr style='color:#d0d0d0'>");
        for (int i = 0; i < m_msg.attachments.size(); ++i) {
            const Mime::Attachment &a = m_msg.attachments[i];
            const bool referenced = !a.contentId.isEmpty() && m_msg.html.contains(QStringLiteral("cid:") + QString::fromLatin1(a.contentId));
            if (a.type.startsWith("image/") && !referenced)
                h += QStringLiteral("<p><img src=\"attachimg:%1\"></p>").arg(i);
        }
        h += QStringLiteral("<p style='font-size:11px'>");
        for (int i = 0; i < m_msg.attachments.size(); ++i) {
            const Mime::Attachment &a = m_msg.attachments[i];
            h += QStringLiteral("<img src=\"attachicon:%1\" width=16 height=16> <a href=\"attach:%1\">%2</a> <span style='color:%3'>(%4)</span>&nbsp;&nbsp; ")
                     .arg(i)
                     .arg(esc(a.filename), label, sizeText(a.data.size()));
        }
        h += QStringLiteral("</p>");
    }
    h += QStringLiteral("</body></html>");
    document()->clear();
    setHtml(h);
}

QVariant MessageView::loadResource(int type, const QUrl &name)
{
    if (type != QTextDocument::ImageResource)
        return QTextBrowser::loadResource(type, name);
    const QString scheme = name.scheme();
    const int maxW = qMax(200, viewport()->width() - 40);
    auto fit = [maxW](QImage img) { return img.width() > maxW ? img.scaledToWidth(maxW, Qt::SmoothTransformation) : img; };
    if (scheme == QLatin1String("cid")) {
        const QByteArray id = name.toString().mid(4).toUtf8();
        for (const Mime::Attachment &a : m_msg.attachments)
            if (a.contentId == id || QUrl::fromPercentEncoding(id) == QString::fromLatin1(a.contentId))
                return fit(QImage::fromData(a.data));
        return QImage();
    }
    if (scheme == QLatin1String("attachimg"))
        return fit(QImage::fromData(m_msg.attachments.value(name.path().toInt()).data));
    if (scheme == QLatin1String("attachicon")) {
        const Mime::Attachment a = m_msg.attachments.value(name.path().toInt());
        const QMimeType mt = QMimeDatabase().mimeTypeForName(QString::fromLatin1(a.type));
        QIcon icon = QIcon::fromTheme(mt.iconName(), QIcon::fromTheme(mt.genericIconName()));
        if (icon.isNull())
            icon = QFileIconProvider().icon(QFileIconProvider::File);
        return icon.pixmap(16, 16).toImage();
    }
    if (scheme == QLatin1String("http") || scheme == QLatin1String("https")) {
        if (m_remote.contains(name))
            return fit(QImage::fromData(m_remote.value(name)));
        QImage blank(1, 1, QImage::Format_ARGB32);
        blank.fill(Qt::transparent);
        return blank;
    }
    return QImage();
}

void MessageView::loadRemote()
{
    if (!m_net)
        m_net = new QNetworkAccessManager(this);
    static const QRegularExpression img(QStringLiteral("<img[^>]+src\\s*=\\s*[\"']?(https?://[^\"' >]+)"), QRegularExpression::CaseInsensitiveOption);
    QSet<QString> urls;
    auto it = img.globalMatch(m_msg.html);
    while (it.hasNext() && urls.size() < 60)
        urls.insert(QTextDocumentFragment::fromHtml(it.next().captured(1)).toPlainText());
    render();
    if (urls.isEmpty())
        return;
    auto pending = std::make_shared<int>(int(urls.size()));
    const QByteArray id = m_msg.messageId;
    QPointer<MessageView> self = this;
    for (const QString &u : urls) {
        QNetworkRequest req{QUrl(u)};
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        req.setTransferTimeout(20000);
        QNetworkReply *r = m_net->get(req);
        connect(r, &QNetworkReply::finished, this, [self, r, pending, id, u] {
            r->deleteLater();
            if (!self || self->m_msg.messageId != id)
                return;
            if (r->error() == QNetworkReply::NoError)
                self->m_remote.insert(QUrl(u), r->readAll());
            if (--*pending == 0)
                self->render();
        });
    }
}

void MessageView::saveAttachment(int i)
{
    const Mime::Attachment a = m_msg.attachments.value(i);
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    const QString path = Aqua::getSaveFileName(window(), tr("Save Attachment"), dir + QLatin1Char('/') + QFileInfo(a.filename).fileName());
    if (path.isEmpty())
        return;
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(a.data);
}

void MessageView::saveAll()
{
    const QString dir = Aqua::getExistingDirectory(window(), tr("Save Attachments"),
                                                          QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    if (dir.isEmpty())
        return;
    for (const Mime::Attachment &a : m_msg.attachments) {
        QString path = dir + QLatin1Char('/') + QFileInfo(a.filename).fileName();
        for (int n = 2; QFile::exists(path); ++n)
            path = dir + QLatin1Char('/') + QFileInfo(a.filename).completeBaseName() + QStringLiteral(" %1.").arg(n) + QFileInfo(a.filename).suffix();
        QFile f(path);
        if (f.open(QIODevice::WriteOnly))
            f.write(a.data);
    }
}

ComposeWindow *ComposeWindow::open(const Draft &d)
{
    auto *w = new ComposeWindow(d);
    w->show();
    w->raise();
    w->activateWindow();
    return w;
}

ComposeWindow::ComposeWindow(const Draft &d)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAcceptDrops(true);
    QHBoxLayout *tl = titleBar()->toolbarLayout();
    tl->addWidget(NotesUi::toolButton(NotesUi::icon(QStringLiteral("send")), tr("Send"), this, [this] { send(); }));
    tl->addWidget(NotesUi::toolButton(NotesUi::icon(QStringLiteral("attach")), tr("Attach"), this, [this] {
        attach(Aqua::getOpenFileNames(this, tr("Attach Files"), QDir::homePath()));
    }));
    tl->addWidget(NotesUi::toolButton(NotesUi::icon(QStringLiteral("fonts")), tr("Fonts"), this, [] { NotesUi::showFonts(); }));
    tl->addWidget(NotesUi::toolButton(NotesUi::icon(QStringLiteral("colors")), tr("Colors"), this, [] { NotesUi::showColors(); }));
    tl->addWidget(NotesUi::toolButton(NotesUi::icon(QStringLiteral("draft")), tr("Save As Draft"), this, [this] { saveDraft(); }));
    tl->addStretch();
    titleBar()->setToolbarVisible(true);

    auto *central = new QWidget;
    auto *v = new QVBoxLayout(central);
    v->setContentsMargins(0, 0, 0, 0);
    v->setSpacing(0);
    auto *head = new QWidget;
    head->setAutoFillBackground(true);
    auto *grid = new QGridLayout(head);
    grid->setContentsMargins(12, 10, 12, 10);
    grid->setHorizontalSpacing(6);
    grid->setVerticalSpacing(5);
    auto label = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setFont(Theme::font(13));
        l->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        l->setMinimumWidth(70);
        return l;
    };
    auto field = [] {
        auto *e = new QLineEdit;
        e->setFont(Theme::font(13));
        return e;
    };
    m_to = field();
    m_cc = field();
    m_bcc = field();
    m_subject = field();
    m_from = new QComboBox;
    m_from->setFont(Theme::font(13));
    for (Account *a : Accounts::instance().all())
        m_from->addItem(QStringLiteral("%1 <%2>").arg(a->info().fullName, a->info().email), a->id());
    if (!d.account.isEmpty())
        m_from->setCurrentIndex(qMax(0, m_from->findData(d.account)));
    grid->addWidget(label(tr("To:")), 0, 0);
    grid->addWidget(m_to, 0, 1);
    grid->addWidget(label(tr("Cc:")), 1, 0);
    grid->addWidget(m_cc, 1, 1);
    m_bccRow = new QWidget;
    auto *bh = new QHBoxLayout(m_bccRow);
    bh->setContentsMargins(0, 0, 0, 0);
    bh->addWidget(m_bcc);
    QLabel *bccLabel = label(tr("Bcc:"));
    grid->addWidget(bccLabel, 2, 0);
    grid->addWidget(m_bccRow, 2, 1);
    grid->addWidget(label(tr("Subject:")), 3, 0);
    grid->addWidget(m_subject, 3, 1);
    QLabel *fromLabel = label(tr("From:"));
    grid->addWidget(fromLabel, 4, 0);
    grid->addWidget(m_from, 4, 1, Qt::AlignLeft);
    const bool showBcc = !d.bcc.isEmpty() || QSettings().value(QStringLiteral("ShowBcc")).toBool();
    m_bccRow->setVisible(showBcc);
    bccLabel->setVisible(showBcc);
    fromLabel->setVisible(m_from->count() > 1);
    m_from->setVisible(m_from->count() > 1);
    v->addWidget(head);
    auto *line = new QFrame;
    line->setFrameShape(QFrame::HLine);
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("background:#b5b5b5; border:none"));
    v->addWidget(line);

    m_body = new QTextEdit;
    m_body->setFrameShape(QFrame::NoFrame);
    m_body->setAcceptRichText(true);
    QFont bf = Theme::font(13);
    bf.setFamily(QStringLiteral("Helvetica"));
    m_body->document()->setDefaultFont(bf);
    m_body->document()->setDocumentMargin(12);
    v->addWidget(m_body, 1);
    m_attachList = new QListWidget;
    m_attachList->setViewMode(QListView::IconMode);
    m_attachList->setFlow(QListView::LeftToRight);
    m_attachList->setIconSize(QSize(32, 32));
    m_attachList->setFixedHeight(76);
    m_attachList->setFrameShape(QFrame::NoFrame);
    m_attachList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_attachList, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QListWidgetItem *it = m_attachList->itemAt(p);
        if (!it)
            return;
        QMenu menu(this);
        menu.addAction(tr("Remove Attachment"), this, [this, it] {
            m_attachments.removeAt(m_attachList->row(it));
            refreshAttachments();
        });
        menu.exec(m_attachList->viewport()->mapToGlobal(p));
    });
    v->addWidget(m_attachList);
    setCentralWidget(central);

    m_to->setText(d.to);
    m_cc->setText(d.cc);
    m_bcc->setText(d.bcc);
    m_subject->setText(d.subject);
    m_inReplyTo = d.inReplyTo;
    m_references = d.references;
    m_attachments = d.attachments;
    m_html = d.html;
    if (!d.html.isEmpty()) {
        m_body->setHtml(QStringLiteral("<p>%1</p>").arg(d.body.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"))) + d.html);
    } else {
        m_body->setPlainText(d.body);
    }
    m_body->moveCursor(QTextCursor::Start);
    refreshAttachments();

    connect(m_subject, &QLineEdit::textChanged, this, &ComposeWindow::updateTitle);
    for (QLineEdit *e : {m_to, m_cc, m_bcc, m_subject})
        connect(e, &QLineEdit::textEdited, this, [this] { m_dirty = true; });
    connect(m_body, &QTextEdit::textChanged, this, [this] { m_dirty = true; });
    updateTitle();
    m_dirty = false;

    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = tr("Mail");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.icon = QApplication::windowIcon();
    info.preferences = [] { AccountsWindow::instance()->show(); };
    addAppMenu(bar, this, info);
    QMenu *file = bar->addMenu(tr("File"));
    file->addAction(tr("New Message"), QKeySequence::New, [] { ComposeWindow::open(Draft()); });
    file->addAction(tr("Attach Files…"), QKeySequence(QStringLiteral("Ctrl+Shift+A")), this, [this] {
        attach(Aqua::getOpenFileNames(this, tr("Attach Files"), QDir::homePath()));
    });
    file->addAction(tr("Save As Draft"), QKeySequence::Save, this, [this] { saveDraft(); });
    file->addSeparator();
    file->addAction(tr("Close"), QKeySequence::Close, this, &QWidget::close);
    QMenu *edit = bar->addMenu(tr("Edit"));
    edit->addAction(tr("Undo"), QKeySequence::Undo, m_body, &QTextEdit::undo);
    edit->addAction(tr("Redo"), QKeySequence::Redo, m_body, &QTextEdit::redo);
    edit->addSeparator();
    edit->addAction(tr("Cut"), QKeySequence::Cut, m_body, &QTextEdit::cut);
    edit->addAction(tr("Copy"), QKeySequence::Copy, m_body, &QTextEdit::copy);
    edit->addAction(tr("Paste"), QKeySequence::Paste, m_body, &QTextEdit::paste);
    edit->addAction(tr("Select All"), QKeySequence::SelectAll, m_body, &QTextEdit::selectAll);
    QMenu *view = bar->addMenu(tr("View"));
    QAction *bccAct = view->addAction(tr("Bcc Address Field"), this, [this, bccLabel](bool on) {
        m_bccRow->setVisible(on);
        bccLabel->setVisible(on);
        QSettings().setValue(QStringLiteral("ShowBcc"), on);
    });
    bccAct->setCheckable(true);
    bccAct->setChecked(showBcc);
    QMenu *message = bar->addMenu(tr("Message"));
    message->addAction(tr("Send"), QKeySequence(QStringLiteral("Ctrl+Shift+D")), this, [this] { send(); });
    QMenu *format = bar->addMenu(tr("Format"));
    format->addAction(tr("Show Fonts"), QKeySequence(QStringLiteral("Ctrl+T")), [] { NotesUi::showFonts(); });
    format->addAction(tr("Show Colors"), QKeySequence(QStringLiteral("Ctrl+Shift+C")), [] { NotesUi::showColors(); });
    format->addSeparator();
    format->addAction(tr("Bold"), QKeySequence::Bold, this, [this] {
        m_body->setFontWeight(m_body->fontWeight() > QFont::Normal ? QFont::Normal : QFont::Bold);
    });
    format->addAction(tr("Italic"), QKeySequence::Italic, this, [this] { m_body->setFontItalic(!m_body->fontItalic()); });
    format->addAction(tr("Underline"), QKeySequence::Underline, this, [this] { m_body->setFontUnderline(!m_body->fontUnderline()); });
    format->addSeparator();
    format->addAction(tr("Make Plain Text"), QKeySequence(QStringLiteral("Ctrl+Shift+T")), this, [this] {
        const QString t = m_body->toPlainText();
        m_html.clear();
        m_body->setPlainText(t);
    });
    addWindowMenu(bar, this);
    publishMenus();
    restoreFrame(QStringLiteral("Compose"), QSize(700, 560));
    (d.to.isEmpty() ? static_cast<QWidget *>(m_to) : static_cast<QWidget *>(m_body))->setFocus();
}

void ComposeWindow::updateTitle()
{
    setTitle(m_subject->text().trimmed().isEmpty() ? tr("New Message") : m_subject->text().trimmed());
}

Account *ComposeWindow::account() const
{
    Account *a = Accounts::instance().find(m_from->currentData().toString());
    if (!a && !Accounts::instance().all().isEmpty())
        a = Accounts::instance().all().first();
    return a;
}

void ComposeWindow::attach(const QStringList &files)
{
    for (const QString &f : files) {
        QFile file(f);
        if (!QFileInfo(f).isFile() || !file.open(QIODevice::ReadOnly))
            continue;
        Mime::Attachment a;
        a.filename = QFileInfo(f).fileName();
        a.type = Mime::guessType(f);
        a.data = file.readAll();
        m_attachments << a;
        m_dirty = true;
    }
    refreshAttachments();
}

void ComposeWindow::refreshAttachments()
{
    m_attachList->clear();
    qint64 total = 0;
    for (const Mime::Attachment &a : m_attachments) {
        const QMimeType mt = QMimeDatabase().mimeTypeForName(QString::fromLatin1(a.type));
        QIcon icon = QIcon::fromTheme(mt.iconName(), QIcon::fromTheme(mt.genericIconName()));
        if (icon.isNull())
            icon = QFileIconProvider().icon(QFileIconProvider::File);
        auto *it = new QListWidgetItem(icon, QStringLiteral("%1\n%2").arg(a.filename, sizeText(a.data.size())), m_attachList);
        it->setFont(Theme::font(11));
        total += a.data.size();
    }
    m_attachList->setVisible(!m_attachments.isEmpty());
    if (total > 20 * 1024 * 1024)
        m_attachList->setToolTip(tr("These attachments are large (%1); some servers refuse messages over 20 MB.").arg(sizeText(total)));
}

Mime::Outgoing ComposeWindow::outgoing(QString *error) const
{
    Mime::Outgoing m;
    Account *a = account();
    if (a)
        m.from = Mime::Address{a->info().fullName, a->info().email};
    m.to = Mime::parseAddresses(m_to->text());
    m.cc = Mime::parseAddresses(m_cc->text());
    m.bcc = Mime::parseAddresses(m_bcc->text());
    m.subject = m_subject->text().trimmed();
    m.text = m_body->toPlainText();
    const QString html = m_body->toHtml();
    if (!m_html.isEmpty() || html.contains(QLatin1String("font-weight:")) || html.contains(QLatin1String("font-style:italic")) ||
        html.contains(QLatin1String("color:#")) || html.contains(QLatin1String("text-decoration")) || html.contains(QLatin1String("<img")) ||
        (html.contains(QLatin1String("font-family:'")) && html.count(QLatin1String("font-family:")) > 1))
        m.html = html;
    m.attachments = m_attachments;
    m.inReplyTo = m_inReplyTo;
    m.references = m_references;
    if (error) {
        static const QRegularExpression valid(QStringLiteral("^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$"));
        for (const auto *list : {&m.to, &m.cc, &m.bcc})
            for (const Mime::Address &x : *list)
                if (!valid.match(x.email).hasMatch()) {
                    *error = tr("“%1” is not a valid email address.").arg(x.email.isEmpty() ? x.name : x.email);
                    return m;
                }
        if (m.to.isEmpty() && m.cc.isEmpty() && m.bcc.isEmpty())
            *error = tr("This message has no recipients. Add at least one address in the To field.");
    }
    return m;
}

void ComposeWindow::send()
{
    Account *a = account();
    if (!a) {
        if (alert(this, tr("You don't have a mail account set up."), tr("Add an account in Mail › Preferences › Accounts to send mail."),
                  {tr("Add Account…"), tr("Cancel")}, 1) == 0)
            AccountsWindow::instance()->startNew();
        return;
    }
    QString error;
    Mime::Outgoing m = outgoing(&error);
    if (!error.isEmpty()) {
        alert(this, tr("This message can't be sent."), error, {tr("OK")});
        return;
    }
    if (m.subject.isEmpty() &&
        alert(this, tr("This message has no subject."), tr("Do you want to send it anyway?"), {tr("Send"), tr("Don't Send")}, 1) != 0)
        return;
    setEnabled(false);
    setTitle(tr("Sending: %1").arg(m.subject.isEmpty() ? tr("(No Subject)") : m.subject));
    QPointer<ComposeWindow> self = this;
    a->send(m, [self](bool ok, const QString &err) {
        if (!self)
            return;
        self->setEnabled(true);
        self->updateTitle();
        if (ok) {
            self->m_sent = true;
            self->close();
            return;
        }
        alert(self, tr("This message could not be delivered."), err, {tr("Edit Message")});
    });
}

void ComposeWindow::saveDraft(bool quiet)
{
    Account *a = account();
    Mailbox *drafts = a ? a->byRole(QStringLiteral("drafts")) : nullptr;
    if (!drafts) {
        if (!quiet)
            alert(this, tr("The draft can't be saved."), tr("Your account has no Drafts mailbox."), {tr("OK")});
        return;
    }
    Mime::Outgoing m = outgoing(nullptr);
    a->appendMessage(drafts->raw, "\\Draft \\Seen", Mime::build(m), nullptr);
    m_dirty = false;
}

void ComposeWindow::closeEvent(QCloseEvent *e)
{
    if (!m_sent && m_dirty && (!m_body->toPlainText().trimmed().isEmpty() || !m_subject->text().isEmpty())) {
        const int r = alert(this, tr("Do you want to save this message as a draft?"), tr("If you don't, your changes will be lost."),
                            {tr("Save"), tr("Cancel"), tr("Don't Save")}, 1);
        if (r == 1) {
            e->ignore();
            return;
        }
        if (r == 0)
            saveDraft(true);
    }
    saveFrame(QStringLiteral("Compose"));
    Window::closeEvent(e);
}

void ComposeWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void ComposeWindow::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile())
            files << u.toLocalFile();
    attach(files);
}

AccountsWindow *AccountsWindow::instance()
{
    static QPointer<AccountsWindow> w;
    if (!w)
        w = new AccountsWindow;
    return w;
}

AccountsWindow::AccountsWindow()
{
    setTitle(tr("Accounts"));
    titleBar()->setButtonsEnabled(true, true, false);
    auto *central = new QWidget;
    auto *h = new QHBoxLayout(central);
    h->setContentsMargins(14, 14, 14, 14);
    h->setSpacing(14);

    auto *left = new QVBoxLayout;
    left->setSpacing(0);
    m_list = new QListWidget;
    m_list->setFixedWidth(180);
    m_list->setIconSize(QSize(32, 32));
    m_list->setFont(Theme::font(12));
    left->addWidget(m_list, 1);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(0);
    auto *plus = new GradientButton(GradientButton::plus());
    auto *minus = new GradientButton(GradientButton::minus());
    buttons->addWidget(plus);
    buttons->addWidget(minus);
    buttons->addStretch();
    left->addLayout(buttons);
    h->addLayout(left);

    m_form = new QWidget;
    auto *form = new QFormLayout(m_form);
    form->setLabelAlignment(Qt::AlignRight);
    form->setHorizontalSpacing(8);
    form->setVerticalSpacing(6);
    auto edit = [] {
        auto *e = new QLineEdit;
        e->setFont(Theme::font(13));
        e->setMinimumWidth(240);
        return e;
    };
    auto sec = [] {
        auto *c = new QComboBox;
        c->addItems({tr("SSL"), tr("STARTTLS"), tr("None")});
        return c;
    };
    auto title = [](const QString &t) {
        auto *l = new QLabel(t);
        l->setFont(Theme::font(13, true));
        return l;
    };
    m_desc = edit();
    m_name = edit();
    m_email = edit();
    m_imapHost = edit();
    m_imapUser = edit();
    m_imapPass = edit();
    m_imapPass->setEchoMode(QLineEdit::Password);
    m_imapPort = edit();
    m_imapPort->setMaximumWidth(70);
    m_imapPort->setMinimumWidth(60);
    m_imapSec = sec();
    m_smtpHost = edit();
    m_smtpUser = edit();
    m_smtpPass = edit();
    m_smtpPass->setEchoMode(QLineEdit::Password);
    m_smtpPort = edit();
    m_smtpPort->setMaximumWidth(70);
    m_smtpPort->setMinimumWidth(60);
    m_smtpSec = sec();
    m_smtpUser->setPlaceholderText(tr("Same as incoming"));
    m_smtpPass->setPlaceholderText(tr("Same as incoming"));
    auto portRow = [](QLineEdit *port, QComboBox *security) {
        auto *w = new QWidget;
        auto *l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        l->addWidget(port);
        l->addWidget(security);
        l->addStretch();
        return w;
    };
    form->addRow(title(tr("Account Information")));
    form->addRow(tr("Description:"), m_desc);
    form->addRow(tr("Full Name:"), m_name);
    form->addRow(tr("Email Address:"), m_email);
    form->addRow(title(tr("Incoming Mail Server (IMAP)")));
    form->addRow(tr("Server:"), m_imapHost);
    form->addRow(tr("User Name:"), m_imapUser);
    form->addRow(tr("Password:"), m_imapPass);
    form->addRow(tr("Port:"), portRow(m_imapPort, m_imapSec));
    form->addRow(title(tr("Outgoing Mail Server (SMTP)")));
    form->addRow(tr("Server:"), m_smtpHost);
    form->addRow(tr("User Name:"), m_smtpUser);
    form->addRow(tr("Password:"), m_smtpPass);
    form->addRow(tr("Port:"), portRow(m_smtpPort, m_smtpSec));
    m_note = new QLabel;
    m_note->setWordWrap(true);
    m_note->setFont(Theme::font(11));
    m_note->setMaximumWidth(380);
    m_note->setMinimumHeight(46);
    m_note->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->addRow(m_note);
    auto *save = new QPushButton(tr("Save"));
    save->setDefault(true);
    auto *row = new QHBoxLayout;
    row->addStretch();
    row->addWidget(save);
    form->addRow(row);
    h->addWidget(m_form, 1);
    setCentralWidget(central);

    connect(m_email, &QLineEdit::editingFinished, this, [this] {
        if (m_loading || !m_imapHost->text().isEmpty())
            return;
        const AccountInfo g = Accounts::guess(m_name->text(), m_email->text());
        if (m_desc->text().isEmpty())
            m_desc->setText(g.description);
        m_imapHost->setText(g.imap.host);
        if (m_imapUser->text().isEmpty())
            m_imapUser->setText(g.imap.user);
        m_imapPort->setText(QString::number(g.imap.port));
        m_imapSec->setCurrentIndex(int(g.imap.security == Security::Ssl ? 0 : g.imap.security == Security::StartTls ? 1 : 2));
        m_smtpHost->setText(g.smtp.host);
        m_smtpPort->setText(QString::number(g.smtp.port));
        m_smtpSec->setCurrentIndex(int(g.smtp.security == Security::Ssl ? 0 : g.smtp.security == Security::StartTls ? 1 : 2));
    });
    connect(m_list, &QListWidget::currentRowChanged, this, &AccountsWindow::load);
    connect(plus, &GradientButton::clicked, this, &AccountsWindow::startNew);
    connect(minus, &GradientButton::clicked, this, [this] {
        if (m_id.isEmpty()) {
            fill();
            return;
        }
        Account *a = Accounts::instance().find(m_id);
        if (!a)
            return;
        if (alert(this, tr("Are you sure you want to remove the account “%1”?").arg(a->info().description),
                  tr("Its messages are removed from this computer; they stay on the server."), {tr("Remove"), tr("Cancel")}, 1) != 0)
            return;
        Accounts::instance().remove(m_id);
        fill();
    });
    connect(save, &QPushButton::clicked, this, &AccountsWindow::store);

    QMenuBar *bar = menuBar();
    AppInfo info;
    info.name = tr("Mail");
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.icon = QApplication::windowIcon();
    addAppMenu(bar, this, info);
    QMenu *file = bar->addMenu(tr("File"));
    file->addAction(tr("Close"), QKeySequence::Close, this, &QWidget::close);
    addWindowMenu(bar, this);
    publishMenus();
    fill();
    adjustSize();
}

void AccountsWindow::fill()
{
    m_loading = true;
    m_list->clear();
    for (Account *a : Accounts::instance().all()) {
        auto *it = new QListWidgetItem(NotesUi::icon(QStringLiteral("account")),
                                       QStringLiteral("%1\n%2").arg(a->info().description, a->info().email), m_list);
        it->setData(Qt::UserRole, a->id());
    }
    m_loading = false;
    if (m_list->count())
        m_list->setCurrentRow(0);
    else
        startNew();
}

void AccountsWindow::load(int row)
{
    if (m_loading)
        return;
    m_loading = true;
    m_id = m_list->item(row) ? m_list->item(row)->data(Qt::UserRole).toString() : QString();
    Account *a = Accounts::instance().find(m_id);
    const AccountInfo i = a ? a->info() : AccountInfo();
    m_desc->setText(i.description);
    m_name->setText(i.fullName);
    m_email->setText(i.email);
    m_imapHost->setText(i.imap.host);
    m_imapUser->setText(i.imap.user);
    m_imapPass->setText(i.imap.password);
    m_imapPort->setText(i.imap.port ? QString::number(i.imap.port) : QString());
    m_imapSec->setCurrentIndex(int(i.imap.security == Security::Ssl ? 0 : i.imap.security == Security::StartTls ? 1 : 2));
    m_smtpHost->setText(i.smtp.host);
    m_smtpUser->setText(i.smtp.user);
    m_smtpPass->setText(i.smtp.password);
    m_smtpPort->setText(i.smtp.port ? QString::number(i.smtp.port) : QString());
    m_smtpSec->setCurrentIndex(int(i.smtp.security == Security::Ssl ? 0 : i.smtp.security == Security::StartTls ? 1 : 2));
    const bool online = !i.imap.oauth.isEmpty();
    for (QLineEdit *e : {m_imapPass, m_smtpPass, m_smtpUser})
        e->setEnabled(!online);
    m_imapPass->setPlaceholderText(online ? tr("Signed in with Online Accounts") : QString());
    if (online)
        m_note->setText(tr("This account signs in through Online Accounts, so it needs no password here. "
                           "To sign out, remove it there and here."));
    else
    m_note->setText(Keychain::secure() ? tr("Passwords are kept in your keyring.")
                                       : tr("No keyring was found (secret-tool), so passwords are kept in a file only you can read: "
                                            "~/.config/Mavernix/Mail Passwords.ini."));
    m_loading = false;
}

void AccountsWindow::startNew()
{
    show();
    raise();
    activateWindow();
    clearForm();
    QTimer::singleShot(0, this, &AccountsWindow::chooseProvider);
}

void AccountsWindow::clearForm()
{
    m_loading = true;
    m_list->clearSelection();
    m_loading = false;
    m_id.clear();
    for (QLineEdit *e : {m_desc, m_name, m_email, m_imapHost, m_imapUser, m_imapPass, m_imapPort, m_smtpHost, m_smtpUser, m_smtpPass, m_smtpPort}) {
        e->clear();
        e->setEnabled(true);
    }
    m_imapPass->setPlaceholderText(QString());
    m_imapSec->setCurrentIndex(0);
    m_smtpSec->setCurrentIndex(1);
    m_note->setText(tr("Enter your name, email address and password. Mail fills in the servers for common providers; check them "
                       "with your provider if it can't connect."));
    m_name->setFocus();
}

void AccountsWindow::store()
{
    AccountInfo i;
    if (Account *a = Accounts::instance().find(m_id))
        i = a->info();
    i.description = m_desc->text().trimmed();
    i.fullName = m_name->text().trimmed();
    i.email = m_email->text().trimmed();
    if (i.description.isEmpty())
        i.description = i.email;
    auto sec = [](QComboBox *c) { return c->currentIndex() == 0 ? Security::Ssl : c->currentIndex() == 1 ? Security::StartTls : Security::None; };
    i.imap.host = m_imapHost->text().trimmed();
    i.imap.user = m_imapUser->text().trimmed();
    i.imap.password = m_imapPass->text();
    i.imap.security = sec(m_imapSec);
    i.imap.port = m_imapPort->text().toInt();
    if (!i.imap.port)
        i.imap.port = i.imap.security == Security::Ssl ? 993 : 143;
    i.smtp.host = m_smtpHost->text().trimmed();
    i.smtp.user = m_smtpUser->text().trimmed();
    i.smtp.password = m_smtpPass->text();
    i.smtp.security = sec(m_smtpSec);
    i.smtp.port = m_smtpPort->text().toInt();
    if (!i.smtp.port)
        i.smtp.port = i.smtp.security == Security::Ssl ? 465 : 587;
    if (i.email.isEmpty() || i.imap.host.isEmpty()) {
        alert(this, tr("Enter an email address and an incoming mail server."), QString(), {tr("OK")});
        return;
    }
    addChecked(i);
}

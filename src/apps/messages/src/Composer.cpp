#include "Composer.h"
#include "Chrome.h"
#include "Client.h"
#include "EmojiPicker.h"
#include "Images.h"
#include "Markdown.h"
#include "Store.h"
#include "Style.h"

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextBlock>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>

class ComposerEdit : public QPlainTextEdit {
public:
    explicit ComposerEdit(Composer *owner)
        : QPlainTextEdit(owner)
        , m_owner(owner)
    {
    }

protected:
    bool canInsertFromMimeData(const QMimeData *src) const override
    {
        return src->hasImage() || src->hasUrls() || QPlainTextEdit::canInsertFromMimeData(src);
    }
    void insertFromMimeData(const QMimeData *src) override
    {
        if (src->hasUrls()) {
            QStringList files;
            for (const QUrl &u : src->urls())
                if (u.isLocalFile())
                    files << u.toLocalFile();
            if (!files.isEmpty()) {
                m_owner->attachFiles(files);
                return;
            }
        }
        if (src->hasImage() && !src->hasText()) {
            const QImage img = qvariant_cast<QImage>(src->imageData());
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
            const QString path = dir + QStringLiteral("/pasted-%1.png").arg(QUuid::createUuid().toString(QUuid::Id128).left(8));
            if (img.save(path)) {
                m_owner->attachFiles({path});
                return;
            }
        }
        insertPlainText(src->text());
    }

private:
    Composer *m_owner;
};

Composer::Composer(QWidget *parent)
    : QWidget(parent)
    , m_edit(new ComposerEdit(this))
    , m_popup(new QListWidget(this))
{
    setAcceptDrops(true);
    m_edit->setFrameShape(QFrame::NoFrame);
    m_edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_edit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_edit->setTabChangesFocus(true);
    m_edit->document()->setDocumentMargin(2);
    m_edit->viewport()->setAutoFillBackground(false);
    m_edit->setStyleSheet(QStringLiteral("QPlainTextEdit { background: transparent; border: none; }"));
    m_edit->installEventFilter(this);
    m_edit->setFont(Style::font(Style::instance().textSize()));
    connect(m_edit, &QPlainTextEdit::textChanged, this, [this] {
        relayout();
        updateCompletion();
        if (!m_edit->toPlainText().isEmpty() && m_editing.isEmpty() && !m_channel.isEmpty())
            Client::instance().typing(m_channel);
        update();
    });
    connect(m_edit, &QPlainTextEdit::cursorPositionChanged, this, &Composer::updateCompletion);

    m_popup->hide();
    m_popup->setFocusPolicy(Qt::NoFocus);
    m_popup->setUniformItemSizes(true);
    m_popup->setIconSize(QSize(18, 18));
    connect(m_popup, &QListWidget::itemClicked, this, [this] { acceptCompletion(); });

    connect(&Style::instance(), &Style::changed, this, [this] {
        m_edit->setFont(Style::font(Style::instance().textSize()));
        QPalette pal = m_edit->palette();
        pal.setColor(QPalette::PlaceholderText, Style::c().fieldPlaceholder);
        pal.setColor(QPalette::Text, Style::c().fieldText);
        m_edit->setPalette(pal);
        relayout();
        update();
    });
    {
        QPalette pal = m_edit->palette();
        pal.setColor(QPalette::PlaceholderText, Style::c().fieldPlaceholder);
        pal.setColor(QPalette::Text, Style::c().fieldText);
        m_edit->setPalette(pal);
    }
    relayout();
}

QPlainTextEdit *Composer::field() const
{
    return m_edit;
}

void Composer::focusField()
{
    m_edit->setFocus();
}

int Composer::bannerHeight() const
{
    return m_replyTo.isEmpty() && m_editing.isEmpty() ? 0 : 24;
}

int Composer::chipsHeight() const
{
    return m_files.isEmpty() ? 0 : 30;
}

QRect Composer::bannerRect() const
{
    return QRect(0, 0, width(), bannerHeight());
}

QRect Composer::bannerClose() const
{
    return QRect(width() - 26, 4, 16, 16);
}

QRect Composer::chipRect(int i) const
{
    int x = 12;
    const QFontMetrics fm(Style::font(11));
    for (int j = 0; j < m_files.size(); ++j) {
        const int w = qMin(200, fm.horizontalAdvance(QFileInfo(m_files[j]).fileName()) + 34);
        if (j == i)
            return QRect(x, bannerHeight() + 5, w, 20);
        x += w + 6;
    }
    return QRect();
}

QRect Composer::fieldRect() const
{
    const int top = bannerHeight() + chipsHeight() + 9;
    return QRect(12, top, width() - 24, height() - top - 9);
}

QRect Composer::smileyRect() const
{
    const QRect f = fieldRect();
    return QRect(f.right() - 22, f.bottom() - 19, 16, 16);
}

QRect Composer::clipRect() const
{
    const QRect f = fieldRect();
    return QRect(f.left() + 7, f.bottom() - 19, 16, 16);
}

void Composer::relayout()
{
    const QFontMetrics fm(m_edit->font());
    const int docLines = int(m_edit->document()->size().height());
    const int lines = qBound(1, docLines, 8);
    m_edit->setVerticalScrollBarPolicy(docLines > 8 ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    const int lineH = fm.lineSpacing();
    const int fieldH = qMax(24, lines * lineH + 8);
    const int h = bannerHeight() + chipsHeight() + fieldH + 18;
    if (height() != h) {
        setFixedHeight(h);
        emit heightChanged();
    }
    const QRect f = fieldRect();
    m_edit->setGeometry(f.adjusted(28, 2, -28, -2));
}

void Composer::resizeEvent(QResizeEvent *)
{
    relayout();
}

void Composer::paintEvent(QPaintEvent *)
{
    const Palette &c = Style::c();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(0, 0, 0, height());
    g.setColorAt(0, c.composerBg.lighter(Style::dark() ? 110 : 102));
    g.setColorAt(1, c.composerBg);
    p.fillRect(rect(), g);
    p.setPen(QPen(c.composerLine, 1));
    p.drawLine(QPointF(0, 0.5), QPointF(width(), 0.5));

    if (bannerHeight()) {
        const QRect b = bannerRect();
        const Store &st = Store::instance();
        QString text;
        if (!m_editing.isEmpty()) {
            text = tr("Editing message — Esc to cancel, Return to save");
        } else {
            const Message *m = st.message(m_channel, m_replyTo);
            text = tr("Replying to %1").arg(m ? st.displayName(m->authorId, st.channel(m_channel).guildId) : tr("a message"));
            if (m)
                text += tr("   (@ mention: %1 — click to change)").arg(m_mentionReply ? tr("on") : tr("off"));
        }
        Glyphs::paint(p, m_editing.isEmpty() ? Glyphs::Reply : Glyphs::Compose, QRectF(12, b.top() + 5, 14, 14), c.listTime);
        p.setFont(Style::font(11));
        p.setPen(c.chatInfo);
        p.drawText(QRect(32, b.top(), width() - 70, b.height()), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(p.font()).elidedText(text, Qt::ElideRight, width() - 70));
        Glyphs::paint(p, Glyphs::Clear, bannerClose(), c.fieldPlaceholder);
    }
    for (int i = 0; i < m_files.size(); ++i) {
        const QRect r = chipRect(i);
        p.setPen(QPen(c.fieldBorder, 1));
        p.setBrush(c.fieldFill);
        p.drawRoundedRect(QRectF(r).adjusted(0.5, 0.5, -0.5, -0.5), 10, 10);
        Glyphs::paint(p, Glyphs::Paperclip, QRectF(r.left() + 5, r.top() + 3, 14, 14), c.chatInfo);
        p.setFont(Style::font(11));
        p.setPen(c.fieldText);
        p.drawText(r.adjusted(21, 0, -18, 0), Qt::AlignLeft | Qt::AlignVCenter,
                   QFontMetrics(p.font()).elidedText(QFileInfo(m_files[i]).fileName(), Qt::ElideMiddle, r.width() - 40));
        Glyphs::paint(p, Glyphs::Clear, QRectF(r.right() - 16, r.top() + 3, 13, 13), c.fieldPlaceholder);
    }

    const QRectF f = QRectF(fieldRect()).adjusted(0.5, 0.5, -0.5, -0.5);
    const qreal rad = qMin(12.0, f.height() / 2);
    p.setPen(QPen(Style::dark() ? QColor(255, 255, 255, 15) : QColor(255, 255, 255, 200), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(f.translated(0, 1), rad, rad);
    p.setPen(QPen(m_edit->hasFocus() ? QColor(0x7d, 0xa9, 0xe8) : c.fieldBorder, 1));
    p.setBrush(m_canSend ? c.fieldFill : c.fieldFill.darker(Style::dark() ? 90 : 104));
    p.drawRoundedRect(f, rad, rad);
    p.setPen(QPen(QColor(0, 0, 0, Style::dark() ? 60 : 18), 1));
    p.drawLine(QPointF(f.left() + rad, f.top() + 1.5), QPointF(f.right() - rad, f.top() + 1.5));
    Glyphs::paint(p, Glyphs::Smiley, smileyRect(), c.fieldPlaceholder.darker(110));
    Glyphs::paint(p, Glyphs::Paperclip, clipRect(), c.fieldPlaceholder.darker(110));
}

void Composer::mousePressEvent(QMouseEvent *e)
{
    const QPoint pt = e->position().toPoint();
    if (bannerHeight() && bannerClose().adjusted(-4, -4, 4, 4).contains(pt)) {
        cancelBanner();
        return;
    }
    if (bannerHeight() && bannerRect().contains(pt) && !m_replyTo.isEmpty()) {
        m_mentionReply = !m_mentionReply;
        update();
        return;
    }
    for (int i = 0; i < m_files.size(); ++i) {
        if (chipRect(i).contains(pt)) {
            if (pt.x() > chipRect(i).right() - 18) {
                m_files.removeAt(i);
                relayout();
                update();
            }
            return;
        }
    }
    if (!m_canSend)
        return;
    if (smileyRect().adjusted(-4, -4, 4, 4).contains(pt)) {
        auto *picker = new EmojiPicker(Store::instance().channel(m_channel).guildId, this);
        connect(picker, &EmojiPicker::picked, this, [this](const EmojiPicker::Pick &p) {
            if (!p.unicode.isEmpty()) {
                m_edit->insertPlainText(p.unicode);
            } else {
                const QString shown = QStringLiteral(":%1:").arg(p.name);
                m_names.insert(shown, QStringLiteral("<%1:%2:%3>").arg(p.animated ? QStringLiteral("a") : QString(), p.name, p.id));
                m_edit->insertPlainText(shown);
            }
            m_edit->setFocus();
        });
        picker->popup(mapToGlobal(smileyRect().center() - QPoint(0, 8)));
        return;
    }
    if (clipRect().adjusted(-4, -4, 4, 4).contains(pt)) {
        const QStringList files = QFileDialog::getOpenFileNames(this, tr("Send File"), QDir::homePath());
        attachFiles(files);
        return;
    }
    m_edit->setFocus();
}

void Composer::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void Composer::dropEvent(QDropEvent *e)
{
    QStringList files;
    for (const QUrl &u : e->mimeData()->urls())
        if (u.isLocalFile())
            files << u.toLocalFile();
    attachFiles(files);
}

void Composer::attachFiles(const QStringList &paths)
{
    if (!m_canSend)
        return;
    for (const QString &f : paths)
        if (QFileInfo(f).isFile() && !m_files.contains(f) && m_files.size() < 10)
            m_files << f;
    relayout();
    update();
    m_edit->setFocus();
}

void Composer::setChannel(const QString &channelId)
{
    if (!m_channel.isEmpty())
        m_drafts.insert(m_channel, m_edit->toPlainText());
    m_channel = channelId;
    m_replyTo.clear();
    m_editing.clear();
    m_files.clear();
    m_popup->hide();
    const Store &st = Store::instance();
    const Channel ch = st.channel(channelId);
    m_canSend = ChannelType::isPrivate(ch.type) || st.can(channelId, Perm::SendMessages)
             || (ChannelType::isThread(ch.type) && st.can(channelId, Perm::SendInThreads));
    if (ch.type == ChannelType::Announcement && !st.can(channelId, Perm::ManageMessages))
        m_canSend = st.can(channelId, Perm::SendMessages);
    QString placeholder;
    if (!m_canSend)
        placeholder = tr("You can't send messages here");
    else if (ch.type == ChannelType::DM)
        placeholder = tr("Message @%1").arg(st.channelTitle(channelId));
    else if (ch.type == ChannelType::GroupDM)
        placeholder = tr("Message %1").arg(st.channelTitle(channelId));
    else
        placeholder = tr("Message #%1").arg(ch.name);
    m_edit->setPlaceholderText(placeholder);
    m_edit->setReadOnly(!m_canSend);
    m_edit->setPlainText(m_drafts.value(channelId));
    m_edit->moveCursor(QTextCursor::End);
    relayout();
    update();
}

void Composer::startReply(const QString &messageId)
{
    m_editing.clear();
    m_replyTo = messageId;
    m_mentionReply = true;
    relayout();
    update();
    m_edit->setFocus();
}

void Composer::startEdit(const QString &messageId)
{
    const Message *m = Store::instance().message(m_channel, messageId);
    if (!m)
        return;
    m_drafts.insert(m_channel, m_edit->toPlainText());
    m_replyTo.clear();
    m_editing = messageId;
    m_edit->setPlainText(m->content);
    m_edit->moveCursor(QTextCursor::End);
    relayout();
    update();
    m_edit->setFocus();
}

void Composer::cancelBanner()
{
    if (!m_editing.isEmpty()) {
        m_editing.clear();
        m_edit->setPlainText(m_drafts.value(m_channel));
    }
    m_replyTo.clear();
    relayout();
    update();
}

void Composer::wrapSelection(const QString &marker)
{
    QTextCursor c = m_edit->textCursor();
    const QString sel = c.selectedText();
    c.insertText(marker + sel + marker);
    if (sel.isEmpty()) {
        c.movePosition(QTextCursor::Left, QTextCursor::MoveAnchor, int(marker.size()));
        m_edit->setTextCursor(c);
    }
    m_edit->setFocus();
}

QString Composer::expandMentions(const QString &text) const
{
    QString out = text;
    QStringList keys = m_names.keys();
    std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
    for (const QString &k : keys)
        out.replace(k, m_names.value(k));
    static const QRegularExpression code(QStringLiteral(":([a-z0-9_+-]+):"));
    QString result;
    int last = 0;
    for (auto it = code.globalMatch(out); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        const QString e = EmojiPicker::lookup(m.captured(1));
        result += out.mid(last, m.capturedStart() - last);
        result += e.isEmpty() ? m.captured(0) : e;
        last = m.capturedEnd();
    }
    result += out.mid(last);
    return result;
}

void Composer::send()
{
    if (m_channel.isEmpty() || !m_canSend)
        return;
    const QString raw = m_edit->toPlainText();
    const QString text = expandMentions(raw).trimmed();
    if (!m_editing.isEmpty()) {
        const Message *m = Store::instance().message(m_channel, m_editing);
        if (text.isEmpty()) {
            Client::instance().deleteMessage(m_channel, m_editing);
        } else if (m && text != m->content) {
            Client::instance().editMessage(m_channel, m_editing, text);
        }
        m_editing.clear();
        m_edit->setPlainText(m_drafts.value(m_channel));
        relayout();
        update();
        return;
    }
    if (text.isEmpty() && m_files.isEmpty())
        return;
    QStringList chunks;
    QString rest = text;
    while (rest.size() > 2000) {
        int cut = rest.lastIndexOf(QLatin1Char('\n'), 2000);
        if (cut < 1000)
            cut = rest.lastIndexOf(QLatin1Char(' '), 2000);
        if (cut < 1000)
            cut = 2000;
        chunks << rest.left(cut);
        rest = rest.mid(cut).trimmed();
    }
    chunks << rest;
    for (int i = 0; i < chunks.size(); ++i)
        Client::instance().sendMessage(m_channel, chunks[i], i == 0 ? m_replyTo : QString(), m_mentionReply,
                                       i == chunks.size() - 1 ? m_files : QStringList());
    m_drafts.remove(m_channel);
    m_edit->clear();
    m_files.clear();
    m_replyTo.clear();
    m_names.clear();
    relayout();
    update();
}

void Composer::updateCompletion()
{
    const QTextCursor c = m_edit->textCursor();
    const QString block = c.block().text();
    const int pos = c.positionInBlock();
    int start = pos - 1;
    while (start >= 0 && !block.at(start).isSpace() && block.at(start) != QLatin1Char('@') && block.at(start) != QLatin1Char(':')
           && block.at(start) != QLatin1Char('#'))
        --start;
    if (start < 0 || block.at(start).isSpace() || (start > 0 && !block.at(start - 1).isSpace())) {
        m_popup->hide();
        return;
    }
    const QChar trigger = block.at(start);
    const QString query = block.mid(start + 1, pos - start - 1);
    if (trigger == QLatin1Char(':') && query.size() < 2) {
        m_popup->hide();
        return;
    }
    const Store &st = Store::instance();
    const Channel ch = st.channel(m_channel);
    m_popup->clear();
    auto add = [this](const QString &text, const QString &insert, const QString &syntax, const QImage &icon) {
        auto *item = new QListWidgetItem(text, m_popup);
        item->setData(Qt::UserRole, insert);
        item->setData(Qt::UserRole + 1, syntax);
        if (!icon.isNull())
            item->setIcon(QIcon(QPixmap::fromImage(icon)));
    };
    const qreal dpr = devicePixelRatioF();
    if (trigger == QLatin1Char('@')) {
        QStringList ids;
        if (ChannelType::isPrivate(ch.type)) {
            ids = ch.recipientIds;
        } else {
            for (const Message &m : st.messages(m_channel))
                if (!ids.contains(m.authorId))
                    ids.prepend(m.authorId);
            for (auto it = st.members(ch.guildId).begin(); it != st.members(ch.guildId).end() && ids.size() < 300; ++it)
                if (!ids.contains(it.key()))
                    ids << it.key();
        }
        int n = 0;
        for (const QString &id : ids) {
            if (id == st.me().id)
                continue;
            const QString name = st.displayName(id, ch.guildId);
            const User u = st.user(id);
            if (!query.isEmpty() && !name.contains(query, Qt::CaseInsensitive) && !u.username.contains(query, Qt::CaseInsensitive))
                continue;
            add(name + QStringLiteral("   ") + u.username, QStringLiteral("@") + name, QStringLiteral("<@%1>").arg(id),
                Images::avatar(id, ch.guildId, 18, dpr));
            if (++n >= 8)
                break;
        }
        if (!ChannelType::isPrivate(ch.type)) {
            for (const QString &e : {QStringLiteral("everyone"), QStringLiteral("here")})
                if (e.startsWith(query, Qt::CaseInsensitive))
                    add(QStringLiteral("@") + e, QStringLiteral("@") + e, QStringLiteral("@") + e, QImage());
            for (const Role &r : st.guild(ch.guildId).roles)
                if (r.id != ch.guildId && r.name.contains(query, Qt::CaseInsensitive) && m_popup->count() < 10)
                    add(QStringLiteral("@") + r.name + tr("   role"), QStringLiteral("@") + r.name, QStringLiteral("<@&%1>").arg(r.id), QImage());
        }
    } else if (trigger == QLatin1Char('#')) {
        if (ChannelType::isPrivate(ch.type)) {
            m_popup->hide();
            return;
        }
        for (const QString &id : st.guildChannels(ch.guildId)) {
            const Channel c2 = st.channel(id);
            if (c2.type == ChannelType::Category || !c2.name.contains(query, Qt::CaseInsensitive))
                continue;
            add(QStringLiteral("#") + c2.name, QStringLiteral("#") + c2.name, QStringLiteral("<#%1>").arg(id), QImage());
            if (m_popup->count() >= 8)
                break;
        }
    } else {
        for (const auto &e : EmojiPicker::unicodeList()) {
            if (e.first.startsWith(query, Qt::CaseInsensitive))
                add(e.second + QStringLiteral("  :") + e.first + QLatin1Char(':'), e.second, QString(), QImage());
            if (m_popup->count() >= 6)
                break;
        }
        QStringList guilds = st.orderedGuilds();
        if (!ch.guildId.isEmpty()) {
            guilds.removeAll(ch.guildId);
            guilds.prepend(ch.guildId);
        }
        for (const QString &g : guilds) {
            for (const Emoji &e : st.guild(g).emojis) {
                if (!e.name.contains(query, Qt::CaseInsensitive))
                    continue;
                add(QStringLiteral(":%1:").arg(e.name), QStringLiteral(":%1:").arg(e.name),
                    QStringLiteral("<%1:%2:%3>").arg(e.animated ? QStringLiteral("a") : QString(), e.name, e.id),
                    Images::instance().get(Images::emojiUrl(e.id, false, 48)));
                if (m_popup->count() >= 10)
                    break;
            }
            if (m_popup->count() >= 10)
                break;
        }
    }
    if (m_popup->count() == 0) {
        m_popup->hide();
        return;
    }
    m_completeStart = start;
    m_popup->setCurrentRow(0);
    const int rowH = 24;
    const int h = qMin(m_popup->count(), 8) * rowH + 6;
    QWidget *host = window();
    m_popup->setParent(host);
    m_popup->setStyleSheet(QStringLiteral("QListWidget { background: %1; color: %2; border: 1px solid %3; border-radius: 6px; padding: 2px; outline: none; }"
                                          "QListWidget::item { height: %4px; padding-left: 4px; }"
                                          "QListWidget::item:selected { background: #3d7fd8; color: white; border-radius: 3px; }")
                               .arg(Style::c().fieldFill.name(), Style::c().fieldText.name(), Style::c().fieldBorder.name())
                               .arg(rowH - 2));
    const QPoint at = mapTo(host, fieldRect().topLeft());
    m_popup->setGeometry(at.x() + 24, at.y() - h - 4, qMin(320, fieldRect().width() - 40), h);
    m_popup->show();
    m_popup->raise();
}

void Composer::acceptCompletion()
{
    QListWidgetItem *item = m_popup->currentItem();
    if (!item || m_completeStart < 0)
        return;
    const QString insert = item->data(Qt::UserRole).toString();
    const QString syntax = item->data(Qt::UserRole + 1).toString();
    QTextCursor c = m_edit->textCursor();
    const int blockStart = c.block().position();
    c.setPosition(blockStart + m_completeStart);
    c.setPosition(m_edit->textCursor().position(), QTextCursor::KeepAnchor);
    c.insertText(insert + QLatin1Char(' '));
    m_edit->setTextCursor(c);
    if (!syntax.isEmpty() && syntax != insert)
        m_names.insert(insert, syntax);
    m_popup->hide();
}

bool Composer::eventFilter(QObject *o, QEvent *e)
{
    if (o == m_edit && e->type() == QEvent::KeyPress) {
        auto *k = static_cast<QKeyEvent *>(e);
        if (m_popup->isVisible()) {
            if (k->key() == Qt::Key_Down || k->key() == Qt::Key_Up) {
                const int n = m_popup->count();
                m_popup->setCurrentRow((m_popup->currentRow() + (k->key() == Qt::Key_Down ? 1 : -1) + n) % n);
                return true;
            }
            if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter || k->key() == Qt::Key_Tab) {
                acceptCompletion();
                return true;
            }
            if (k->key() == Qt::Key_Escape) {
                m_popup->hide();
                return true;
            }
        }
        if ((k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter) && !(k->modifiers() & Qt::ShiftModifier)) {
            send();
            return true;
        }
        if (k->key() == Qt::Key_Escape) {
            if (bannerHeight())
                cancelBanner();
            else
                emit escapePressed();
            return true;
        }
        if (k->key() == Qt::Key_Up && m_edit->toPlainText().isEmpty() && m_editing.isEmpty()) {
            emit editLastRequested();
            return true;
        }
    }
    if (o == m_edit && (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)) {
        update();
        if (e->type() == QEvent::FocusOut)
            QTimer::singleShot(150, m_popup, &QWidget::hide);
    }
    return QWidget::eventFilter(o, e);
}


#include "Account.h"
#include "Compose.h"
#include "OAuth.h"

#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QAbstractButton>
#include <QApplication>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>

using namespace Aqua;

namespace {
enum Provider { ICloud, Exchange, Google, Yahoo, Aol, Outlook, Other };

class ProviderCell : public QAbstractButton {
public:
    ProviderCell(Provider p, bool first, bool last)
        : m_p(p), m_first(first), m_last(last)
    {
        setFixedSize(300, 46);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool dark = Theme::dark();
        const QRectF r = QRectF(rect()).adjusted(0.5, m_first ? 0.5 : 0, -0.5, m_last ? -0.5 : 0);
        QPainterPath path;
        const qreal rad = 9;
        path.moveTo(r.left(), r.top() + (m_first ? rad : 0));
        if (m_first) {
            path.quadTo(r.topLeft(), QPointF(r.left() + rad, r.top()));
            path.lineTo(r.right() - rad, r.top());
            path.quadTo(r.topRight(), QPointF(r.right(), r.top() + rad));
        } else {
            path.lineTo(r.topRight());
        }
        if (m_last) {
            path.lineTo(r.right(), r.bottom() - rad);
            path.quadTo(r.bottomRight(), QPointF(r.right() - rad, r.bottom()));
            path.lineTo(r.left() + rad, r.bottom());
            path.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - rad));
        } else {
            path.lineTo(r.bottomRight());
            path.lineTo(r.bottomLeft());
        }
        path.closeSubpath();
        QColor fill = dark ? QColor(52, 52, 56) : QColor(Qt::white);
        if (isDown())
            fill = dark ? QColor(44, 102, 211) : QColor(34, 110, 230);
        p.fillPath(path, fill);
        p.setPen(QPen(dark ? QColor(80, 80, 86) : QColor(171, 171, 171), 1));
        p.drawPath(path);
        if (!m_last) {
            p.setPen(dark ? QColor(70, 70, 76) : QColor(217, 217, 217));
            p.drawLine(QPointF(r.left() + 1, r.bottom() - 0.5), QPointF(r.right() - 1, r.bottom() - 0.5));
        }
        paintMark(p, QRectF(rect()), isDown());
    }

private:
    void word(QPainter &p, const QRectF &r, const QList<QPair<QString, QColor>> &parts, const QFont &f) const
    {
        QFontMetricsF fm(f);
        qreal w = 0;
        for (const auto &pr : parts)
            w += fm.horizontalAdvance(pr.first);
        qreal x = r.center().x() - w / 2;
        p.setFont(f);
        for (const auto &pr : parts) {
            p.setPen(pr.second);
            p.drawText(QRectF(x, r.top(), w * 2, r.height()), Qt::AlignLeft | Qt::AlignVCenter, pr.first);
            x += fm.horizontalAdvance(pr.first);
        }
    }

    void paintMark(QPainter &p, const QRectF &r, bool down) const
    {
        const bool dark = Theme::dark();
        const QColor ink = down ? QColor(Qt::white) : dark ? QColor(235, 235, 235) : QColor(20, 20, 20);
        auto c = [down](const QColor &col) { return down ? QColor(Qt::white) : col; };
        QFont f = Theme::font(20);
        switch (m_p) {
        case ICloud:
            f.setWeight(QFont::Light);
            f.setPixelSize(23);
            word(p, r, {{QStringLiteral("iCloud"), c(dark ? QColor(150, 190, 240) : QColor(70, 120, 190))}}, f);
            break;
        case Exchange: {
            QFont small = Theme::font(10, true);
            QFont big = Theme::font(19, true);
            p.setFont(small);
            p.setPen(c(dark ? QColor(190, 190, 190) : QColor(90, 90, 90)));
            p.drawText(r.adjusted(0, 4, 0, -24), Qt::AlignCenter, QStringLiteral("Microsoft®"));
            p.setFont(big);
            p.setPen(c(dark ? QColor(110, 170, 255) : QColor(0, 84, 166)));
            p.drawText(r.adjusted(0, 14, 0, -2), Qt::AlignCenter, QStringLiteral("Exchange"));
            break;
        }
        case Google: {
            f = QFont(QStringLiteral("Product Sans"));
            if (!QFontInfo(f).exactMatch())
                f = Theme::font(24);
            f.setPixelSize(25);
            const QColor blue(66, 133, 244), red(234, 67, 53), yellow(251, 188, 5), green(52, 168, 83);
            word(p, r,
                 {{QStringLiteral("G"), c(blue)}, {QStringLiteral("o"), c(red)}, {QStringLiteral("o"), c(yellow)},
                  {QStringLiteral("g"), c(blue)}, {QStringLiteral("l"), c(green)}, {QStringLiteral("e"), c(red)}},
                 f);
            break;
        }
        case Yahoo:
            f = Theme::font(24, true);
            f.setItalic(true);
            f.setWeight(QFont::Black);
            word(p, r, {{QStringLiteral("YAHOO!"), c(dark ? QColor(170, 110, 255) : QColor(96, 1, 210))}}, f);
            break;
        case Aol:
            f = Theme::font(25, true);
            f.setWeight(QFont::Black);
            word(p, r, {{QStringLiteral("Aol."), c(ink)}}, f);
            break;
        case Outlook:
            f = Theme::font(21);
            word(p, r, {{QStringLiteral("Outlook"), c(dark ? QColor(90, 170, 255) : QColor(0, 114, 198))},
                        {QStringLiteral(".com"), c(dark ? QColor(160, 160, 160) : QColor(110, 110, 110))}},
                 f);
            break;
        case Other:
            f = Theme::font(16, true);
            word(p, r, {{QObject::tr("Other"), c(ink)}}, f);
            break;
        }
    }

    Provider m_p;
    bool m_first, m_last;
};

QLabel *heading(const QString &text)
{
    auto *l = new QLabel(text);
    l->setFont(Theme::font(13, true));
    l->setAlignment(Qt::AlignCenter);
    return l;
}

QLabel *small(const QString &text)
{
    auto *l = new QLabel(text);
    l->setFont(Theme::font(11));
    l->setWordWrap(true);
    l->setTextFormat(Qt::RichText);
    l->setOpenExternalLinks(true);
    return l;
}

QHBoxLayout *buttonRow(const QList<QPushButton *> &buttons)
{
    auto *row = new QHBoxLayout;
    row->addStretch();
    for (QPushButton *b : buttons)
        row->addWidget(b);
    return row;
}
}

void AccountsWindow::chooseProvider()
{
    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    v->addWidget(heading(tr("Choose a mail account to add")));
    auto *list = new QVBoxLayout;
    list->setSpacing(0);
    const QList<Provider> all{ICloud, Exchange, Google, Yahoo, Aol, Outlook, Other};
    for (int i = 0; i < all.size(); ++i) {
        auto *cell = new ProviderCell(all[i], i == 0, i == all.size() - 1);
        connect(cell, &QAbstractButton::clicked, sheet, [sheet, p = all[i]] { sheet->done(int(p)); });
        list->addWidget(cell, 0, Qt::AlignHCenter);
    }
    v->addSpacing(4);
    v->addLayout(list);
    v->addSpacing(4);
    auto *cancel = new QPushButton(tr("Cancel"));
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(-1); });
    v->addLayout(buttonRow({cancel}));
    const int r = sheet->exec();
    sheet->deleteLater();
    switch (r) {
    case Google:
        signInOnline({QStringLiteral("google")}, QStringLiteral("Google"));
        break;
    case Exchange:
    case Outlook:
        signInOnline({QStringLiteral("ms_graph"), QStringLiteral("windows_live")}, QStringLiteral("Microsoft"));
        break;
    case ICloud:
        simpleSignIn(QStringLiteral("iCloud"));
        break;
    case Yahoo:
        simpleSignIn(QStringLiteral("Yahoo!"));
        break;
    case Aol:
        simpleSignIn(QStringLiteral("AOL"));
        break;
    case Other:
        clearForm();
        break;
    default:
        if (m_list->count() && m_id.isEmpty())
            m_list->setCurrentRow(0);
        break;
    }
}

void AccountsWindow::signInOnline(const QStringList &providers, const QString &name)
{
    if (!OAuth::available()) {
        const int r = alert(this, tr("Signing in to %1 needs Online Accounts.").arg(name),
                            tr("Install the “gnome-online-accounts” and “gnome-online-accounts-gtk” packages "
                               "(the Mavernix apps installer does this), then try again. "
                               "You can also add the account with an app-specific password."),
                            {tr("OK"), tr("Use a Password")}, 0);
        if (r == 1)
            simpleSignIn(name == QLatin1String("Google") ? QStringLiteral("Google") : QStringLiteral("Outlook"));
        return;
    }
    QSet<QString> used;
    for (Account *a : Accounts::instance().all())
        used.insert(a->info().imap.oauth);
    QList<OAuth::OnlineAccount> unused;
    QSet<QString> known;
    for (const OAuth::OnlineAccount &oa : OAuth::accounts(providers)) {
        known.insert(oa.id);
        if (!used.contains(oa.id))
            unused << oa;
    }

    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    v->addWidget(heading(tr("Sign in to %1").arg(name)));
    if (!unused.isEmpty()) {
        v->addWidget(small(tr("Use an account you've already signed in to:")));
        for (int i = 0; i < unused.size(); ++i) {
            auto *b = new QPushButton(unused[i].email);
            connect(b, &QPushButton::clicked, sheet, [sheet, i] { sheet->done(100 + i); });
            v->addWidget(b);
        }
    }
    auto *info = small(tr("%1's sign-in page opens in the Online Accounts window. Sign in there; Mail adds the account "
                          "as soon as you're done. No app-specific password is needed.")
                           .arg(name));
    info->setMinimumWidth(360);
    v->addWidget(info);
    auto *busy = new QProgressBar;
    busy->setRange(0, 0);
    busy->setFixedHeight(12);
    busy->setTextVisible(false);
    busy->hide();
    v->addWidget(busy);
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *signIn = new QPushButton(tr("Sign In…"));
    signIn->setDefault(true);
    signIn->setEnabled(OAuth::canAddAccounts());
    if (!OAuth::canAddAccounts())
        v->addWidget(small(tr("Install “gnome-online-accounts-gtk” to sign in to a new account.")));
    v->addLayout(buttonRow({cancel, signIn}));
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(-1); });

    auto *watch = new OAuth::Watcher(sheet);
    auto added = std::make_shared<QList<OAuth::OnlineAccount>>();
    auto check = [sheet, providers, known, added] {
        if (!added->isEmpty())
            return;
        for (const OAuth::OnlineAccount &oa : OAuth::accounts(providers))
            if (!known.contains(oa.id)) {
                *added = {oa};
                sheet->done(1);
                return;
            }
    };
    connect(watch, &OAuth::Watcher::accountsChanged, sheet, [sheet, check] {
        QTimer::singleShot(600, sheet, check);
    });
    auto *poll = new QTimer(sheet);
    poll->setInterval(2500);
    connect(poll, &QTimer::timeout, sheet, check);
    connect(signIn, &QPushButton::clicked, sheet, [=] {
        if (!OAuth::addAccount(providers.first())) {
            info->setText(tr("The Online Accounts window couldn't be opened."));
            return;
        }
        info->setText(tr("Waiting for you to sign in to %1 in the Online Accounts window…").arg(name));
        busy->show();
        signIn->setEnabled(false);
        poll->start();
    });
    const int r = sheet->exec();
    poll->stop();
    sheet->deleteLater();
    if (r == 1 && !added->isEmpty())
        addOnline(added->first());
    else if (r >= 100 && r - 100 < unused.size())
        addOnline(unused[r - 100]);
}

void AccountsWindow::addOnline(const OAuth::OnlineAccount &oa)
{
    AccountInfo i;
    i.email = oa.email;
    i.fullName = oa.name;
    if (i.fullName.isEmpty())
        for (Account *a : Accounts::instance().all())
            if (!a->info().fullName.isEmpty()) {
                i.fullName = a->info().fullName;
                break;
            }
    i.description = oa.provider == QLatin1String("google") ? QStringLiteral("Google") : QStringLiteral("Outlook");
    auto hostPort = [](const QString &s, int def, QString *host) {
        const int colon = s.lastIndexOf(QLatin1Char(':'));
        *host = colon > 0 ? s.left(colon) : s;
        return colon > 0 ? s.mid(colon + 1).toInt() : def;
    };
    i.imap.security = oa.imapSsl ? Security::Ssl : Security::StartTls;
    i.imap.port = hostPort(oa.imapHost, oa.imapSsl ? 993 : 143, &i.imap.host);
    i.imap.user = oa.imapUser;
    i.imap.oauth = oa.id;
    i.smtp.security = oa.smtpSsl ? Security::Ssl : Security::StartTls;
    i.smtp.port = hostPort(oa.smtpHost, oa.smtpSsl ? 465 : 587, &i.smtp.host);
    if (i.imap.host.isEmpty()) {
        const AccountInfo g = Accounts::guess(i.fullName, i.email);
        i.imap.host = g.imap.host;
        i.imap.port = g.imap.port;
        i.imap.security = g.imap.security;
        i.smtp.host = g.smtp.host;
        i.smtp.port = g.smtp.port;
        i.smtp.security = g.smtp.security;
    }
    clearForm();
    m_desc->setText(i.description);
    m_name->setText(i.fullName);
    m_email->setText(i.email);
    m_imapHost->setText(i.imap.host);
    addChecked(i);
}

void AccountsWindow::simpleSignIn(const QString &provider)
{
    struct Help {
        const char *provider;
        const char *url;
    };
    static const QList<Help> help = {
        {"iCloud", "https://account.apple.com"},
        {"Yahoo!", "https://login.yahoo.com/account/security"},
        {"AOL", "https://login.aol.com/account/security"},
        {"Google", "https://myaccount.google.com/apppasswords"},
        {"Outlook", "https://account.live.com/proofs/AppPassword"},
    };
    QString url;
    for (const Help &h : help)
        if (provider == QLatin1String(h.provider))
            url = QString::fromLatin1(h.url);

    auto *sheet = new Sheet(this);
    QVBoxLayout *v = sheet->contentLayout();
    v->addWidget(heading(provider));
    auto *form = new QFormLayout;
    form->setLabelAlignment(Qt::AlignRight);
    auto edit = [](const QString &placeholder) {
        auto *e = new QLineEdit;
        e->setFont(Theme::font(13));
        e->setMinimumWidth(260);
        e->setPlaceholderText(placeholder);
        return e;
    };
    QString name;
    for (Account *a : Accounts::instance().all())
        if (!a->info().fullName.isEmpty()) {
            name = a->info().fullName;
            break;
        }
    auto *nameE = edit(tr("John Appleseed"));
    nameE->setText(name);
    auto *addr = edit(provider == QLatin1String("iCloud") ? QStringLiteral("example@icloud.com")
                      : provider == QLatin1String("Yahoo!") ? QStringLiteral("example@yahoo.com")
                      : provider == QLatin1String("AOL")    ? QStringLiteral("example@aol.com")
                      : provider == QLatin1String("Google") ? QStringLiteral("example@gmail.com")
                                                            : QStringLiteral("example@outlook.com"));
    auto *pass = edit(tr("Required"));
    pass->setEchoMode(QLineEdit::Password);
    auto *desc = edit(provider);
    form->addRow(tr("Name:"), nameE);
    form->addRow(tr("Address:"), addr);
    form->addRow(tr("Password:"), pass);
    form->addRow(tr("Description:"), desc);
    v->addLayout(form);
    if (!url.isEmpty()) {
        auto *note = small(tr("%1 only lets mail apps other than its own sign in with an app-specific password. "
                              "<a href=\"%2\">Make one here</a>, then enter it above.")
                               .arg(provider, url));
        note->setMaximumWidth(380);
        v->addWidget(note);
    }
    auto *cancel = new QPushButton(tr("Cancel"));
    auto *save = new QPushButton(tr("Save"));
    save->setDefault(true);
    connect(cancel, &QPushButton::clicked, sheet, [sheet] { sheet->done(0); });
    connect(save, &QPushButton::clicked, sheet, [sheet, addr, pass] {
        if (addr->text().contains(QLatin1Char('@')) && !pass->text().isEmpty())
            sheet->done(1);
        else
            QApplication::beep();
    });
    v->addLayout(buttonRow({cancel, save}));
    nameE->setFocus();
    const int r = sheet->exec();
    if (r != 1) {
        sheet->deleteLater();
        return;
    }
    AccountInfo i = Accounts::guess(nameE->text().trimmed(), addr->text().trimmed());
    i.imap.password = pass->text();
    i.description = desc->text().trimmed().isEmpty() ? provider : desc->text().trimmed();
    if (provider == QLatin1String("iCloud")) {
        i.imap.host = QStringLiteral("imap.mail.me.com");
        i.smtp.host = QStringLiteral("smtp.mail.me.com");
        i.smtp.port = 587;
        i.smtp.security = Security::StartTls;
    }
    sheet->deleteLater();
    clearForm();
    m_desc->setText(i.description);
    m_name->setText(i.fullName);
    m_email->setText(i.email);
    m_imapHost->setText(i.imap.host);
    m_imapUser->setText(i.imap.user);
    addChecked(i);
}

void AccountsWindow::addChecked(const AccountInfo &i)
{
    m_form->setEnabled(false);
    m_note->setText(tr("Checking the connection to %1…").arg(i.imap.host));
    QPointer<AccountsWindow> self = this;
    Account::test(i, [self, i](bool ok, const QString &error) {
        if (!self)
            return;
        self->m_form->setEnabled(true);
        if (!ok) {
            const int r = alert(self, tr("Mail can't connect to “%1”.").arg(i.imap.host), error, {tr("Edit"), tr("Save Anyway")}, 0);
            self->m_note->setText(error);
            if (r != 1)
                return;
        }
        if (self->m_id.isEmpty())
            self->m_id = Accounts::instance().add(i)->id();
        else
            Accounts::instance().update(i);
        self->m_note->setText(ok ? tr("Connected. Mail is getting your messages.") : QString());
        const QString id = self->m_id;
        self->fill();
        self->selectId(id);
    });
}

void AccountsWindow::selectId(const QString &id)
{
    for (int r = 0; r < m_list->count(); ++r)
        if (m_list->item(r)->data(Qt::UserRole).toString() == id)
            m_list->setCurrentRow(r);
}

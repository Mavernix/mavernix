#include "TermView.h"
#include <QLocale>

#include "AquaTheme.h"

#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMimeData>
#include <QDropEvent>
#include <QUrl>
#include <QPainter>
#include <QPaintEvent>
#include <QProcessEnvironment>
#include <QScrollBar>
#include <QSettings>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QVariantAnimation>

#include <cerrno>
#include <functional>
#include <cmath>
#include <csignal>
#include <fcntl.h>
#include <pty.h>
#include <pwd.h>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

static VTermScreenCallbacks makeCallbacks()
{
    VTermScreenCallbacks cb{};
    return cb;
}

TermView::TermView(const Profile &profile, QWidget *parent)
    : QWidget(parent)
    , m_profile(profile)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_InputMethodEnabled);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    setCursor(Qt::IBeamCursor);
    setMouseTracking(true);

    m_bar = new QScrollBar(Qt::Vertical, this);
    m_bar->setCursor(Qt::ArrowCursor);
    m_bar->setFocusPolicy(Qt::NoFocus);
    connect(m_bar, &QScrollBar::valueChanged, this, [this](int v) {
        const int s = int(m_scrollback.size()) - v;
        if (s != m_scroll) {
            m_scroll = qBound(0, s, int(m_scrollback.size()));
            update();
        }
    });

    m_blink = new QTimer(this);
    m_blink->setInterval(530);
    connect(m_blink, &QTimer::timeout, this, [this] {
        m_cursorBlinkOn = !m_cursorBlinkOn;
        if (m_cursorVisible && m_focused && m_scroll == 0)
            update(cellPixelRect(m_cursor.row, m_cursor.col, m_cursor.col + 2));
    });
    m_paintTimer = new QTimer(this);
    m_paintTimer->setSingleShot(true);
    m_paintTimer->setInterval(8);
    connect(m_paintTimer, &QTimer::timeout, this, [this] {
        updateScrollBar();
        if (m_dirtyAll) {
            m_dirtyAll = false;
            m_dirtyRect = QRect();
            update();
        } else if (!m_dirtyRect.isEmpty()) {
            const QRect r = m_dirtyRect;
            m_dirtyRect = QRect();
            update(r);
        }
    });
    m_titleTimer = new QTimer(this);
    m_titleTimer->setInterval(800);
    connect(m_titleTimer, &QTimer::timeout, this, [this] {
        if (m_pid > 0) {
            int status = 0;
            if (waitpid(m_pid, &status, WNOHANG) == m_pid) {
                m_exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
                m_pid = -m_pid;
                childExited();
                return;
            }
        }
        const QString t = title();
        if (t != property("lastTitle").toString()) {
            setProperty("lastTitle", t);
            emit titleChanged();
        }
    });

    m_vt = vterm_new(m_rows, m_cols);
    vterm_set_utf8(m_vt, 1);
    vterm_output_set_callback(m_vt, &TermView::cbOutput, this);
    m_screen = vterm_obtain_screen(m_vt);
    static VTermScreenCallbacks cb = [] {
        VTermScreenCallbacks c = makeCallbacks();
        c.damage = &TermView::cbDamage;
        c.moverect = &TermView::cbMoveRect;
        c.movecursor = &TermView::cbMoveCursor;
        c.settermprop = &TermView::cbSetTermProp;
        c.bell = &TermView::cbBell;
        c.resize = &TermView::cbResize;
        c.sb_pushline = &TermView::cbPushLine;
        c.sb_popline = &TermView::cbPopLine;
        c.sb_clear = &TermView::cbClear;
        return c;
    }();
    vterm_screen_set_callbacks(m_screen, &cb, this);
    vterm_screen_set_damage_merge(m_screen, VTERM_DAMAGE_SCROLL);
    vterm_screen_enable_altscreen(m_screen, 1);
    vterm_screen_enable_reflow(m_screen, true);
    vterm_screen_reset(m_screen, 1);

    setProfile(profile);
    connect(&Aqua::Theme::instance(), &Aqua::Theme::changed, this, [this] { setProfile(m_profile); });
}

TermView::~TermView()
{
    if (m_pid > 0) {
        ::kill(-m_pid, SIGHUP);
        ::kill(m_pid, SIGHUP);
        int st;
        waitpid(m_pid, &st, WNOHANG);
    }
    if (m_fd >= 0)
        ::close(m_fd);
    if (m_vt)
        vterm_free(m_vt);
}

int TermView::cbDamage(VTermRect r, void *u)
{
    auto *t = static_cast<TermView *>(u);
    if (t->m_scroll == 0)
        t->scheduleUpdate(t->cellPixelRect(r.start_row, r.start_col, r.end_col));
    return 1;
}

int TermView::cbMoveRect(VTermRect dest, VTermRect src, void *u)
{
    auto *t = static_cast<TermView *>(u);
    if (t->m_scroll == 0) {
        const QRect d = t->cellPixelRect(dest.start_row, dest.start_col, dest.end_col);
        const QRect s = t->cellPixelRect(src.start_row, src.start_col, src.end_col);
        t->scheduleUpdate(d.united(s));
    }
    return 1;
}

int TermView::cbMoveCursor(VTermPos pos, VTermPos old, int visible, void *u)
{
    auto *t = static_cast<TermView *>(u);
    const QRect dirty = t->cellPixelRect(old.row, old.col, old.col + 2)
                            .united(t->cellPixelRect(pos.row, pos.col, pos.col + 2));
    t->m_cursor = pos;
    t->m_cursorVisible = visible;
    t->m_cursorBlinkOn = true;
    if (t->m_scroll == 0)
        t->scheduleUpdate(dirty);
    return 1;
}

int TermView::cbSetTermProp(VTermProp prop, VTermValue *val, void *u)
{
    auto *t = static_cast<TermView *>(u);
    switch (prop) {
    case VTERM_PROP_CURSORVISIBLE:
        t->m_cursorVisible = val->boolean;
        break;
    case VTERM_PROP_CURSORBLINK:
        t->m_appCursorBlink = val->boolean;
        break;
    case VTERM_PROP_CURSORSHAPE:
        t->m_cursorShape = val->number;
        break;
    case VTERM_PROP_ALTSCREEN:
        t->m_altScreen = val->boolean;
        t->m_scroll = 0;
        break;
    case VTERM_PROP_REVERSE:
        t->m_reverse = val->boolean;
        break;
    case VTERM_PROP_MOUSE:
        t->m_mouseMode = val->number;
        break;
    case VTERM_PROP_TITLE: {
        const QString part = QString::fromUtf8(val->string.str, int(val->string.len));
        if (val->string.initial)
            t->m_vtTitle.clear();
        t->m_vtTitle += part;
        if (val->string.final)
            emit t->titleChanged();
        break;
    }
    default:
        break;
    }
    t->scheduleUpdate();
    return 1;
}

int TermView::cbBell(void *u)
{
    auto *t = static_cast<TermView *>(u);
    t->m_bellPending = !t->isVisible() || !t->window()->isActiveWindow();
    if (t->m_profile.audibleBell)
        QApplication::beep();
    if (t->m_profile.visualBell)
        t->flashBell();
    emit t->bell();
    return 1;
}

int TermView::cbResize(int, int, void *)
{
    return 1;
}

TermView::Cell TermView::fromVTerm(const VTermScreenCell &c)
{
    Cell o;
    o.ch = c.chars[0] == uint32_t(-1) ? 0 : c.chars[0];
    o.fg = c.fg;
    o.bg = c.bg;
    o.width = quint8(qMax(1, int(c.width)));
    o.attrs = quint16((c.attrs.bold ? 1 : 0) | (c.attrs.underline << 1) | (c.attrs.italic ? 8 : 0) | (c.attrs.reverse ? 16 : 0) |
                      (c.attrs.strike ? 32 : 0) | (c.attrs.conceal ? 64 : 0) | (c.attrs.blink ? 128 : 0));
    return o;
}

int TermView::cbPushLine(int cols, const VTermScreenCell *cells, void *u)
{
    auto *t = static_cast<TermView *>(u);
    Line line;
    int last = cols - 1;
    while (last >= 0 && (cells[last].chars[0] == 0 || cells[last].chars[0] == ' ') && VTERM_COLOR_IS_DEFAULT_BG(&cells[last].bg) &&
           !cells[last].attrs.reverse)
        --last;
    line.reserve(last + 1);
    for (int i = 0; i <= last; ++i)
        line.append(fromVTerm(cells[i]));
    t->m_scrollback.push_back(std::move(line));
    const int limit = t->m_profile.scrollback;
    if (limit > 0 && int(t->m_scrollback.size()) > limit) {
        t->m_scrollback.pop_front();
        ++t->m_dropped;
    } else if (t->m_scroll > 0) {
        ++t->m_scroll;
    }
    t->scheduleUpdate();
    return 1;
}

int TermView::cbPopLine(int cols, VTermScreenCell *cells, void *u)
{
    auto *t = static_cast<TermView *>(u);
    if (t->m_scrollback.empty())
        return 0;
    const Line line = t->m_scrollback.back();
    t->m_scrollback.pop_back();
    t->m_scroll = qMin(t->m_scroll, int(t->m_scrollback.size()));
    for (int i = 0; i < cols; ++i) {
        VTermScreenCell &c = cells[i];
        c = VTermScreenCell{};
        if (i < line.size()) {
            const Cell &s = line[i];
            c.chars[0] = s.ch;
            c.width = char(s.width);
            c.fg = s.fg;
            c.bg = s.bg;
            c.attrs.bold = s.attrs & 1;
            c.attrs.underline = (s.attrs >> 1) & 3;
            c.attrs.italic = (s.attrs & 8) != 0;
            c.attrs.reverse = (s.attrs & 16) != 0;
            c.attrs.strike = (s.attrs & 32) != 0;
            c.attrs.conceal = (s.attrs & 64) != 0;
            c.attrs.blink = (s.attrs & 128) != 0;
        } else {
            c.chars[0] = 0;
            c.width = 1;
            vterm_color_indexed(&c.fg, 7);
            c.fg.type = VTERM_COLOR_DEFAULT_FG;
            vterm_color_indexed(&c.bg, 0);
            c.bg.type = VTERM_COLOR_DEFAULT_BG;
        }
    }
    t->scheduleUpdate();
    return 1;
}

int TermView::cbClear(void *u)
{
    static_cast<TermView *>(u)->clearScrollback();
    return 1;
}

void TermView::cbOutput(const char *s, size_t len, void *u)
{
    static_cast<TermView *>(u)->writePty(QByteArray(s, int(len)));
}

bool TermView::start(const QString &dir, const QString &command)
{
    struct passwd *pw = getpwuid(getuid());
    QString shell = qEnvironmentVariable("SHELL");
    if (shell.isEmpty() && pw && pw->pw_shell)
        shell = QString::fromLocal8Bit(pw->pw_shell);
    {
        const QSettings set;
        const QString custom = set.value(QStringLiteral("Startup/ShellCommand")).toString();
        if (set.value(QStringLiteral("Startup/UseShellCommand"), false).toBool() && QFileInfo(custom).isExecutable())
            shell = custom;
    }
    if (shell.isEmpty() || !QFileInfo(shell).isExecutable())
        shell = QStringLiteral("/bin/sh");
    m_shellName = QFileInfo(shell).fileName();
    QString cwd = dir;
    if (cwd.isEmpty() || !QFileInfo(cwd).isDir())
        cwd = QDir::homePath();

    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("TERM"), m_profile.termType.isEmpty() ? QStringLiteral("xterm-256color") : m_profile.termType);
    env.insert(QStringLiteral("COLORTERM"), QStringLiteral("truecolor"));
    env.insert(QStringLiteral("TERM_PROGRAM"), QStringLiteral("Mavernix_Terminal"));
    env.insert(QStringLiteral("TERM_PROGRAM_VERSION"), QStringLiteral(MAVERNIX_APPS_VERSION));
    env.remove(QStringLiteral("COLUMNS"));
    env.remove(QStringLiteral("LINES"));
    env.remove(QStringLiteral("DESKTOP_STARTUP_ID"));
    env.remove(QStringLiteral("XDG_ACTIVATION_TOKEN"));
    if (!env.contains(QStringLiteral("LANG")))
        env.insert(QStringLiteral("LANG"), QStringLiteral("C.UTF-8"));
    QList<QByteArray> envStore;
    for (const QString &k : env.keys())
        envStore << (k + QLatin1Char('=') + env.value(k)).toLocal8Bit();
    std::vector<char *> envp;
    for (QByteArray &e : envStore)
        envp.push_back(e.data());
    envp.push_back(nullptr);

    QByteArray shellPath = shell.toLocal8Bit();
    QByteArray argv0 = "-" + m_shellName.toLocal8Bit();
    QByteArray dashC = "-c";
    QByteArray cmd = command.toLocal8Bit();
    QByteArray cwdBytes = cwd.toLocal8Bit();
    QByteArray dashInit = "-C";
    QByteArray macPrompt =
        "function fish_greeting; end; "
        "function fish_title; end; "
        "function fish_right_prompt; end; "
        "function fish_mode_prompt; end; "
        "function fish_prompt; "
        "set -l d (string replace -r '.*/' '' -- $PWD); "
        "test \"$PWD\" = \"$HOME\"; and set d '~'; "
        "test \"$PWD\" = /; and set d /; "
        "printf '%s:%s %s$ ' (prompt_hostname) $d $USER; "
        "end";
    const bool fishMac = m_shellName == QLatin1String("fish") && QSettings().value(QStringLiteral("Startup/MacPrompt"), true).toBool();
    const bool bashMac = m_shellName == QLatin1String("bash") && command.isEmpty()
        && QSettings().value(QStringLiteral("Startup/MacPrompt"), true).toBool();
    QByteArray bashName = "bash", rcFlag = "--rcfile", rcPath, dashI = "-i";
    if (bashMac) {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
        QDir().mkpath(dir);
        const QString path = dir + QStringLiteral("/mac-bashrc");
        QFile rc(path);
        if (rc.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            rc.write("# Written by Mavernix Terminal (Startup/MacPrompt=false turns it off).\n"
                     "[ -f /etc/profile ] && . /etc/profile\n"
                     "__mx_read=\n"
                     "for __mx_f in ~/.bash_profile ~/.bash_login ~/.profile; do\n"
                     "  if [ -f \"$__mx_f\" ]; then . \"$__mx_f\"; __mx_read=1; break; fi\n"
                     "done\n"
                     "[ -z \"$__mx_read\" ] && [ -f ~/.bashrc ] && . ~/.bashrc\n"
                     "unset __mx_f __mx_read\n"
                     "PS1='\\h:\\W \\u\\$ '\n");
            rc.close();
            rcPath = path.toLocal8Bit();
        }
    }
    std::vector<char *> argv{argv0.data()};
    if (bashMac && !rcPath.isEmpty()) {
        argv[0] = bashName.data();
        argv.push_back(rcFlag.data());
        argv.push_back(rcPath.data());
        argv.push_back(dashI.data());
    }
    if (fishMac) {
        argv.push_back(dashInit.data());
        argv.push_back(macPrompt.data());
    }
    if (!command.isEmpty()) {
        argv.push_back(dashC.data());
        argv.push_back(cmd.data());
    }
    argv.push_back(nullptr);

    struct winsize ws {};
    ws.ws_row = ushort(m_rows);
    ws.ws_col = ushort(m_cols);
    ws.ws_xpixel = ushort(m_cols * m_cw);
    ws.ws_ypixel = ushort(m_rows * m_ch);
    char name[128] = {0};
    int fd = -1;
    const pid_t pid = forkpty(&fd, name, nullptr, &ws);
    if (pid < 0)
        return false;
    if (pid == 0) {
        if (chdir(cwdBytes.constData()) != 0)
            (void)!chdir("/");
        for (int s : {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGCHLD, SIGPIPE, SIGTSTP, SIGTTIN, SIGTTOU})
            signal(s, SIG_DFL);
        sigset_t none;
        sigemptyset(&none);
        sigprocmask(SIG_SETMASK, &none, nullptr);
        execve(shellPath.constData(), argv.data(), envp.data());
        _exit(127);
    }
    m_pid = pid;
    m_fd = fd;
    m_tty = QString::fromLocal8Bit(name);
    fcntl(m_fd, F_SETFL, fcntl(m_fd, F_GETFL) | O_NONBLOCK);
    fcntl(m_fd, F_SETFD, FD_CLOEXEC);
    m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, &TermView::readPty);
    m_titleTimer->start();
    if (command.isEmpty()) {
        QSettings set;
        QDateTime last = set.value(QStringLiteral("LastLogin/Time")).toDateTime();
        if (!last.isValid())
            last = QDateTime::currentDateTime();
        const QString lastTty = set.value(QStringLiteral("LastLogin/Tty")).toString();
        const QString thisTty = QStringLiteral("ttys%1").arg(QFileInfo(m_tty).fileName().toInt(), 3, 10, QLatin1Char('0'));
        if (last.isValid()) {
            const QLocale c(QLocale::English);
            const QString when = c.toString(last, QStringLiteral("ddd MMM ")) + QStringLiteral("%1").arg(last.date().day(), 2, 10, QLatin1Char(' '))
                                 + c.toString(last, QStringLiteral(" HH:mm:ss"));
            const QByteArray line = QStringLiteral("Last login: %1 on %2\r\n").arg(when, lastTty.isEmpty() ? thisTty : lastTty).toLocal8Bit();
            vterm_input_write(m_vt, line.constData(), size_t(line.size()));
        }
        set.setValue(QStringLiteral("LastLogin/Time"), QDateTime::currentDateTime());
        set.setValue(QStringLiteral("LastLogin/Tty"), thisTty);
    }
    if (!m_profile.command.isEmpty() && command.isEmpty())
        writePty(m_profile.command.toLocal8Bit() + "\r");
    return true;
}

void TermView::readPty()
{
    char buf[65536];
    int total = 0;
    while (total < (1 << 20)) {
        const ssize_t n = ::read(m_fd, buf, sizeof buf);
        if (n > 0) {
            vterm_input_write(m_vt, buf, size_t(n));
            total += int(n);
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EINTR))
            break;
        m_notifier->setEnabled(false);
        if (m_pid > 0) {
            int status = 0;
            for (int i = 0; i < 50 && waitpid(m_pid, &status, WNOHANG) == 0; ++i)
                usleep(2000);
            m_exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
            m_pid = -m_pid;
        }
        childExited();
        break;
    }
    vterm_screen_flush_damage(m_screen);
    scheduleUpdate();
}

void TermView::writePty(const QByteArray &data)
{
    if (m_fd < 0 || m_pid <= 0)
        return;
    qsizetype off = 0;
    int tries = 0;
    while (off < data.size() && tries < 200) {
        const ssize_t n = ::write(m_fd, data.constData() + off, size_t(data.size() - off));
        if (n > 0) {
            off += n;
        } else if (errno == EAGAIN || errno == EINTR) {
            ++tries;
            usleep(1000);
        } else {
            break;
        }
    }
}

void TermView::childExited()
{
    if (m_notifier)
        m_notifier->setEnabled(false);
    m_titleTimer->stop();
    const bool clean = m_exitCode == 0;
    const char msg[] = "\r\n[Process completed]";
    vterm_input_write(m_vt, msg, sizeof msg - 1);
    vterm_screen_flush_damage(m_screen);
    m_cursorVisible = false;
    scheduleUpdate();
    emit titleChanged();
    emit finished(m_exitCode, clean);
}

QString TermView::processName() const
{
    if (m_pid <= 0)
        return QString();
    const pid_t pg = m_fd >= 0 ? tcgetpgrp(m_fd) : -1;
    QFile f(QStringLiteral("/proc/%1/comm").arg(pg > 0 ? pg : m_pid));
    if (f.open(QIODevice::ReadOnly))
        return QString::fromLocal8Bit(f.readAll()).trimmed();
    return m_shellName;
}

QStringList TermView::processes() const
{
    if (m_pid <= 0)
        return {};
    QHash<int, QList<int>> children;
    QHash<int, QString> names;
    for (const QString &d : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs)) {
        bool ok = false;
        const int pid = d.toInt(&ok);
        if (!ok)
            continue;
        QFile f(QStringLiteral("/proc/%1/stat").arg(pid));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QByteArray s = f.readAll();
        const int open = s.indexOf('('), close = s.lastIndexOf(')');
        if (open < 0 || close < 0)
            continue;
        names.insert(pid, QString::fromLocal8Bit(s.mid(open + 1, close - open - 1)));
        const QList<QByteArray> rest = s.mid(close + 2).split(' ');
        if (rest.size() > 1)
            children[rest[1].toInt()].append(pid);
    }
    QStringList out;
    QList<int> queue{m_pid};
    while (!queue.isEmpty()) {
        const int p = queue.takeFirst();
        out << names.value(p, m_shellName);
        queue << children.value(p);
    }
    return out;
}

bool TermView::hasRunningProcesses() const
{
    if (m_pid <= 0 || m_fd < 0)
        return false;
    const pid_t pg = tcgetpgrp(m_fd);
    return pg > 0 && pg != m_pid;
}

QString TermView::workingDirectory() const
{
    if (m_pid <= 0)
        return QDir::homePath();
    const QString cwd = QFile::symLinkTarget(QStringLiteral("/proc/%1/cwd").arg(m_pid));
    return cwd.isEmpty() ? QDir::homePath() : cwd;
}

void TermView::setCustomTitle(const QString &t)
{
    m_customTitle = t;
    emit titleChanged();
}

QString TermView::title() const
{
    QStringList parts;
    QString custom = !m_customTitle.isEmpty() ? m_customTitle : m_vtTitle;
    QString cwdName;
    if (m_pid > 0) {
        const QString cwd = QFileInfo(QStringLiteral("/proc/%1/cwd").arg(m_pid)).symLinkTarget();
        if (!cwd.isEmpty())
            cwdName = cwd == QLatin1String("/") ? cwd : QFileInfo(cwd).fileName();
    }
    if (custom.isEmpty())
        custom = !cwdName.isEmpty() ? cwdName : m_profile.customTitle;
    if (!custom.isEmpty())
        parts << custom;
    if (m_profile.titleProcess && m_pid > 0)
        parts << processName();
    if (m_profile.titleShell && m_pid > 0)
        parts << m_shellName;
    if (m_profile.titleTty && !m_tty.isEmpty())
        parts << QFileInfo(m_tty).fileName();
    if (m_profile.titleSize)
        parts << QStringLiteral("%1×%2").arg(m_cols).arg(m_rows);
    parts.removeDuplicates();
    return parts.join(QStringLiteral(" — "));
}

QString TermView::tabTitle() const
{
    if (!m_customTitle.isEmpty())
        return m_customTitle;
    if (!m_vtTitle.isEmpty())
        return m_vtTitle;
    return m_pid > 0 ? processName() : m_shellName;
}

void TermView::setProfile(const Profile &p)
{
    const bool fontChanged = p.fontFamily != m_profile.fontFamily || p.fontPointSize != m_profile.fontPointSize ||
                             p.antialias != m_profile.antialias || !m_ch;
    m_profile = p;
    m_shown = p.resolved();
    m_contrastCache.clear();
    if (m_profile.blinkCursor)
        m_blink->start();
    else
        m_blink->stop();
    m_cursorBlinkOn = true;
    applyFont();
    Q_UNUSED(fontChanged);
    QPalette pal = palette();
    pal.setColor(QPalette::Window, m_shown.background);
    setPalette(pal);
    update();
}

void TermView::applyFont()
{
    m_font = m_profile.font();
    m_boldFont = m_font;
    if (m_profile.boldFonts)
        m_boldFont.setBold(true);
    const QFontMetricsF fm(m_font);
    m_cw = fm.horizontalAdvance(QLatin1Char('M'));
    m_ch = qCeil(fm.height());
    m_ascent = qRound(fm.ascent());
    resizeGrid();
    update();
}

QSize TermView::sizeForGrid(int cols, int rows) const
{
    const bool overlayBar = m_bar->style()->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, m_bar) != 0;
    const int barReserve = overlayBar ? 0 : (m_bar->sizeHint().width() + 2);
    return QSize(qCeil(cols * m_cw) + 2 * m_pad + barReserve, rows * m_ch + 2 * m_pad);
}

void TermView::setGrid(int cols, int rows)
{
    m_cols = qMax(2, cols);
    m_rows = qMax(1, rows);
    vterm_set_size(m_vt, m_rows, m_cols);
    vterm_screen_flush_damage(m_screen);
    if (m_fd >= 0) {
        struct winsize ws {};
        ws.ws_row = ushort(m_rows);
        ws.ws_col = ushort(m_cols);
        ws.ws_xpixel = ushort(m_cols * m_cw);
        ws.ws_ypixel = ushort(m_rows * m_ch);
        ioctl(m_fd, TIOCSWINSZ, &ws);
    }
    updateScrollBar();
    emit gridChanged(m_cols, m_rows);
    emit titleChanged();
    update();
}

void TermView::resizeGrid()
{
    const int barW = m_bar->sizeHint().width();
    m_bar->setGeometry(width() - barW, 0, barW, height());
    const bool overlayBar = m_bar->style()->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, m_bar) != 0;
    const int barReserve = overlayBar ? 0 : (barW + 2);
    const int cols = int((width() - 2 * m_pad - barReserve) / m_cw);
    const int rows = (height() - 2 * m_pad) / m_ch;
    if (cols > 1 && rows > 0 && (cols != m_cols || rows != m_rows))
        setGrid(cols, rows);
}

void TermView::resizeEvent(QResizeEvent *)
{
    resizeGrid();
}

void TermView::zoomFont(int delta)
{
    static const qreal sizes[] = {6, 7, 8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 24, 28, 32, 36, 48, 64};
    qreal cur = m_profile.fontPointSize;
    int idx = 0;
    for (int i = 0; i < int(std::size(sizes)); ++i)
        if (sizes[i] <= cur + 0.01)
            idx = i;
    if (delta == 0)
        cur = Profiles::instance().get(m_profile.name).fontPointSize;
    else
        cur = sizes[qBound(0, idx + delta, int(std::size(sizes)) - 1)];
    const int cols = m_cols, rows = m_rows;
    m_profile.fontPointSize = cur;
    applyFont();
    if (QWidget *w = window()) {
        const QSize want = sizeForGrid(cols, rows);
        w->resize(w->size() + (want - size()));
    }
}

void TermView::updateScrollBar()
{
    QSignalBlocker b(m_bar);
    const int n = int(m_scrollback.size());
    m_bar->setRange(0, n);
    m_bar->setPageStep(m_rows);
    m_bar->setSingleStep(1);
    m_bar->setValue(n - m_scroll);
}

QRect TermView::cellPixelRect(int screenRow, int startCol, int endCol) const
{
    const int row = screenRow + m_scroll;
    const int x0 = qMax(0, int(std::floor(m_pad + startCol * m_cw)) - 2);
    const int x1 = qMin(width(), int(std::ceil(m_pad + qMax(startCol + 1, endCol) * m_cw)) + 2);
    const int y0 = qMax(0, m_pad + row * m_ch - 2);
    const int y1 = qMin(height(), m_pad + (row + 1) * m_ch + 2);
    if (x1 <= x0 || y1 <= y0)
        return QRect();
    return QRect(x0, y0, x1 - x0, y1 - y0);
}

void TermView::scheduleUpdate(const QRect &rect)
{
    if (rect.isNull())
        m_dirtyAll = true;
    else if (!m_dirtyAll)
        m_dirtyRect = m_dirtyRect.isEmpty() ? rect : m_dirtyRect.united(rect);
    if (!m_paintTimer->isActive())
        m_paintTimer->start();
}

static QColor xterm256(int i)
{
    if (i < 232) {
        i -= 16;
        auto v = [](int x) { return x ? 55 + x * 40 : 0; };
        return QColor(v(i / 36), v((i / 6) % 6), v(i % 6));
    }
    const int g = 8 + (i - 232) * 10;
    return QColor(g, g, g);
}

QColor TermView::resolve(const VTermColor &c, bool fg, bool bold) const
{
    if (fg && VTERM_COLOR_IS_DEFAULT_FG(&c))
        return bold ? m_shown.boldText : m_shown.text;
    if (!fg && VTERM_COLOR_IS_DEFAULT_BG(&c))
        return m_shown.background;
    if (VTERM_COLOR_IS_INDEXED(&c)) {
        int i = c.indexed.idx;
        if (i < 16) {
            if (fg && bold && i < 8 && m_profile.brightBold)
                i += 8;
            return m_shown.ansi[i];
        }
        return xterm256(i);
    }
    return QColor(c.rgb.red, c.rgb.green, c.rgb.blue);
}

static qreal lum(const QColor &c)
{
    auto ch = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * ch(c.redF()) + 0.7152 * ch(c.greenF()) + 0.0722 * ch(c.blueF());
}

QColor TermView::readable(const QColor &fg, const QColor &bg) const
{
    const quint64 key = (quint64(fg.rgb()) << 32) | bg.rgb();
    const auto it = m_contrastCache.constFind(key);
    if (it != m_contrastCache.constEnd())
        return *it;
    const qreal lb = lum(bg);
    auto contrast = [&](const QColor &c) {
        const qreal l = lum(c);
        return (qMax(l, lb) + 0.05) / (qMin(l, lb) + 0.05);
    };
    const qreal want = 4.0;
    QColor out = fg;
    if (contrast(fg) < want) {
        float h, s, l, a;
        fg.getHslF(&h, &s, &l, &a);
        const bool lighten = lb < 0.18;
        for (int step = 1; step <= 25; ++step) {
            const float nl = lighten ? qMin(1.0f, l + step * 0.04f) : qMax(0.0f, l - step * 0.04f);
            out = QColor::fromHslF(h < 0 ? 0 : h, s, nl);
            if (contrast(out) >= want)
                break;
        }
    }
    m_contrastCache.insert(key, out);
    return out;
}

TermView::Line TermView::lineAt(qint64 abs) const
{
    const qint64 sbIndex = abs - m_dropped;
    if (sbIndex < 0)
        return {};
    if (sbIndex < qint64(m_scrollback.size()))
        return m_scrollback[size_t(sbIndex)];
    const int row = int(sbIndex - qint64(m_scrollback.size()));
    if (row >= m_rows)
        return {};
    Line line(m_cols);
    VTermScreenCell c;
    for (int col = 0; col < m_cols; ++col) {
        vterm_screen_get_cell(m_screen, VTermPos{row, col}, &c);
        line[col] = fromVTerm(c);
    }
    return line;
}

const TermView::Line &TermView::lineRef(qint64 abs) const
{
    static const Line emptyLine;
    const qint64 sbIndex = abs - m_dropped;
    if (sbIndex < 0)
        return emptyLine;
    if (sbIndex < qint64(m_scrollback.size()))
        return m_scrollback[size_t(sbIndex)];
    const int row = int(sbIndex - qint64(m_scrollback.size()));
    if (row >= m_rows)
        return emptyLine;
    m_rowBuf.resize(m_cols);
    VTermScreenCell c;
    for (int col = 0; col < m_cols; ++col) {
        vterm_screen_get_cell(m_screen, VTermPos{row, col}, &c);
        m_rowBuf[col] = fromVTerm(c);
    }
    return m_rowBuf;
}

static bool inSel(QPair<qint64, int> a, QPair<qint64, int> b, qint64 line, int col)
{
    if (a > b)
        std::swap(a, b);
    const QPair<qint64, int> p{line, col};
    return !(p < a) && p < b;
}

void TermView::paintEvent(QPaintEvent *e)
{
    QPainter p(this);
    const QColor pageBg = m_reverse ? m_shown.text : m_shown.background;
    const bool overlayBar = m_bar->style()->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, m_bar) != 0;
    const int textW = overlayBar ? width() : (width() - m_bar->width());
    const QRect clip = e ? e->rect() : rect();
    p.fillRect(clip.intersected(QRect(0, 0, textW, height())), pageBg);
    const bool selActive = hasSelection();
    QColor selColor = m_shown.selection;
    if (!m_focused || !window()->isActiveWindow())
        selColor = QColor::fromHslF(selColor.hslHueF() < 0 ? 0 : selColor.hslHueF(), selColor.hslSaturationF() * 0.15f,
                                    selColor.lightnessF());
    const qint64 top = topAbs();
    const qint64 cursorAbs = screenAbs() + m_cursor.row;
    const int firstRow = qMax(0, (clip.top() - m_pad) / m_ch);
    const int lastRow = qMin(m_rows - 1, (clip.bottom() - m_pad) / m_ch);

    for (int row = firstRow; row <= lastRow; ++row) {
        const qint64 abs = top + row;
        const Line &line = lineRef(abs);
        const int y = m_pad + row * m_ch;
        int col = 0;
        while (col < m_cols) {
            QColor bg = pageBg;
            int w = 1;
            if (col < line.size()) {
                const Cell &c = line[col];
                const bool rev = ((c.attrs & 16) != 0) != m_reverse;
                bg = rev ? resolve(c.fg, true, c.attrs & 1) : resolve(c.bg, false, false);
                if (m_reverse && !rev && VTERM_COLOR_IS_DEFAULT_BG(&c.bg))
                    bg = m_shown.text;
                w = c.width;
            }
            if (selActive && inSel(m_selStart, m_selEnd, abs, col))
                bg = selColor;
            if (bg != pageBg)
                p.fillRect(QRectF(m_pad + col * m_cw, y, m_cw * w + 0.5, m_ch), bg);
            col += w;
        }
        col = 0;
        while (col < line.size() && col < m_cols) {
            const Cell &c = line[col];
            const int w = c.width;
            if (c.ch == 0 || c.ch == ' ' || (c.attrs & 64)) {
                if (c.attrs & 6) {
                    const bool rev = ((c.attrs & 16) != 0) != m_reverse;
                    QColor fg = rev ? resolve(c.bg, false, false) : resolve(c.fg, true, c.attrs & 1);
                    p.fillRect(QRectF(m_pad + col * m_cw, y + m_ascent + 1, m_cw * w, 1), fg);
                }
                col += w;
                continue;
            }
            const bool bold = c.attrs & 1;
            const bool rev = ((c.attrs & 16) != 0) != m_reverse;
            QColor fg = rev ? resolve(c.bg, false, false) : resolve(c.fg, true, bold);
            QColor bg = rev ? resolve(c.fg, true, bold) : resolve(c.bg, false, false);
            if (m_reverse && !rev && VTERM_COLOR_IS_DEFAULT_FG(&c.fg))
                fg = m_shown.background;
            if (selActive && inSel(m_selStart, m_selEnd, abs, col))
                bg = selColor;
            fg = readable(fg, bg);
            const bool atCursor = m_focused && m_cursorVisible && m_scroll == 0 && abs == cursorAbs && col == m_cursor.col &&
                                  m_cursorBlinkOn && m_pid > 0 && (m_cursorShape == 0 ? m_profile.cursorShape == Profile::Block : m_cursorShape == 1);
            if (atCursor)
                fg = readable(m_shown.background, m_shown.cursor);
            QString run;
            run.append(QString::fromUcs4(&c.ch, 1));
            int end = col + w;
            if (c.ch < 128 && !atCursor) {
                while (end < line.size() && end < m_cols) {
                    const Cell &d = line[end];
                    if (d.ch < 33 || d.ch > 126 || d.attrs != c.attrs || memcmp(&d.fg, &c.fg, sizeof d.fg) != 0 ||
                        memcmp(&d.bg, &c.bg, sizeof d.bg) != 0)
                        break;
                    if (selActive && inSel(m_selStart, m_selEnd, abs, end) != inSel(m_selStart, m_selEnd, abs, col))
                        break;
                    if (abs == cursorAbs && end == m_cursor.col)
                        break;
                    run.append(QChar(char16_t(d.ch)));
                    ++end;
                }
            }
            QFont f = bold ? m_boldFont : m_font;
            if (c.attrs & 8)
                f.setItalic(true);
            if (c.attrs & 6)
                f.setUnderline(true);
            if (c.attrs & 32)
                f.setStrikeOut(true);
            p.setFont(f);
            p.setPen(fg);
            if (run.size() == 1 || c.ch >= 128) {
                p.drawText(QRectF(m_pad + col * m_cw, y, m_cw * w, m_ch), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextDontClip, run);
            } else {
                p.drawText(QPointF(m_pad + col * m_cw, y + m_ascent), run);
            }
            col = end;
        }
    }

    const int crow = int(cursorAbs - top);
    if (m_cursorVisible && m_pid > 0 && crow >= firstRow && crow <= lastRow && m_cursorBlinkOn) {
        const QRectF cell(m_pad + m_cursor.col * m_cw, m_pad + crow * m_ch, m_cw, m_ch);
        int shape = m_cursorShape == 0 ? int(m_profile.cursorShape) + 1 : m_cursorShape;
        p.setRenderHint(QPainter::Antialiasing, false);
        if (!m_focused || !window()->isActiveWindow()) {
            p.setPen(m_shown.cursor);
            p.setBrush(Qt::NoBrush);
            p.drawRect(cell.adjusted(0, 0, -1, -1));
        } else if (shape == 1) {
            p.fillRect(cell, m_shown.cursor);
            const Line &line = lineRef(cursorAbs);
            if (m_cursor.col < line.size() && line[m_cursor.col].ch > ' ') {
                p.setFont(line[m_cursor.col].attrs & 1 ? m_boldFont : m_font);
                p.setPen(readable(m_shown.background, m_shown.cursor));
                p.drawText(cell, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextDontClip, QString::fromUcs4(&line[m_cursor.col].ch, 1));
            }
        } else if (shape == 2) {
            p.fillRect(QRectF(cell.left(), cell.bottom() - 2, cell.width(), 2), m_shown.cursor);
        } else {
            p.fillRect(QRectF(cell.left(), cell.top(), 2, cell.height()), m_shown.cursor);
        }
    }

    if (!m_preedit.isEmpty() && crow >= firstRow && crow <= lastRow) {
        QFont f = m_font;
        f.setUnderline(true);
        p.setFont(f);
        const QRectF r(m_pad + m_cursor.col * m_cw, m_pad + crow * m_ch, QFontMetricsF(f).horizontalAdvance(m_preedit), m_ch);
        p.fillRect(r, m_shown.background);
        p.setPen(m_shown.text);
        p.drawText(r, Qt::AlignLeft | Qt::AlignVCenter, m_preedit);
    }

    if (m_flash > 0) {
        QColor c = lum(m_shown.background) > 0.5 ? QColor(0, 0, 0) : QColor(255, 255, 255);
        c.setAlphaF(float(0.25 * m_flash));
        p.fillRect(clip.intersected(QRect(0, 0, textW, height())), c);
    }
    if (clip.right() >= textW - 1)
        p.fillRect(QRect(textW - 1, clip.top(), 1, clip.height()), Aqua::Theme::c().hairline);
}

void TermView::flashBell()
{
    auto *a = new QVariantAnimation(this);
    a->setStartValue(1.0);
    a->setEndValue(0.0);
    a->setDuration(180);
    connect(a, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) {
        m_flash = v.toReal();
        update();
    });
    a->start(QAbstractAnimation::DeleteWhenStopped);
}

VTermModifier TermView::mods(Qt::KeyboardModifiers m) const
{
    int r = VTERM_MOD_NONE;
    if (m & Qt::ShiftModifier)
        r |= VTERM_MOD_SHIFT;
    if (m & Qt::ControlModifier)
        r |= VTERM_MOD_CTRL;
    if ((m & Qt::AltModifier) && m_profile.optionAsMeta)
        r |= VTERM_MOD_ALT;
    return VTermModifier(r);
}

bool TermView::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride) {
        auto *k = static_cast<QKeyEvent *>(e);
        const Qt::KeyboardModifiers m = k->modifiers() & ~Qt::KeypadModifier;
        const int key = k->key();
        const bool menuKey = (m & Qt::ControlModifier && m & Qt::ShiftModifier) ||
                             (m == Qt::ControlModifier && (key == Qt::Key_Plus || key == Qt::Key_Equal || key == Qt::Key_Minus ||
                                                           key == Qt::Key_0 || key == Qt::Key_PageUp || key == Qt::Key_PageDown)) ||
                             (m & Qt::MetaModifier);
        if (!menuKey && (m & (Qt::ControlModifier | Qt::AltModifier) || key == Qt::Key_Tab || key == Qt::Key_Backtab ||
                         key == Qt::Key_Escape || (key >= Qt::Key_F1 && key <= Qt::Key_F12))) {
            e->accept();
            return true;
        }
    }
    if (e->type() == QEvent::WindowActivate || e->type() == QEvent::WindowDeactivate)
        update();
    return QWidget::event(e);
}

void TermView::keyPressEvent(QKeyEvent *e)
{
    const Qt::KeyboardModifiers qm = e->modifiers();
    const int key = e->key();
    if (qm & Qt::ShiftModifier && !(qm & Qt::ControlModifier)) {
        switch (key) {
        case Qt::Key_PageUp:
            scrollPages(-1);
            return;
        case Qt::Key_PageDown:
            scrollPages(1);
            return;
        case Qt::Key_Home:
            if (!m_altScreen) {
                scrollToTop();
                return;
            }
            break;
        case Qt::Key_End:
            if (!m_altScreen) {
                scrollToBottom();
                return;
            }
            break;
        default:
            break;
        }
    }
    if (m_pid <= 0)
        return;
    const VTermModifier mod = mods(qm);
    VTermKey vk = VTERM_KEY_NONE;
    switch (key) {
    case Qt::Key_Return:
        vk = VTERM_KEY_ENTER;
        break;
    case Qt::Key_Enter:
        vk = (qm & Qt::KeypadModifier) ? VTERM_KEY_KP_ENTER : VTERM_KEY_ENTER;
        break;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        vk = VTERM_KEY_TAB;
        break;
    case Qt::Key_Backspace:
        vk = VTERM_KEY_BACKSPACE;
        break;
    case Qt::Key_Escape:
        vk = VTERM_KEY_ESCAPE;
        break;
    case Qt::Key_Up:
        vk = VTERM_KEY_UP;
        break;
    case Qt::Key_Down:
        vk = VTERM_KEY_DOWN;
        break;
    case Qt::Key_Left:
        vk = VTERM_KEY_LEFT;
        break;
    case Qt::Key_Right:
        vk = VTERM_KEY_RIGHT;
        break;
    case Qt::Key_Insert:
        vk = VTERM_KEY_INS;
        break;
    case Qt::Key_Delete:
        vk = VTERM_KEY_DEL;
        break;
    case Qt::Key_Home:
        vk = VTERM_KEY_HOME;
        break;
    case Qt::Key_End:
        vk = VTERM_KEY_END;
        break;
    case Qt::Key_PageUp:
        vk = VTERM_KEY_PAGEUP;
        break;
    case Qt::Key_PageDown:
        vk = VTERM_KEY_PAGEDOWN;
        break;
    default:
        if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
            vk = VTermKey(VTERM_KEY_FUNCTION(key - Qt::Key_F1 + 1));
        break;
    }
    if (vk != VTERM_KEY_NONE) {
        VTermModifier m = mod;
        if (key == Qt::Key_Backtab)
            m = VTermModifier(m | VTERM_MOD_SHIFT);
        vterm_keyboard_key(m_vt, vk, m);
    } else if (qm & Qt::ControlModifier && !(qm & Qt::ShiftModifier && key >= Qt::Key_A && key <= Qt::Key_Z) &&
               ((key >= Qt::Key_A && key <= Qt::Key_Z) || key == Qt::Key_Space || key == Qt::Key_At || key == Qt::Key_BracketLeft ||
                key == Qt::Key_Backslash || key == Qt::Key_BracketRight || key == Qt::Key_AsciiCircum || key == Qt::Key_Underscore ||
                key == Qt::Key_Minus || key == Qt::Key_Slash || key == Qt::Key_Question)) {
        uint32_t ch = key >= Qt::Key_A && key <= Qt::Key_Z ? uint32_t(key - Qt::Key_A + 'a') : uint32_t(key);
        if (key == Qt::Key_Space)
            ch = ' ';
        if (key == Qt::Key_Minus || key == Qt::Key_Slash)
            ch = '_';
        vterm_keyboard_unichar(m_vt, ch, VTermModifier(mod & ~VTERM_MOD_SHIFT));
    } else {
        const QString t = e->text();
        if (t.isEmpty()) {
            QWidget::keyPressEvent(e);
            return;
        }
        const VTermModifier m = VTermModifier(mod & VTERM_MOD_ALT);
        for (uint ch : t.toUcs4()) {
            if (ch < 32 && !(mod & VTERM_MOD_CTRL)) {
                writePty(QByteArray(1, char(ch)));
                continue;
            }
            vterm_keyboard_unichar(m_vt, ch, m);
        }
    }
    if (m_scroll != 0)
        scrollToBottom();
    m_cursorBlinkOn = true;
    if (m_profile.blinkCursor)
        m_blink->start();
}

void TermView::inputMethodEvent(QInputMethodEvent *e)
{
    if (!e->commitString().isEmpty())
        sendText(e->commitString());
    m_preedit = e->preeditString();
    update();
    e->accept();
}

QVariant TermView::inputMethodQuery(Qt::InputMethodQuery q) const
{
    if (q == Qt::ImCursorRectangle) {
        const int crow = int(screenAbs() + m_cursor.row - topAbs());
        return QRect(qRound(m_pad + m_cursor.col * m_cw), m_pad + crow * m_ch, qCeil(m_cw), m_ch);
    }
    if (q == Qt::ImFont)
        return m_font;
    return QWidget::inputMethodQuery(q);
}

void TermView::sendText(const QString &text)
{
    for (uint ch : text.toUcs4())
        vterm_keyboard_unichar(m_vt, ch, VTERM_MOD_NONE);
    if (m_scroll)
        scrollToBottom();
}

void TermView::focusInEvent(QFocusEvent *)
{
    m_focused = true;
    m_bellPending = false;
    vterm_state_focus_in(vterm_obtain_state(m_vt));
    update();
}

void TermView::focusOutEvent(QFocusEvent *)
{
    m_focused = false;
    vterm_state_focus_out(vterm_obtain_state(m_vt));
    update();
}

QPoint TermView::cellAt(const QPoint &pos, bool clamp) const
{
    int col = int((pos.x() - m_pad) / m_cw);
    int row = (pos.y() - m_pad) / m_ch;
    if (clamp) {
        col = qBound(0, col, m_cols - 1);
        row = qBound(0, row, m_rows - 1);
    }
    return QPoint(col, row);
}

QPair<qint64, int> TermView::absAt(const QPoint &pos) const
{
    const int row = qBound(0, (pos.y() - m_pad) / m_ch, m_rows - 1);
    const int col = qBound(0, int(std::lround((pos.x() - m_pad) / m_cw)), m_cols);
    if (pos.y() < 0)
        return {topAbs() + row, 0};
    return {topAbs() + row, col};
}

bool TermView::mouseReporting() const
{
    return m_mouseMode != VTERM_PROP_MOUSE_NONE && !(QApplication::keyboardModifiers() & Qt::ShiftModifier);
}

static int vtermButton(Qt::MouseButton b)
{
    return b == Qt::LeftButton ? 1 : b == Qt::MiddleButton ? 2 : b == Qt::RightButton ? 3 : 0;
}

void TermView::mousePressEvent(QMouseEvent *e)
{
    setFocus();
    if (mouseReporting() && m_scroll == 0) {
        const QPoint c = cellAt(e->position().toPoint());
        vterm_mouse_move(m_vt, c.y(), c.x(), mods(e->modifiers()));
        vterm_mouse_button(m_vt, vtermButton(e->button()), true, mods(e->modifiers()));
        return;
    }
    if (e->button() == Qt::MiddleButton) {
        pasteSelection();
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    const auto at = absAt(e->position().toPoint());
    if (QDateTime::currentMSecsSinceEpoch() - m_doubleAt < QApplication::doubleClickInterval() && at.first == m_doubleLine) {
        m_doubleAt = 0;
        m_selStart = {at.first, 0};
        m_selEnd = {at.first, m_cols};
        m_selAnchor = at;
        m_selMode = 2;
        m_selecting = true;
        QApplication::clipboard()->setText(selectedText(), QClipboard::Selection);
        update();
        return;
    }
    if (e->modifiers() & Qt::ShiftModifier && hasSelection()) {
        m_selEnd = at;
    } else {
        m_selAnchor = at;
        m_selStart = m_selEnd = at;
        m_selMode = 0;
    }
    m_selecting = true;
    update();
}

void TermView::mouseMoveEvent(QMouseEvent *e)
{
    if (mouseReporting() && m_scroll == 0) {
        if (m_mouseMode == VTERM_PROP_MOUSE_MOVE || (m_mouseMode == VTERM_PROP_MOUSE_DRAG && e->buttons())) {
            const QPoint c = cellAt(e->position().toPoint());
            vterm_mouse_move(m_vt, c.y(), c.x(), mods(e->modifiers()));
        }
        return;
    }
    if (!m_selecting || !(e->buttons() & Qt::LeftButton))
        return;
    if (e->position().y() < 0)
        scrollLines(-1);
    else if (e->position().y() > height())
        scrollLines(1);
    auto at = absAt(e->position().toPoint());
    if (m_selMode == 2) {
        if (at < m_selAnchor) {
            m_selStart = {at.first, 0};
            m_selEnd = {m_selAnchor.first, m_cols};
        } else {
            m_selStart = {m_selAnchor.first, 0};
            m_selEnd = {at.first, m_cols};
        }
    } else {
        m_selStart = m_selAnchor;
        m_selEnd = at;
    }
    update();
}

void TermView::mouseReleaseEvent(QMouseEvent *e)
{
    if (mouseReporting() && m_scroll == 0) {
        const QPoint c = cellAt(e->position().toPoint());
        vterm_mouse_move(m_vt, c.y(), c.x(), mods(e->modifiers()));
        vterm_mouse_button(m_vt, vtermButton(e->button()), false, mods(e->modifiers()));
        return;
    }
    if (m_selecting) {
        m_selecting = false;
        if (m_selStart > m_selEnd)
            std::swap(m_selStart, m_selEnd);
        if (hasSelection())
            QApplication::clipboard()->setText(selectedText(), QClipboard::Selection);
        emit selectionChanged();
    }
}

void TermView::mouseDoubleClickEvent(QMouseEvent *e)
{
    if (mouseReporting() && m_scroll == 0) {
        mousePressEvent(e);
        return;
    }
    if (e->button() != Qt::LeftButton)
        return;
    const auto at = absAt(e->position().toPoint());
    const int col = qBound(0, int((e->position().x() - m_pad) / m_cw), m_cols - 1);
    selectWord(at.first, col);
    m_selecting = true;
    m_doubleAt = QDateTime::currentMSecsSinceEpoch();
    m_doubleLine = at.first;
}

void TermView::selectWord(qint64 line, int col)
{
    const Line l = lineAt(line);
    auto isWord = [&](int i) {
        if (i < 0 || i >= l.size())
            return false;
        const char32_t ch = l[i].ch;
        return ch > ' ' && (QChar::isLetterOrNumber(ch) || QStringLiteral("-_./~:@%+#=?&").contains(QChar(char16_t(ch))));
    };
    if (!isWord(col)) {
        m_selStart = {line, col};
        m_selEnd = {line, col + 1};
    } else {
        int a = col, b = col;
        while (isWord(a - 1))
            --a;
        while (isWord(b + 1))
            ++b;
        m_selStart = {line, a};
        m_selEnd = {line, b + 1};
    }
    m_selAnchor = m_selStart;
    m_selMode = 1;
    QApplication::clipboard()->setText(selectedText(), QClipboard::Selection);
    update();
    emit selectionChanged();
}

void TermView::wheelEvent(QWheelEvent *e)
{
    const int steps = e->angleDelta().y() / 40;
    if (!steps)
        return;
    if (mouseReporting() && m_scroll == 0) {
        const QPoint c = cellAt(e->position().toPoint());
        vterm_mouse_move(m_vt, c.y(), c.x(), mods(e->modifiers()));
        for (int i = 0; i < qAbs(steps); ++i) {
            vterm_mouse_button(m_vt, steps > 0 ? 4 : 5, true, mods(e->modifiers()));
        }
        return;
    }
    if (m_altScreen && m_scroll == 0) {
        for (int i = 0; i < qAbs(steps); ++i)
            vterm_keyboard_key(m_vt, steps > 0 ? VTERM_KEY_UP : VTERM_KEY_DOWN, VTERM_MOD_NONE);
        return;
    }
    scrollLines(-steps);
}

void TermView::clearSelection()
{
    m_selStart = m_selEnd = {0, 0};
    update();
}

QString TermView::selectedText() const
{
    auto a = m_selStart, b = m_selEnd;
    if (a > b)
        std::swap(a, b);
    QStringList lines;
    for (qint64 l = a.first; l <= b.first; ++l) {
        const Line line = lineAt(l);
        const int from = l == a.first ? a.second : 0;
        const int to = l == b.first ? b.second : int(line.size());
        QString s;
        for (int i = from; i < to && i < line.size(); ++i) {
            const char32_t ch = line[i].ch;
            if (ch == 0)
                s += line[i].width == 1 ? QLatin1Char(' ') : QChar();
            else
                s += QString::fromUcs4(&ch, 1);
        }
        while (s.endsWith(QLatin1Char(' ')))
            s.chop(1);
        s.remove(QChar());
        lines << s;
    }
    return lines.join(QLatin1Char('\n'));
}

QString TermView::allText() const
{
    QStringList out;
    for (qint64 l = firstAbs(); l < screenAbs() + m_rows; ++l) {
        const Line line = lineAt(l);
        QString s;
        for (const Cell &c : line)
            s += c.ch ? QString::fromUcs4(&c.ch, 1) : QStringLiteral(" ");
        while (s.endsWith(QLatin1Char(' ')))
            s.chop(1);
        out << s;
    }
    while (!out.isEmpty() && out.last().isEmpty())
        out.removeLast();
    return out.join(QLatin1Char('\n')) + QLatin1Char('\n');
}

void TermView::copy()
{
    if (hasSelection())
        QApplication::clipboard()->setText(selectedText());
}

static void pasteInto(TermView *v, VTerm *vt, const QString &text, const std::function<void(const QByteArray &)> &write)
{
    Q_UNUSED(v);
    QString t = text;
    t.replace(QStringLiteral("\r\n"), QStringLiteral("\r"));
    t.replace(QLatin1Char('\n'), QLatin1Char('\r'));
    vterm_keyboard_start_paste(vt);
    write(t.toUtf8());
    vterm_keyboard_end_paste(vt);
}

static QString shellEscaped(const QString &path)
{
    static const QString special = QStringLiteral(" \t'\"\\()[]{}<>|&;$`!*?#~=%^,");
    QString out;
    out.reserve(path.size() + 8);
    for (const QChar ch : path) {
        if (special.contains(ch))
            out += QLatin1Char('\\');
        out += ch;
    }
    return out;
}

static QString dropText(const QMimeData *md)
{
    if (md->hasUrls()) {
        QStringList parts;
        for (const QUrl &u : md->urls())
            parts << (u.isLocalFile() ? shellEscaped(u.toLocalFile()) : u.toString());
        if (!parts.isEmpty())
            return parts.join(QLatin1Char(' ')) + QLatin1Char(' ');
    }
    return md->hasText() ? md->text() : QString();
}

void TermView::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls() || e->mimeData()->hasText())
        e->acceptProposedAction();
}

void TermView::dragMoveEvent(QDragMoveEvent *e)
{
    if (e->mimeData()->hasUrls() || e->mimeData()->hasText())
        e->acceptProposedAction();
}

void TermView::dropEvent(QDropEvent *e)
{
    const QString t = dropText(e->mimeData());
    if (t.isEmpty() || m_pid <= 0)
        return;
    e->acceptProposedAction();
    if (e->mimeData()->hasUrls())
        writePty(t.toUtf8());
    else
        pasteInto(this, m_vt, t, [this](const QByteArray &b) { writePty(b); });
    activateWindow();
    setFocus();
    scrollToBottom();
}

void TermView::paste()
{
    const QString t = QApplication::clipboard()->text();
    if (!t.isEmpty() && m_pid > 0)
        pasteInto(this, m_vt, t, [this](const QByteArray &b) { writePty(b); });
    scrollToBottom();
}

void TermView::pasteSelection()
{
    QString t = QApplication::clipboard()->text(QClipboard::Selection);
    if (t.isEmpty() && hasSelection())
        t = selectedText();
    if (!t.isEmpty() && m_pid > 0)
        pasteInto(this, m_vt, t, [this](const QByteArray &b) { writePty(b); });
    scrollToBottom();
}

void TermView::selectAll()
{
    m_selStart = {firstAbs(), 0};
    m_selEnd = {screenAbs() + m_rows - 1, m_cols};
    update();
    emit selectionChanged();
}

void TermView::clearScrollback()
{
    m_dropped += qint64(m_scrollback.size());
    m_scrollback.clear();
    m_scroll = 0;
    clearSelection();
    updateScrollBar();
    update();
}

void TermView::reset(bool hard)
{
    if (hard) {
        vterm_screen_reset(m_screen, 1);
        clearScrollback();
    } else {
        vterm_screen_reset(m_screen, 0);
    }
    m_reverse = false;
    m_mouseMode = VTERM_PROP_MOUSE_NONE;
    m_cursorVisible = true;
    vterm_screen_flush_damage(m_screen);
    update();
}

void TermView::scrollToTop()
{
    m_scroll = int(m_scrollback.size());
    updateScrollBar();
    update();
}

void TermView::scrollToBottom()
{
    m_scroll = 0;
    updateScrollBar();
    update();
}

void TermView::scrollLines(int n)
{
    m_scroll = qBound(0, m_scroll - n, int(m_scrollback.size()));
    updateScrollBar();
    update();
}

void TermView::scrollPages(int n)
{
    scrollLines(n * qMax(1, m_rows - 1));
}

bool TermView::find(const QString &needle, bool backwards, bool caseSensitive)
{
    if (needle.isEmpty())
        return false;
    const Qt::CaseSensitivity cs = caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
    const qint64 first = firstAbs(), last = screenAbs() + m_rows - 1;
    auto from = hasSelection() ? (backwards ? qMin(m_selStart, m_selEnd) : qMax(m_selStart, m_selEnd))
                               : QPair<qint64, int>{backwards ? last + 1 : first, 0};
    auto text = [&](qint64 l) {
        QString s;
        for (const Cell &c : lineAt(l))
            s += c.ch && c.ch < 0x10000 ? QChar(char16_t(c.ch)) : QLatin1Char(' ');
        return s;
    };
    const qint64 count = last - first + 1;
    for (qint64 i = 0; i <= count; ++i) {
        qint64 l = backwards ? from.first - i : from.first + i;
        if (l < first)
            l += count;
        if (l > last)
            l -= count;
        const QString s = text(l);
        int idx;
        if (backwards)
            idx = s.lastIndexOf(needle, i == 0 ? qMax(0, from.second - 1) - (needle.size() - 1) : -1, cs);
        else
            idx = s.indexOf(needle, i == 0 ? from.second : 0, cs);
        if (i == 0 && backwards && from.second == 0)
            idx = -1;
        if (idx >= 0) {
            m_selStart = {l, idx};
            m_selEnd = {l, idx + int(needle.size())};
            if (l < topAbs() || l >= topAbs() + m_rows)
                m_scroll = qBound(0, int(screenAbs() - l + m_rows / 2 - m_rows), int(m_scrollback.size()));
            if (l >= screenAbs())
                m_scroll = 0;
            updateScrollBar();
            update();
            emit selectionChanged();
            return true;
        }
    }
    return false;
}

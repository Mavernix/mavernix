#include "PlayerWindow.h"
#include "AquaFileDialog.h"
#include "Controller.h"
#include "Engine.h"

#include "AquaApp.h"
#include "AquaTheme.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGraphicsOpacityEffect>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QDir>
#include <QScreen>
#include <QSettings>
#include <QStandardPaths>
#include <QVariantAnimation>
#include <QVBoxLayout>
#include <QWindow>

using Aqua::Theme;

namespace {
QList<PlayerWindow *> s_windows;

Controller::Style controllerStyle()
{
    if (Theme::mojave())
        return Controller::Vibrant;
    return Controller::Glossy;
}

void darkTitle(Aqua::TitleBar *bar)
{
    const Controller::Style style = controllerStyle();
    bar->setBackground(
        [style](QPainter &p, const QRectF &r, bool active) {
            if (style == Controller::Glossy) {
                const qreal half = r.top() + 1 + (r.height() - 1) * 0.48;
                QLinearGradient g(0, r.top() + 1, 0, half);
                g.setColorAt(0, QColor(104, 104, 104, active ? 250 : 240));
                g.setColorAt(1, QColor(72, 72, 72, active ? 250 : 240));
                p.fillRect(QRectF(r.left(), r.top() + 1, r.width(), half - r.top() - 1), g);
                p.fillRect(QRectF(r.left(), half, r.width(), r.bottom() + 1 - half), QColor(37, 37, 37, active ? 250 : 240));
                p.fillRect(QRectF(r.left(), r.top(), r.width(), 0.5), QColor(255, 255, 255, 220));
                p.fillRect(QRectF(r.left(), r.top() + 0.5, r.width(), 0.5), QColor(255, 255, 255, 150));
                return;
            }
            p.fillRect(r, QColor(44, 44, 46, active ? 226 : 205));
            p.fillRect(QRectF(r.left(), r.bottom(), r.width(), 1), QColor(0, 0, 0, 150));
        },
        style == Controller::Vibrant ? QColor(218, 218, 218) : QColor(255, 255, 255));
    bar->setBoldTitle(style == Controller::Glossy);
}

QString settingsKey(const QUrl &url)
{
    return QStringLiteral("Resume/") + QString::fromLatin1(QCryptographicHash::hash(url.toString().toUtf8(), QCryptographicHash::Md5).toHex());
}

void addRecent(const QUrl &url)
{
    QSettings s;
    QStringList list = s.value(QStringLiteral("Recent")).toStringList();
    const QString key = url.isLocalFile() ? url.toLocalFile() : url.toString();
    list.removeAll(key);
    list.prepend(key);
    while (list.size() > 10)
        list.removeLast();
    s.setValue(QStringLiteral("Recent"), list);
}

class Area : public QWidget {
public:
    std::function<void()> onResize;
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::black);
    }
    void resizeEvent(QResizeEvent *) override
    {
        if (onResize)
            onResize();
    }
};

class AudioBack : public QWidget {
public:
    using QWidget::QWidget;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        QLinearGradient g(0, 0, 0, height());
        if (controllerStyle() == Controller::Glossy) {
            g.setColorAt(0, QColor(30, 30, 30));
            g.setColorAt(1, QColor(18, 18, 18));
        } else {
            g.setColorAt(0, QColor(40, 40, 40));
            g.setColorAt(1, QColor(30, 30, 30));
        }
        p.fillRect(rect(), g);
    }
};
}

QStringList PlayerWindow::fileFilters()
{
    static const char *exts[] = {"mov", "mp4", "m4v", "mkv", "webm", "avi", "wmv", "asf", "flv", "f4v", "mpg", "mpeg", "m2v", "m2ts", "mts", "ts", "vob",
                                 "ogv", "ogm", "3gp", "3g2", "divx", "xvid", "rm", "rmvb", "dv", "mxf", "nut", "y4m", "hevc", "h264", "264", "265", "ivf", "gif",
                                 "m4a", "mp3", "aac", "flac", "wav", "aif", "aiff", "caf", "ogg", "oga", "opus", "wma", "ac3", "eac3", "dts", "mka", "ape", "alac",
                                 "amr", "au", "mid", "midi", "iso", "m3u", "m3u8", "pls", "cue"};
    QStringList globs;
    for (const char *e : exts)
        globs << QStringLiteral("*.") + QString::fromLatin1(e);
    return {QObject::tr("Movies and Sounds (%1)").arg(globs.join(QLatin1Char(' '))), QObject::tr("All Files (*)")};
}

void PlayerWindow::showOpenPanel(QWidget *parent)
{
    QSettings s;
    const QString dir = s.value(QStringLiteral("OpenDir"), QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)).toString();
    const QStringList files = Aqua::getOpenFileNames(parent, QObject::tr("Open File"), dir, fileFilters().join(QStringLiteral(";;")));
    if (files.isEmpty())
        return;
    s.setValue(QStringLiteral("OpenDir"), QFileInfo(files.first()).absolutePath());
    for (const QString &f : files)
        open(QUrl::fromLocalFile(f));
}

void PlayerWindow::openLocation(QWidget *parent)
{
    QDialog d(parent);
    d.setWindowTitle(QObject::tr("Open Location"));
    auto *lay = new QVBoxLayout(&d);
    lay->addWidget(new QLabel(QObject::tr("Enter a URL to open:")));
    auto *edit = new QLineEdit;
    edit->setMinimumWidth(380);
    const QString clip = QApplication::clipboard()->text().trimmed();
    if (clip.contains(QLatin1String("://")))
        edit->setText(clip);
    else
        edit->setText(QSettings().value(QStringLiteral("LastLocation")).toString());
    edit->selectAll();
    lay->addWidget(edit);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Open);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    lay->addWidget(buttons);
    if (d.exec() != QDialog::Accepted || edit->text().trimmed().isEmpty())
        return;
    const QString text = edit->text().trimmed();
    QSettings().setValue(QStringLiteral("LastLocation"), text);
    open(QUrl::fromUserInput(text));
}

PlayerWindow *PlayerWindow::open(const QUrl &url)
{
    for (PlayerWindow *w : std::as_const(s_windows))
        if (w->url() == url) {
            w->show();
            w->raise();
            w->activateWindow();
            return w;
        }
    auto *w = new PlayerWindow(url);
    if (!w->engine()) {
        w->deleteLater();
        return nullptr;
    }
    addRecent(url);
    return w;
}

QList<PlayerWindow *> PlayerWindow::all()
{
    return s_windows;
}

PlayerWindow *PlayerWindow::active()
{
    for (PlayerWindow *w : std::as_const(s_windows))
        if (w->isActiveWindow())
            return w;
    return s_windows.isEmpty() ? nullptr : s_windows.last();
}

PlayerWindow::PlayerWindow(const QUrl &url)
    : m_url(url)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAcceptDrops(true);
    QString error;
    m_engine = Engine::create(this, &error);
    if (!m_engine) {
        QMessageBox box(QMessageBox::Warning, tr("%1 can’t play movies").arg(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-quicktime"), tr("Media Player"))),
                        tr("%1 can’t play movies").arg(Aqua::Theme::appDisplayName(QStringLiteral("mavernix-quicktime"), tr("Media Player"))), QMessageBox::Ok);
        box.setInformativeText(error + QLatin1Char('\n') + tr("Install libmpv (Debian and Ubuntu: libmpv2; Fedora: mpv-libs; Arch: mpv)."));
        box.exec();
        return;
    }
    s_windows << this;
    buildArea();
    buildMenus();
    publishMenus();
    applyDesign();

    connect(m_engine, &Engine::positionChanged, this, [this](double s) {
        m_ctrl->setPosition(s);
        if (!m_resumeChecked && m_engine->loaded())
            m_resumeChecked = true;
    });
    connect(m_engine, &Engine::durationChanged, m_ctrl, &Controller::setDuration);
    connect(m_engine, &Engine::pausedChanged, this, [this](bool paused) {
        m_ctrl->setPlaying(!paused || m_reverseRate > 0);
        if (paused)
            fadeTo(underMouse() || rect().contains(mapFromGlobal(QCursor::pos())) ? 1 : m_shown);
        else
            m_hideTimer.start();
    });
    connect(m_engine, &Engine::speedChanged, this, [this](double s) { m_ctrl->setSpeed(m_reverseRate > 0 ? -m_reverseRate : s); });
    connect(m_engine, &Engine::volumeChanged, m_ctrl, &Controller::setVolume);
    connect(m_engine, &Engine::titleChanged, this, &PlayerWindow::updateTitle);
    connect(m_engine, &Engine::tracksChanged, this, [this] {
        bool audio = false, video = false;
        for (const Track &t : m_engine->tracks()) {
            audio = audio || t.type == QLatin1String("audio");
            video = video || t.type == QLatin1String("video");
        }
        m_ctrl->setHasAudio(audio || !m_engine->loaded());
        Q_UNUSED(video)
    });
    connect(m_engine, &Engine::videoSizeChanged, this, [this](const QSize &s) {
        if (s.isEmpty())
            return;
        if (m_audioOnly)
            setAudioOnly(false);
        if (!m_sized) {
            m_sized = true;
            fitToVideo(1);
        } else if (!isFullScreen() && !isMaximized()) {
            fitToVideo(m_scale);
        }
    });
    connect(m_engine, &Engine::fileLoaded, this, [this] {
        updateTitle();
        bool video = false;
        for (const Track &t : m_engine->tracks())
            video = video || t.type == QLatin1String("video");
        if (!video)
            setAudioOnly(true);
        const double resume = QSettings().value(settingsKey(m_url)).toDouble();
        if (resume > 5)
            m_engine->seek(resume, false);
        if (QSettings().value(QStringLiteral("AutoPlay"), false).toBool())
            m_engine->setPaused(false);
    });
    connect(m_engine, &Engine::endReached, this, [this] {
        stopScanning();
        m_ctrl->setPlaying(false);
        fadeTo(1);
    });
    connect(m_engine, &Engine::errorOccurred, this, [this](const QString &msg) {
        const QString name = m_url.isLocalFile() ? QFileInfo(m_url.toLocalFile()).fileName() : m_url.toString();
        QMessageBox box(QMessageBox::Warning, Aqua::Theme::appDisplayName(QStringLiteral("mavernix-quicktime"), tr("Media Player")), tr("The document “%1” could not be opened.").arg(name), QMessageBox::Ok,
                        isVisible() ? this : nullptr);
        box.setInformativeText(msg);
        box.exec();
        if (!m_engine->loaded())
            close();
    });
    connect(m_engine, &Engine::surfaceFailed, this, [this] {
        delete m_surface;
        m_surface = m_engine->createSurface(m_area);
        m_surface->installEventFilter(this);
        m_surface->show();
        m_surface->lower();
        layoutArea();
    });

    m_hideTimer.setSingleShot(true);
    m_hideTimer.setInterval(2500);
    connect(&m_hideTimer, &QTimer::timeout, this, [this] {
        if (m_audioOnly || m_ctrl->dragging() || (m_engine->paused() && m_reverseRate <= 0))
            return;
        if (m_ctrl->geometry().contains(m_area->mapFromGlobal(QCursor::pos())))
            return;
        fadeTo(0);
    });
    m_scanTimer.setInterval(100);
    connect(&m_scanTimer, &QTimer::timeout, this, [this] {
        const double to = m_engine->position() - m_reverseRate * 0.1;
        if (to <= 0) {
            m_engine->seek(0, true);
            stopScanning();
            return;
        }
        m_engine->seek(to, m_reverseRate <= 1);
    });
    qApp->installEventFilter(this);

    m_engine->setPaused(true);
    m_engine->setVolume(QSettings().value(QStringLiteral("Volume"), 100).toDouble());
    updateTitle();
    resizeContent(QSize(640, 360));
    show();
    raise();
    activateWindow();
    m_engine->open(url);
}

PlayerWindow::~PlayerWindow()
{
    s_windows.removeAll(this);
    if (m_engine) {
        delete m_surface;
        m_surface = nullptr;
        delete m_engine;
        m_engine = nullptr;
    }
}

void PlayerWindow::buildArea()
{
    auto *area = new Area;
    m_area = area;
    setCentralWidget(area);
    area->setMouseTracking(true);
    area->onResize = [this] { layoutArea(); };
    m_surface = m_engine->createSurface(area);
    m_surface->installEventFilter(this);

    m_placeholder = new AudioBack(area);
    m_placeholder->hide();

    titleBar()->setParent(area);
    auto *fx = new QGraphicsOpacityEffect(titleBar());
    fx->setOpacity(1);
    titleBar()->setGraphicsEffect(fx);
    titleBar()->show();

    m_ctrl = new Controller(area);
    m_ctrl->setStyle(controllerStyle());
    connect(m_ctrl, &Controller::playPause, this, &PlayerWindow::togglePlay);
    connect(m_ctrl, &Controller::rewind, this, &PlayerWindow::rewind);
    connect(m_ctrl, &Controller::fastForward, this, &PlayerWindow::fastForward);
    connect(m_ctrl, &Controller::stepBack, this, [this] {
        stopScanning();
        m_engine->setPaused(false);
        m_engine->setSpeed(qMax(0.1, m_engine->speed() - 0.1));
    });
    connect(m_ctrl, &Controller::stepForward, this, [this] {
        stopScanning();
        m_engine->setPaused(false);
        m_engine->setSpeed(qMin(2.0, m_engine->speed() + 0.1));
    });
    connect(m_ctrl, &Controller::share, this, &PlayerWindow::showShareMenu);
    connect(m_ctrl, &Controller::fullScreen, this, &PlayerWindow::toggleFullScreen);
    connect(m_ctrl, &Controller::muteToggled, this, [this] { m_engine->setMuted(!m_engine->muted()); });
    connect(m_ctrl, &Controller::volumeTo, this, [this](double v) {
        m_engine->setMuted(false);
        m_engine->setVolume(v);
        QSettings().setValue(QStringLiteral("Volume"), v);
    });
    connect(m_ctrl, &Controller::seekTo, this, [this](double s, bool final) {
        stopScanning();
        m_engine->seek(s, final);
    });
    connect(m_ctrl, &Controller::moved, this, [this](const QPoint &tl) {
        const QSizeF a = m_area->size();
        m_ctrlPos = QPointF((tl.x() + m_ctrl->width() / 2.0) / a.width(), (tl.y() + m_ctrl->height() / 2.0) / a.height());
    });
    titleBar()->raise();
    m_ctrl->raise();
}

void PlayerWindow::applyDesign()
{
    darkTitle(titleBar());
    m_ctrl->setStyle(controllerStyle());
    layoutArea();
    update();
}

void PlayerWindow::layoutArea()
{
    if (!m_area)
        return;
    const QRect r = m_area->rect();
    const bool full = isFullScreen();
    titleBar()->setVisible(!full);
    const int th = 22;
    titleBar()->setGeometry(0, 0, r.width(), th);
    if (m_audioOnly) {
        m_surface->hide();
        m_placeholder->setGeometry(r);
        m_placeholder->show();
        m_ctrl->setGeometry(0, th, r.width(), r.height() - th);
        return;
    }
    m_placeholder->hide();
    m_surface->show();
    m_surface->setGeometry(r);
    if (!full && !isMaximized()) {
        QPainterPath path;
        path.addRoundedRect(QRectF(r).adjusted(0, 0, 0, 10), 5, 5);
        m_surface->setMask(QRegion(path.toFillPolygon().toPolygon()));
    } else {
        m_surface->clearMask();
    }
    const QSize cs = m_ctrl->sizeHint();
    const int w = qMin(cs.width(), r.width() - 16);
    QPointF centre = m_ctrlPos;
    if (centre.x() < 0)
        centre = QPointF(0.5, (r.height() - (full ? 60 : 20) - cs.height() / 2.0) / qMax(1, r.height()));
    int x = int(centre.x() * r.width() - w / 2.0);
    int y = int(centre.y() * r.height() - cs.height() / 2.0);
    x = qBound(0, x, qMax(0, r.width() - w));
    y = qBound(full ? 0 : th, y, qMax(0, r.height() - cs.height()));
    m_ctrl->setGeometry(x, y, w, cs.height());
}

void PlayerWindow::setAudioOnly(bool on)
{
    if (m_audioOnly == on)
        return;
    m_audioOnly = on;
    m_ctrl->setAudioOnly(on);
    titleBar()->setButtonsEnabled(true, true, !on);
    fadeTo(1);
    if (on) {
        m_sized = false;
        resizeContent(QSize(m_ctrl->sizeHint().width(), 22 + m_ctrl->sizeHint().height()));
    }
    layoutArea();
}

void PlayerWindow::resizeContent(const QSize &content)
{
    const QMargins m = layout()->contentsMargins();
    const QRect before = geometry();
    const int menus = menuBar()->isVisibleTo(this) ? menuBar()->sizeHint().height() : 0;
    resize(content + QSize(m.left() + m.right(), m.top() + m.bottom() + menus));
    if (!isVisible()) {
        if (QScreen *s = screen()) {
            const QRect a = s->availableGeometry();
            const int n = int(s_windows.indexOf(this)) % 8;
            move(a.center() - rect().center() + QPoint(n * 22, n * 22) - QPoint(0, a.height() / 12));
        }
    } else {
        move(before.center() - rect().center());
    }
}

void PlayerWindow::fitToVideo(double scale)
{
    QSize v = m_engine->videoSize();
    if (v.isEmpty() || m_audioOnly)
        return;
    QScreen *s = screen();
    const QRect avail = s ? s->availableGeometry() : QRect(0, 0, 1280, 800);
    QSize want = (QSizeF(v) * scale).toSize();
    const QSize limit = (QSizeF(avail.size()) * 0.9).toSize();
    if (want.width() > limit.width() || want.height() > limit.height())
        want.scale(limit, Qt::KeepAspectRatio);
    want = want.expandedTo(QSize(qMin(v.width(), 320), qMin(v.height(), 120)));
    m_scale = double(want.width()) / v.width();
    if (isFullScreen())
        return;
    resizeContent(want);
}

void PlayerWindow::poke()
{
    if (!isFullScreen())
        unsetCursor();
    else
        m_area->unsetCursor();
    fadeTo(1);
    m_hideTimer.start();
}

void PlayerWindow::fadeTo(qreal target)
{
    if (m_audioOnly)
        target = 1;
    if (!m_fade) {
        m_fade = new QVariantAnimation(this);
        m_fade->setDuration(260);
        connect(m_fade, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { setShown(v.toReal()); });
    }
    if (qFuzzyCompare(m_shown + 1, target + 1) && m_fade->state() != QAbstractAnimation::Running)
        return;
    if (m_fade->state() == QAbstractAnimation::Running && qFuzzyCompare(m_fade->endValue().toReal() + 1, target + 1))
        return;
    m_fade->stop();
    m_fade->setDuration(target > m_shown ? 160 : 420);
    m_fade->setStartValue(m_shown);
    m_fade->setEndValue(target);
    m_fade->start();
}

void PlayerWindow::setShown(qreal f)
{
    m_shown = f;
    m_ctrl->setFade(f);
    if (auto *fx = qobject_cast<QGraphicsOpacityEffect *>(titleBar()->graphicsEffect()))
        fx->setOpacity(f);
    titleBar()->setVisible(f > 0.01 && !isFullScreen());
    if (f <= 0.01 && isFullScreen())
        m_area->setCursor(Qt::BlankCursor);
}

bool PlayerWindow::eventFilter(QObject *o, QEvent *e)
{
    if (o->isWidgetType() && static_cast<QWidget *>(o)->window() == this) {
        switch (e->type()) {
        case QEvent::MouseMove:
        case QEvent::Enter:
            poke();
            break;
        case QEvent::MouseButtonDblClick:
            if (o == m_surface || o == m_area) {
                toggleFullScreen();
                return true;
            }
            break;
        case QEvent::MouseButtonPress:
            if ((o == m_surface || o == m_area) && static_cast<QMouseEvent *>(e)->button() == Qt::LeftButton && !isFullScreen()) {
                if (QWindow *w = windowHandle())
                    w->startSystemMove();
                return true;
            }
            break;
        default:
            break;
        }
    }
    if (o == this && e->type() == QEvent::Leave && !m_audioOnly)
        QTimer::singleShot(400, this, [this] {
            if (!rect().contains(mapFromGlobal(QCursor::pos())))
                fadeTo(0);
        });
    return Aqua::Window::eventFilter(o, e);
}

void PlayerWindow::changeEvent(QEvent *e)
{
    Aqua::Window::changeEvent(e);
    if (e->type() == QEvent::WindowStateChange) {
        m_ctrl->setFullScreen(isFullScreen());
        if (!isFullScreen())
            m_area->unsetCursor();
        QTimer::singleShot(0, this, &PlayerWindow::layoutArea);
    }
}

void PlayerWindow::toggleFullScreen()
{
    if (m_audioOnly)
        return;
    if (isFullScreen())
        showNormal();
    else
        showFullScreen();
    poke();
}

void PlayerWindow::closeEvent(QCloseEvent *e)
{
    rememberPosition();
    qApp->removeEventFilter(this);
    Aqua::Window::closeEvent(e);
}

void PlayerWindow::rememberPosition()
{
    if (!m_engine || !m_engine->loaded())
        return;
    QSettings s;
    const double pos = m_engine->position(), dur = m_engine->duration();
    if (dur > 60 && pos > 10 && pos < dur - 15)
        s.setValue(settingsKey(m_url), pos);
    else
        s.remove(settingsKey(m_url));
}

void PlayerWindow::dragEnterEvent(QDragEnterEvent *e)
{
    if (e->mimeData()->hasUrls())
        e->acceptProposedAction();
}

void PlayerWindow::dropEvent(QDropEvent *e)
{
    for (const QUrl &u : e->mimeData()->urls()) {
        const QString suffix = QFileInfo(u.path()).suffix().toLower();
        if (u.isLocalFile() && QStringList{QStringLiteral("srt"), QStringLiteral("ass"), QStringLiteral("ssa"), QStringLiteral("vtt"), QStringLiteral("sub"),
                                           QStringLiteral("idx"), QStringLiteral("sup")}
                                   .contains(suffix))
            m_engine->addSubtitle(u.toLocalFile());
        else
            open(u);
    }
}

void PlayerWindow::updateTitle()
{
    QString t;
    if (m_url.isLocalFile())
        t = QFileInfo(m_url.toLocalFile()).fileName();
    if (t.isEmpty() || !m_url.isLocalFile())
        t = m_engine->title().isEmpty() ? m_url.toString() : m_engine->title();
    setTitle(t);
    if (m_url.isLocalFile())
        setProxyIcon(QIcon::fromTheme(m_audioOnly ? QStringLiteral("audio-x-generic") : QStringLiteral("video-x-generic")));
}

void PlayerWindow::togglePlay()
{
    if (m_reverseRate > 0) {
        stopScanning();
        m_engine->setSpeed(1);
        m_engine->setPaused(false);
        return;
    }
    if (!m_engine->paused() && !qFuzzyCompare(m_engine->speed(), 1.0)) {
        m_engine->setSpeed(1);
        return;
    }
    m_engine->setPaused(!m_engine->paused());
}

void PlayerWindow::stopScanning()
{
    if (m_reverseRate <= 0)
        return;
    m_reverseRate = 0;
    m_scanTimer.stop();
    m_ctrl->setSpeed(m_engine->speed());
    m_ctrl->setPlaying(!m_engine->paused());
}

void PlayerWindow::fastForward()
{
    stopScanning();
    static const double steps[] = {2, 5, 10, 30, 60};
    double next = steps[0];
    if (!m_engine->paused())
        for (double s : steps)
        {
            next = s;
            if (s > m_engine->speed() + 0.01)
                break;
        }
    m_engine->setSpeed(next);
    m_engine->setPaused(false);
}

void PlayerWindow::rewind()
{
    static const double steps[] = {1, 2, 5, 10, 30, 60};
    double next = steps[0];
    if (m_reverseRate > 0)
        for (double s : steps)
        {
            next = s;
            if (s > m_reverseRate + 0.01)
                break;
        }
    m_engine->setPaused(true);
    m_engine->setSpeed(1);
    m_reverseRate = next;
    m_scanTimer.start();
    m_ctrl->setSpeed(-next);
    m_ctrl->setPlaying(true);
}

void PlayerWindow::seekBy(double seconds)
{
    stopScanning();
    m_engine->seek(qBound(0.0, m_engine->position() + seconds, qMax(0.0, m_engine->duration() - 0.1)), true);
    poke();
}

void PlayerWindow::copyFrame()
{
    const QImage img = m_engine->snapshot();
    if (!img.isNull())
        QApplication::clipboard()->setImage(img);
}

void PlayerWindow::saveFrame()
{
    const QImage img = m_engine->snapshot();
    if (img.isNull())
        return;
    const QString base = QFileInfo(m_url.path()).completeBaseName();
    const QString t = QString::number(int(m_engine->position()));
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString path = Aqua::getSaveFileName(this, tr("Save Frame"), dir + QLatin1Char('/') + base + QLatin1Char('-') + t + QStringLiteral(".png"),
                                                      tr("PNG Image (*.png);;JPEG Image (*.jpg)"));
    if (!path.isEmpty())
        img.save(path);
}

void PlayerWindow::showShareMenu(const QPoint &global)
{
    QMenu m(this);
    m.addAction(tr("Copy Frame"), this, &PlayerWindow::copyFrame);
    m.addAction(tr("Save Frame…"), this, &PlayerWindow::saveFrame);
    if (m_url.isLocalFile()) {
        m.addSeparator();
        m.addAction(tr("Show in Finder"), this, [this] {
            const QString dir = QFileInfo(m_url.toLocalFile()).absolutePath();
            QProcess::startDetached(QStringLiteral("xdg-open"), {dir});
        });
    }
    m.exec(global);
}

void PlayerWindow::fillTrackMenu(QMenu *menu, const QString &type)
{
    menu->clear();
    auto *group = new QActionGroup(menu);
    bool any = false;
    if (type == QLatin1String("sub")) {
        QAction *off = menu->addAction(tr("Off"));
        off->setCheckable(true);
        group->addAction(off);
        off->setChecked(true);
        connect(off, &QAction::triggered, this, [this] { m_engine->selectTrack(QStringLiteral("sub"), -1); });
        menu->addSeparator();
    }
    for (const Track &t : m_engine->tracks()) {
        if (t.type != type)
            continue;
        any = true;
        QAction *a = menu->addAction(t.label());
        a->setCheckable(true);
        a->setChecked(t.selected);
        group->addAction(a);
        const int id = t.id;
        connect(a, &QAction::triggered, this, [this, type, id] { m_engine->selectTrack(type, id); });
    }
    if (!any && type != QLatin1String("sub"))
        menu->addAction(tr("None"))->setEnabled(false);
    if (type == QLatin1String("sub")) {
        menu->addSeparator();
        QAction *add = menu->addAction(tr("Add Subtitle File…"), this, [this] {
            const QString dir = m_url.isLocalFile() ? QFileInfo(m_url.toLocalFile()).absolutePath() : QDir::homePath();
            const QString f = Aqua::getOpenFileName(this, tr("Add Subtitle File"), dir,
                                                           tr("Subtitles (*.srt *.ass *.ssa *.vtt *.sub *.idx *.sup *.smi *.txt);;All Files (*)"));
            if (!f.isEmpty())
                m_engine->addSubtitle(f);
        });
        add->setEnabled(m_engine->hasRichTracks());
    }
}

void PlayerWindow::buildMenus()
{
    QMenuBar *bar = menuBar();
    Aqua::AppInfo info;
    info.name = Aqua::Theme::appDisplayName(QStringLiteral("mavernix-quicktime"), tr("Media Player"));
    info.version = QStringLiteral(MAVERNIX_APPS_VERSION);
    info.copyright = tr("Mavernix QuickTime Player\nDrawn after QuickTime Player X\nPlaying with %1").arg(Engine::backendName());
    info.icon = QApplication::windowIcon();
    Aqua::addAppMenu(bar, this, info);

    auto act = [this](QMenu *m, const QString &text, const QKeySequence &key, const std::function<void()> &fn) {
        QAction *a = m->addAction(text);
        if (!key.isEmpty())
            a->setShortcut(key);
        connect(a, &QAction::triggered, this, fn);
        addAction(a);
        return a;
    };
    auto seq = [](const char *s) { return QKeySequence(QString::fromLatin1(s)); };

    QMenu *file = bar->addMenu(tr("File"));
    act(file, tr("Open File…"), QKeySequence::Open, [this] { showOpenPanel(this); });
    act(file, tr("Open Location…"), seq("Ctrl+L"), [this] { openLocation(this); });
    QMenu *recent = file->addMenu(tr("Open Recent"));
    connect(recent, &QMenu::aboutToShow, this, [recent] {
        recent->clear();
        const QStringList list = QSettings().value(QStringLiteral("Recent")).toStringList();
        for (const QString &p : list) {
            const bool web = p.contains(QLatin1String("://"));
            const QString name = web ? p : QFileInfo(p).fileName();
            recent->addAction(QIcon::fromTheme(QStringLiteral("video-x-generic")), name, recent, [p, web] { open(web ? QUrl(p) : QUrl::fromLocalFile(p)); });
        }
        recent->addSeparator();
        recent->addAction(tr("Clear Menu"), recent, [] { QSettings().remove(QStringLiteral("Recent")); })->setEnabled(!list.isEmpty());
    });
    file->addSeparator();
    act(file, tr("Close"), QKeySequence::Close, [this] { close(); });
    file->addSeparator();
    act(file, tr("Save Frame…"), seq("Ctrl+Shift+S"), [this] { saveFrame(); });
    if (m_url.isLocalFile())
        act(file, tr("Show in Finder"), seq("Ctrl+Shift+R"), [this] { QProcess::startDetached(QStringLiteral("xdg-open"), {QFileInfo(m_url.toLocalFile()).absolutePath()}); });

    QMenu *edit = bar->addMenu(tr("Edit"));
    edit->addAction(tr("Undo"))->setEnabled(false);
    edit->addAction(tr("Redo"))->setEnabled(false);
    edit->addSeparator();
    edit->addAction(tr("Cut"))->setEnabled(false);
    act(edit, tr("Copy"), QKeySequence::Copy, [this] { copyFrame(); });
    edit->addAction(tr("Paste"))->setEnabled(false);
    edit->addSeparator();
    const bool rich = m_engine->hasRichTracks() || true;
    act(edit, tr("Rotate Left"), seq("Ctrl+Shift+L"), [this] {
        m_rotation = (m_rotation + 270) % 360;
        m_engine->setRotation(m_rotation);
    })->setEnabled(rich);
    act(edit, tr("Rotate Right"), seq("Ctrl+Shift+R"), [this] {
        m_rotation = (m_rotation + 90) % 360;
        m_engine->setRotation(m_rotation);
    });
    act(edit, tr("Flip Horizontal"), seq("Ctrl+Alt+Shift+H"), [this] {
        m_flipH = !m_flipH;
        m_engine->setFlip(m_flipH, m_flipV);
    });
    act(edit, tr("Flip Vertical"), seq("Ctrl+Alt+Shift+V"), [this] {
        m_flipV = !m_flipV;
        m_engine->setFlip(m_flipH, m_flipV);
    });

    QMenu *view = bar->addMenu(tr("View"));
    act(view, tr("Actual Size"), seq("Ctrl+1"), [this] {
        if (isFullScreen())
            showNormal();
        fitToVideo(1);
    });
    act(view, tr("Fit to Screen"), seq("Ctrl+3"), [this] {
        m_fill = false;
        m_engine->setFill(false);
        fitToVideo(10);
    });
    act(view, tr("Fill Screen"), seq("Ctrl+4"), [this] {
        m_fill = !m_fill;
        m_engine->setFill(m_fill);
    });
    view->addSeparator();
    act(view, tr("Increase Size"), seq("Ctrl+="), [this] { fitToVideo(m_scale * 1.25); });
    act(view, tr("Decrease Size"), seq("Ctrl+-"), [this] { fitToVideo(qMax(0.15, m_scale / 1.25)); });
    view->addSeparator();
    act(view, tr("Enter Full Screen"), seq("Ctrl+Meta+F"), [this] { toggleFullScreen(); });
    QAction *exitFull = new QAction(this);
    exitFull->setShortcut(Qt::Key_Escape);
    connect(exitFull, &QAction::triggered, this, [this] {
        if (isFullScreen())
            toggleFullScreen();
    });
    addAction(exitFull);
    QAction *floatTop = act(view, tr("Float on Top"), QKeySequence(), [] {});
    floatTop->setCheckable(true);
    connect(floatTop, &QAction::toggled, this, [this](bool on) {
        setWindowFlag(Qt::WindowStaysOnTopHint, on);
        show();
    });
    view->addSeparator();
    QMenu *subs = view->addMenu(tr("Subtitles"));
    connect(subs, &QMenu::aboutToShow, this, [this, subs] { fillTrackMenu(subs, QStringLiteral("sub")); });
    QMenu *langs = view->addMenu(tr("Languages"));
    connect(langs, &QMenu::aboutToShow, this, [this, langs] { fillTrackMenu(langs, QStringLiteral("audio")); });
    QMenu *videoTracks = view->addMenu(tr("Video Tracks"));
    connect(videoTracks, &QMenu::aboutToShow, this, [this, videoTracks] { fillTrackMenu(videoTracks, QStringLiteral("video")); });
    QMenu *chapters = view->addMenu(tr("Chapters"));
    connect(chapters, &QMenu::aboutToShow, this, [this, chapters] {
        chapters->clear();
        const QList<Chapter> list = m_engine->chapters();
        for (int i = 0; i < list.size(); ++i) {
            const QString t = list[i].title.isEmpty() ? tr("Chapter %1").arg(i + 1) : list[i].title;
            chapters->addAction(t, this, [this, i] { m_engine->setChapter(i); });
        }
        if (list.isEmpty())
            chapters->addAction(tr("None"))->setEnabled(false);
    });
    view->addSeparator();
    QAction *loop = act(view, tr("Loop"), seq("Ctrl+Alt+L"), [] {});
    loop->setCheckable(true);
    connect(loop, &QAction::toggled, this, [this](bool on) { m_engine->setLoop(on); });

    QMenu *play = bar->addMenu(tr("Playback"));
    act(play, tr("Play/Pause"), Qt::Key_Space, [this] { togglePlay(); });
    act(play, tr("Fast Forward"), Qt::Key_L, [this] { fastForward(); });
    act(play, tr("Pause"), Qt::Key_K, [this] {
        stopScanning();
        m_engine->setPaused(true);
    });
    act(play, tr("Rewind"), Qt::Key_J, [this] { rewind(); });
    play->addSeparator();
    act(play, tr("Step Forward One Frame"), Qt::Key_Right, [this] {
        stopScanning();
        m_engine->frameStep(true);
    });
    act(play, tr("Step Backward One Frame"), Qt::Key_Left, [this] {
        stopScanning();
        m_engine->frameStep(false);
    });
    act(play, tr("Skip Ahead 10 Seconds"), seq("Shift+Right"), [this] { seekBy(10); });
    act(play, tr("Skip Back 10 Seconds"), seq("Shift+Left"), [this] { seekBy(-10); });
    act(play, tr("Go to Beginning"), seq("Alt+Left"), [this] {
        stopScanning();
        m_engine->seek(0, true);
    });
    act(play, tr("Go to End"), seq("Alt+Right"), [this] {
        stopScanning();
        m_engine->seek(qMax(0.0, m_engine->duration() - 0.05), true);
    });
    act(play, tr("Go to Time…"), seq("Ctrl+G"), [this] {
        bool ok = false;
        const QString t = QInputDialog::getText(this, tr("Go to Time"), tr("Time (hours:minutes:seconds):"), QLineEdit::Normal, QStringLiteral("0:00"), &ok);
        if (!ok)
            return;
        double s = 0;
        for (const QString &part : t.split(QLatin1Char(':')))
            s = s * 60 + part.trimmed().toDouble();
        m_engine->seek(s, true);
    });
    play->addSeparator();
    QMenu *speed = play->addMenu(tr("Playback Speed"));
    connect(speed, &QMenu::aboutToShow, this, [this, speed] {
        speed->clear();
        auto *g = new QActionGroup(speed);
        for (double s : {0.25, 0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0}) {
            QAction *a = speed->addAction(s == 1.0 ? tr("Normal") : QStringLiteral("%1×").arg(QLocale().toString(s)));
            a->setCheckable(true);
            a->setChecked(qFuzzyCompare(m_engine->speed(), s));
            g->addAction(a);
            connect(a, &QAction::triggered, this, [this, s] {
                stopScanning();
                m_engine->setSpeed(s);
            });
        }
    });
    play->addSeparator();
    act(play, tr("Volume Up"), Qt::Key_Up, [this] {
        m_engine->setMuted(false);
        m_engine->setVolume(qMin(100.0, m_engine->volume() + 10));
    });
    act(play, tr("Volume Down"), Qt::Key_Down, [this] { m_engine->setVolume(qMax(0.0, m_engine->volume() - 10)); });
    act(play, tr("Mute"), seq("Ctrl+Alt+Down"), [this] { m_engine->setMuted(!m_engine->muted()); });
    play->addSeparator();
    QMenu *delays = play->addMenu(tr("Sync"));
    auto delay = std::make_shared<std::pair<double, double>>(0, 0);
    act(delays, tr("Subtitles Earlier"), seq("Ctrl+["), [this, delay] { m_engine->setSubtitleDelay(delay->first -= 0.1); });
    act(delays, tr("Subtitles Later"), seq("Ctrl+]"), [this, delay] { m_engine->setSubtitleDelay(delay->first += 0.1); });
    act(delays, tr("Sound Earlier"), seq("Ctrl+Alt+["), [this, delay] { m_engine->setAudioDelay(delay->second -= 0.05); });
    act(delays, tr("Sound Later"), seq("Ctrl+Alt+]"), [this, delay] { m_engine->setAudioDelay(delay->second += 0.05); });
    delays->addSeparator();
    act(delays, tr("Reset"), QKeySequence(), [this, delay] {
        *delay = {0, 0};
        m_engine->setSubtitleDelay(0);
        m_engine->setAudioDelay(0);
    });
    delays->setEnabled(m_engine->hasRichTracks());
    play->addSeparator();
    QAction *autoPlay = play->addAction(tr("Play Movies When Opened"));
    autoPlay->setCheckable(true);
    autoPlay->setChecked(QSettings().value(QStringLiteral("AutoPlay"), false).toBool());
    connect(autoPlay, &QAction::toggled, this, [](bool on) { QSettings().setValue(QStringLiteral("AutoPlay"), on); });

    QMenu *window = Aqua::addWindowMenu(bar, this);
    QAction *first = window->actions().value(0);
    QAction *inspector = new QAction(tr("Show Movie Inspector"), window);
    inspector->setShortcut(seq("Ctrl+I"));
    connect(inspector, &QAction::triggered, this, [] {
        Inspector *i = Inspector::instance();
        i->refresh();
        i->show();
        i->raise();
    });
    addAction(inspector);
    if (first) {
        window->insertAction(first, inspector);
        window->insertSeparator(first);
    } else {
        window->addAction(inspector);
    }
    Aqua::addHelpMenu(bar, Aqua::Theme::appDisplayName(QStringLiteral("mavernix-quicktime"), tr("Media Player")),
                      tr("<h3>QuickTime Player</h3>"
                         "<p>Opens nearly every movie and sound format: QuickTime, MPEG-4, Matroska, WebM, AVI, Windows Media, Flash video, "
                         "MPEG transport streams, DVD files (VOB), Ogg, and more, with every codec FFmpeg knows (H.264, HEVC, AV1, VP9, ProRes, …). "
                         "Choose File &gt; Open Location to play a stream or a web video.</p>"
                         "<p><b>Keys:</b> Space plays and pauses; J, K and L rewind, pause and fast-forward (press again to go faster); "
                         "the left and right arrows step one frame; Shift-arrows skip ten seconds; Option-arrows go to the beginning or end; "
                         "the up and down arrows change the volume. Double-click the picture for full screen.</p>"
                         "<p>Drag the controller anywhere over the picture. Click the time at the right to show the length instead of the time left. "
                         "Drop a subtitle file onto a movie to add it.</p>"));
}

Inspector *Inspector::instance()
{
    static QPointer<Inspector> s;
    if (!s)
        s = new Inspector;
    return s;
}

Inspector::Inspector()
    : Aqua::Panel(nullptr, true)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Movie Inspector"));
    darkTitle(titleBar());
    m_body = new QWidget;
    m_body->setAutoFillBackground(true);
    QPalette pal = m_body->palette();
    pal.setColor(QPalette::Window, QColor(28, 28, 28));
    pal.setColor(QPalette::WindowText, QColor(236, 236, 236));
    m_body->setPalette(pal);
    setCentralWidget(m_body);
    new QFormLayout(m_body);
    resize(360, 260);
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &Inspector::refresh);
    m_timer.start();
    connect(qApp, &QApplication::focusWindowChanged, this, [this] { refresh(); });
}

void Inspector::refresh()
{
    auto *form = static_cast<QFormLayout *>(m_body->layout());
    while (form->rowCount())
        form->removeRow(0);
    form->setContentsMargins(16, 14, 16, 16);
    form->setHorizontalSpacing(10);
    form->setVerticalSpacing(5);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);
    PlayerWindow *w = PlayerWindow::active();
    auto row = [&](const QString &key, const QString &value) {
        auto *k = new QLabel(key);
        k->setFont(Theme::font(11, true));
        k->setStyleSheet(QStringLiteral("color: #a8a8a8"));
        auto *v = new QLabel(value);
        v->setFont(Theme::font(11));
        v->setWordWrap(true);
        v->setTextInteractionFlags(Qt::TextSelectableByMouse);
        v->setStyleSheet(QStringLiteral("color: #ececec"));
        form->addRow(k, v);
    };
    if (!w || !w->engine()) {
        auto *none = new QLabel(tr("No movie is open."));
        none->setStyleSheet(QStringLiteral("color: #a8a8a8"));
        form->addRow(none);
        return;
    }
    Engine *e = w->engine();
    const MediaInfo i = e->info();
    auto *head = new QLabel(w->windowTitle());
    head->setFont(Theme::font(13, true));
    head->setStyleSheet(QStringLiteral("color: #ffffff"));
    form->addRow(head);
    const QLocale l;
    row(tr("Source:"), i.source);
    row(tr("Format:"), i.format.isEmpty() ? tr("Unknown") : i.format);
    if (e->hasVideo() && i.fps > 0)
        row(tr("FPS:"), l.toString(i.fps, 'f', 2));
    if (i.dataSize > 0)
        row(tr("Data Size:"), l.formattedDataSize(i.dataSize, 2, QLocale::DataSizeTraditionalFormat));
    if (i.dataRate > 0)
        row(tr("Data Rate:"), i.dataRate >= 1e6 ? tr("%1 Mbit/s").arg(l.toString(i.dataRate / 1e6, 'f', 2))
                                                : tr("%1 kbit/s").arg(l.toString(i.dataRate / 1e3, 'f', 0)));
    if (e->hasVideo()) {
        row(tr("Current Size:"), QStringLiteral("%1 × %2").arg(w->centralWidget()->width()).arg(w->centralWidget()->height()));
        if (!i.normalSize.isEmpty())
            row(tr("Normal Size:"), QStringLiteral("%1 × %2").arg(i.normalSize.width()).arg(i.normalSize.height()));
    }
    const qint64 d = qint64(e->duration());
    row(tr("Duration:"), QStringLiteral("%1:%2:%3").arg(d / 3600).arg(d / 60 % 60, 2, 10, QLatin1Char('0')).arg(d % 60, 2, 10, QLatin1Char('0')));
}

#include "Cider.h"
#include "ITunes.h"
#include "Library.h"
#include "Mpris.h"

#include "AquaApp.h"
#include "AquaTheme.h"
#include "AquaStyle.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QFileInfo>
#include <QPainter>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>

#include <cstdio>
#include <dlfcn.h>

static QStringList missingGStreamer()
{
    void *lib = dlopen("libgstreamer-1.0.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!lib)
        return {};
    using Init = int (*)(int *, char ***, void **);
    using Find = void *(*)(const char *);
    using Unref = void (*)(void *);
    auto init = reinterpret_cast<Init>(dlsym(lib, "gst_init_check"));
    auto find = reinterpret_cast<Find>(dlsym(lib, "gst_element_factory_find"));
    auto unref = reinterpret_cast<Unref>(dlsym(lib, "gst_object_unref"));
    if (!init || !find || !init(nullptr, nullptr, nullptr))
        return {};
    QStringList missing;
    for (const char *e : {"playbin", "audioconvert", "audioresample", "volume", "autoaudiosink"}) {
        void *f = find(e);
        if (!f)
            missing << QString::fromLatin1(e);
        else if (unref)
            unref(f);
    }
    return missing;
}

static QIcon drawnIcon()
{
    QPixmap pm(128, 128);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    QRadialGradient g(QPointF(64, 50), 70);
    g.setColorAt(0, QColor(120, 200, 255));
    g.setColorAt(1, QColor(20, 90, 200));
    p.setPen(QPen(QColor(10, 50, 130), 2));
    p.setBrush(g);
    p.drawEllipse(QRectF(6, 6, 116, 116));
    p.setPen(QPen(QColor(230, 240, 255), 5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QRectF(14, 14, 100, 100));
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::white);
    p.drawEllipse(QRectF(36, 78, 22, 17));
    p.drawEllipse(QRectF(70, 70, 22, 17));
    p.drawRect(QRectF(52, 36, 6, 50));
    p.drawRect(QRectF(86, 28, 6, 50));
    QPolygonF beam;
    beam << QPointF(52, 36) << QPointF(92, 28) << QPointF(92, 40) << QPointF(52, 48);
    p.drawPolygon(beam);
    p.end();
    return QIcon(pm);
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("iTunes"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-itunes"));
    const QString displayName = Aqua::Theme::appDisplayName(QStringLiteral("mavernix-itunes"), QStringLiteral("Music"));
    QApplication::setApplicationDisplayName(displayName);

    bool cider = false;
    QStringList files;
    for (const QString &a : QApplication::arguments().mid(1)) {
        if (a == QLatin1String("--take-over-cider")) {
            std::printf("%s\n", qPrintable(Cider::takeOver()));
            return 0;
        }
        if (a == QLatin1String("--restore-cider")) {
            std::printf("%s\n", qPrintable(Cider::restore()));
            return 0;
        }
        if (a == QLatin1String("--cider"))
            cider = true;
        else if (!a.startsWith(QLatin1Char('-')) && !a.contains(QLatin1String("://")))
            files << QFileInfo(a).absoluteFilePath();
    }
    Aqua::Theme::setSnowLeopardInMountainLion(true);
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-itunes")}, drawnIcon()));

    QStringList forward = files;
    if (cider)
        forward << QStringLiteral("--cider");
    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("itunes"), forward))
        return 0;
    if (cider)
        Cider::setEnabled(true);

    if (const QStringList missing = missingGStreamer(); !missing.isEmpty()) {
        Aqua::alert(nullptr, QObject::tr("%1 can’t play music on this computer yet.").arg(displayName),
                    QObject::tr("GStreamer’s playback plug-ins are missing (%1). Install gstreamer1.0-plugins-base and "
                                "gstreamer1.0-plugins-good (or your system’s GStreamer “base” and “good” plug-ins), then open "
                                "%2 again.")
                        .arg(missing.join(QStringLiteral(", ")), displayName),
                    {QObject::tr("Quit")});
        return 1;
    }
    ITunesWindow *w = ITunesWindow::instance();
#ifdef HAVE_DBUS
    auto *mpris = new MprisService(&app);
    QObject::connect(mpris, &MprisService::raiseRequested, w, [w] {
        w->show();
        w->raise();
        w->activateWindow();
    });
#endif
    auto open = [w](const QStringList &list) {
        w->show();
        w->raise();
        w->activateWindow();
        QStringList paths;
        for (const QString &a : list) {
            if (a == QLatin1String("--cider")) {
                Cider::setEnabled(true);
                Cider::instance().start();
            } else {
                paths << a;
            }
        }
        w->addFiles(paths, true);
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(files);
    if (Cider::enabled())
        Cider::instance().start();
    QSettings s;
    if (s.value(QStringLiteral("ScanAtLaunch"), true).toBool() && qEnvironmentVariableIsEmpty("MAVERNIX_NO_SCAN")) {
        const QString music = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
        if (QFileInfo(music).isDir() && music != QStandardPaths::writableLocation(QStandardPaths::HomeLocation))
            QTimer::singleShot(400, [music] { Library::instance().add({music}); });
    }
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &sh : show)
        QTimer::singleShot(300, [sh] { QMetaObject::invokeMethod(ITunesWindow::instance(), "devShow", Q_ARG(QString, sh)); });
    return app.exec();
}

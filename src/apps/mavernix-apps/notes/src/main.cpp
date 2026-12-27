#include "NotesApp.h"
#include "Store.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaTheme.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QProcess>
#include <QTextDocument>
#include <QTimer>

static QPixmap drawnIconAt(int s)
{
    QPixmap pm(s, s);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal k = s / 128.0;
    const QRectF pad(17 * k, 12 * k, 94 * k, 106 * k);
    const qreal rad = 5 * k;
    p.setPen(Qt::NoPen);
    for (int i = 3; i >= 1; --i) {
        p.setBrush(QColor(0, 0, 0, 22));
        p.drawRoundedRect(pad.translated(0, (i + 1) * k).adjusted(-0.5 * k, 0, 0.5 * k, 0.5 * k), rad, rad);
    }
    for (int i = 2; i >= 1; --i) {
        p.setBrush(i == 2 ? QColor(226, 208, 120) : QColor(240, 226, 150));
        p.drawRoundedRect(pad.translated(0, i * 1.6 * k), rad, rad);
    }
    QLinearGradient paper(pad.topLeft(), pad.bottomLeft());
    paper.setColorAt(0, QColor(255, 248, 178));
    paper.setColorAt(1, QColor(252, 234, 132));
    p.setBrush(paper);
    p.drawRoundedRect(pad, rad, rad);
    p.save();
    p.setClipRect(pad.adjusted(0, 26 * k, 0, -3 * k));
    p.setPen(QPen(QColor(150, 175, 205, 150), qMax<qreal>(0.8, 1.0 * k)));
    for (qreal y = pad.top() + 36 * k; y < pad.bottom() - 4 * k; y += 10 * k)
        p.drawLine(QPointF(pad.left() + 4 * k, y), QPointF(pad.right() - 4 * k, y));
    p.setPen(QPen(QColor(222, 120, 110, 170), qMax<qreal>(0.8, 1.0 * k)));
    p.drawLine(QPointF(pad.left() + 16 * k, pad.top()), QPointF(pad.left() + 16 * k, pad.bottom()));
    p.drawLine(QPointF(pad.left() + 18.5 * k, pad.top()), QPointF(pad.left() + 18.5 * k, pad.bottom()));
    p.restore();
    const QRectF top(pad.left() - 1 * k, pad.top() - 2 * k, pad.width() + 2 * k, 24 * k);
    QLinearGradient leather(top.topLeft(), top.bottomLeft());
    leather.setColorAt(0, QColor(214, 170, 92));
    leather.setColorAt(0.5, QColor(186, 136, 60));
    leather.setColorAt(1, QColor(150, 104, 40));
    p.setBrush(leather);
    p.setPen(QPen(QColor(110, 74, 26), qMax<qreal>(0.6, 0.8 * k)));
    p.drawRoundedRect(top, rad + k, rad + k);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 60));
    p.drawRoundedRect(QRectF(top.left() + 2 * k, top.top() + 1.5 * k, top.width() - 4 * k, 6 * k), 3 * k, 3 * k);
    if (s >= 32) {
        QPen stitch(QColor(250, 226, 170, 210), qMax<qreal>(0.7, 1.1 * k), Qt::CustomDashLine, Qt::FlatCap);
        stitch.setDashPattern({3, 2.2});
        p.setPen(stitch);
        p.drawLine(QPointF(top.left() + 5 * k, top.bottom() - 4.5 * k), QPointF(top.right() - 5 * k, top.bottom() - 4.5 * k));
    }
    p.setPen(Qt::NoPen);
    QLinearGradient tear(0, top.bottom(), 0, top.bottom() + 4 * k);
    tear.setColorAt(0, QColor(120, 90, 20, 90));
    tear.setColorAt(1, QColor(120, 90, 20, 0));
    p.fillRect(QRectF(pad.left(), top.bottom(), pad.width(), 4 * k), tear);
    p.end();
    return pm;
}

static QIcon drawnIcon()
{
    QIcon icon;
    for (int s : {16, 24, 32, 48, 64, 128, 256, 512})
        icon.addPixmap(drawnIconAt(s));
    return icon;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Notes"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-notes"));

    QStringList args = QApplication::arguments().mid(1);
    if (args.contains(QLatin1String("--icon"))) {
        const int i = int(args.indexOf(QLatin1String("--icon")));
        const QString out = args.value(i + 1);
        const int size = args.value(i + 2, QStringLiteral("256")).toInt();
        return drawnIconAt(size).save(out) ? 0 : 1;
    }
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-notes")}, drawnIcon()));

    QStringList forward;
    for (int i = 0; i < args.size(); ++i) {
        if (args[i] == QLatin1String("--select") && i + 1 < args.size())
            forward << QStringLiteral("--select") << args[++i];
        else if (args[i] == QLatin1String("--new"))
            forward << args[i];
        else if (!args[i].startsWith(QLatin1Char('-')))
            forward << QFileInfo(args[i]).absoluteFilePath();
    }
    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("notes"), forward))
        return 0;
    auto open = [](const QStringList &list) {
        NotesWindow *w = NotesWindow::instance();
        w->show();
        w->raise();
        w->activateWindow();
        for (int i = 0; i < list.size(); ++i) {
            if (list[i] == QLatin1String("--select") && i + 1 < list.size()) {
                w->selectNote(list[++i]);
            } else if (list[i] == QLatin1String("--new")) {
                w->newNote();
            } else {
                QFile f(list[i]);
                if (!f.open(QIODevice::ReadOnly))
                    continue;
                const QByteArray data = f.readAll();
                QTextDocument doc;
                if (list[i].endsWith(QLatin1String(".html"), Qt::CaseInsensitive) || list[i].endsWith(QLatin1String(".htm")))
                    doc.setHtml(QString::fromUtf8(data));
                else
                    doc.setPlainText(QString::fromUtf8(data));
                w->selectNote(Store::instance().createNote(Store::instance().defaultFolder(), doc.toHtml(), doc.toPlainText()));
            }
        }
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(forward);
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    int delay = 200;
    for (const QString &s : show)
        QTimer::singleShot(delay += 150, [s] { QMetaObject::invokeMethod(NotesWindow::instance(), "devShow", Q_ARG(QString, s)); });
    return app.exec();
}

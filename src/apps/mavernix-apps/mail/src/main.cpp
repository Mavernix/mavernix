#include "Notes.h"
#include "Compose.h"
#include "Paper.h"
#include "Store.h"

#include "AquaApp.h"
#include "AquaStyle.h"
#include "AquaWidgets.h"

#include <QApplication>
#include <QFileInfo>
#include <QSettings>
#include <QTextCursor>
#include <QTextDocument>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

static void welcome()
{
    QSettings s;
    if (s.value(QStringLiteral("Welcomed")).toBool())
        return;
    s.setValue(QStringLiteral("Welcomed"), true);
    if (!Store::instance().notes().isEmpty())
        return;
    const QString box = QString(Store::Box) + QLatin1Char(' ');
    const QString text = QObject::tr("Welcome to Notes\n"
                                     "Write anything here: it's saved as you type.\n"
                                     "\n"
                                     "%1Click To Do to make a line a to-do\n"
                                     "%1Click a box to tick it off\n"
                                     "%1Drag pictures and files onto a note\n")
                             .arg(box);
    QTextDocument doc;
    QFont font(Paper::handFamily());
    font.setPixelSize(16);
    doc.setDefaultFont(font);
    doc.setPlainText(text);
    Store::instance().createNote(Store::instance().defaultFolder(), doc.toHtml(), doc.toPlainText());
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Mail"));
    QApplication::setOrganizationName(QStringLiteral("Mavernix"));
    QApplication::setApplicationVersion(QStringLiteral(MAVERNIX_APPS_VERSION));
    QApplication::setDesktopFileName(QStringLiteral("mavernix-mail"));
    Aqua::install();
    QApplication::setWindowIcon(Aqua::appIcon({QStringLiteral("mavernix-mail")}, NotesUi::icon(QStringLiteral("getmail"))));

    QStringList files;
    for (const QString &a : QApplication::arguments().mid(1))
        if (a.startsWith(QLatin1String("mailto:"), Qt::CaseInsensitive) || a == QLatin1String("--notes"))
            files << a;
        else if (!a.startsWith(QLatin1Char('-')))
            files << QFileInfo(a).absoluteFilePath();
    Aqua::SingleInstance single;
    if (!single.claim(QStringLiteral("mail"), files))
        return 0;
    welcome();
    auto open = [](const QStringList &list) {
        MailWindow *w = MailWindow::instance();
        w->show();
        w->raise();
        w->activateWindow();
        QStringList files;
        for (const QString &a : list) {
            if (a == QLatin1String("--notes")) {
                w->devShow(QStringLiteral("source:all"));
            } else if (a.startsWith(QLatin1String("mailto:"), Qt::CaseInsensitive)) {
                const QUrl url(a);
                const QUrlQuery q(url);
                ComposeWindow::Draft d;
                d.to = QUrl::fromPercentEncoding(url.path().toUtf8());
                d.subject = q.queryItemValue(QStringLiteral("subject"), QUrl::FullyDecoded);
                d.body = q.queryItemValue(QStringLiteral("body"), QUrl::FullyDecoded);
                d.cc = q.queryItemValue(QStringLiteral("cc"), QUrl::FullyDecoded);
                ComposeWindow::open(d);
            } else {
                files << a;
            }
        }
        w->importFiles(files);
    };
    QObject::connect(&single, &Aqua::SingleInstance::received, &app, open);
    open(files);
    const QStringList show = qEnvironmentVariable("MAVERNIX_SHOW").split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &s : show)
        QTimer::singleShot(qEnvironmentVariableIntValue("MAVERNIX_SHOW_DELAY") + 50, [s] { QMetaObject::invokeMethod(MailWindow::instance(), "devShow", Q_ARG(QString, s)); });
    return app.exec();
}

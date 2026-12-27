#include "Icon.h"

#include "AquaTheme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontInfo>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

#include <utime.h>

static QString boldFamily()
{
    static QString f;
    if (f.isEmpty()) {
        const QStringList want{QStringLiteral("Helvetica Neue"), QStringLiteral("Helvetica"), QStringLiteral("Nimbus Sans"),
                               QStringLiteral("Liberation Sans"), QStringLiteral("Arimo"), QStringLiteral("DejaVu Sans")};
        const QStringList have = QFontDatabase::families();
        for (const QString &w : want)
            if (have.contains(w)) {
                f = w;
                break;
            }
        if (f.isEmpty())
            f = QStringLiteral("Sans Serif");
    }
    return f;
}

static QImage drawFallback(const QDate &date, int size);

static QString helvetica(bool bold)
{
    static QString regular, heavy;
    QString &f = bold ? heavy : regular;
    if (f.isEmpty()) {
        const QStringList want{QStringLiteral("Helvetica Neue"), QStringLiteral("Helvetica"), QStringLiteral("Nimbus Sans"),
                               QStringLiteral("Nimbus Sans L"), QStringLiteral("TeX Gyre Heros"), QStringLiteral("Arimo"),
                               QStringLiteral("Liberation Sans"), QStringLiteral("FreeSans")};
        for (const QString &w : want) {
            if (!QFontInfo(QFont(w)).family().startsWith(w))
                continue;
            // Legacy suitcase fonts (e.g. Helvetica.dfont) match by family name
            // but produce empty outlines in QPainterPath::addText.
            QFont probeFont(w);
            probeFont.setBold(bold);
            probeFont.setPixelSize(48);
            QPainterPath probe;
            probe.addText(0, 0, probeFont, QStringLiteral("DEC16"));
            if (!probe.boundingRect().isEmpty()) {
                f = w;
                break;
            }
        }
        if (f.isEmpty())
            f = boldFamily();
    }
    return f;
}

static QFont capFont(bool bold, qreal cap)
{
    QFont f(helvetica(bold));
    f.setBold(bold);
    f.setPixelSize(100);
    const qreal ratio = QFontMetricsF(f).capHeight() / 100.0;
    f.setPixelSize(qMax(4, qRound(cap / (ratio > 0.3 ? ratio : 0.72))));
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

static void drawMiniMonth(QPainter &p, const QDate &first, qreal left, qreal top)
{
    const int firstDowCheck = QLocale().firstDayOfWeek();
    const int lead = (first.dayOfWeek() - firstDowCheck + 7) % 7;
    const int rows = (lead + first.daysInMonth() + 6) / 7;
    const qreal dx = 10.75, dy = rows > 5 ? 9.6 : 11.6;
    QFont f = capFont(true, 4.4);
    p.setFont(f);
    p.setPen(QColor(255, 255, 255, 225));
    const int firstDow = QLocale().firstDayOfWeek();
    int col = (first.dayOfWeek() - firstDow + 7) % 7;
    int row = 0;
    for (int d = 1; d <= first.daysInMonth(); ++d) {
        const QRectF cell(left + col * dx - 6, top + row * dy - 6, 12, 12);
        p.drawText(cell, Qt::AlignCenter, QString::number(d));
        if (++col == 7) {
            col = 0;
            ++row;
        }
    }
}

static bool mojaveIcon();

static QImage loadBlankIcon()
{
    const QString themesRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/mavernix/themes");
    // Never cross-mix Mojave and Sea Lion blank calendar artwork: their text
    // angles, red header heights, and mini-month layouts are incompatible.
    const QStringList order = mojaveIcon()
        ? QStringList{QStringLiteral("mojave"), QStringLiteral("mojave-dark")}
        : QStringList{QStringLiteral("sea-lion"), QStringLiteral("sea-lion-dark")};
    for (const QString& theme : order) {
        const QDir iconsDir(themesRoot + QLatin1Char('/') + theme + QStringLiteral("/share/icons"));
        for (const QString& sub : iconsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const QString& sz : {QStringLiteral("512x512"), QStringLiteral("256x256"), QStringLiteral("128x128")}) {
                const QString p = iconsDir.filePath(sub + QLatin1Char('/') + sz + QStringLiteral("/apps/mavernix-ical-blank.png"));
                if (QFileInfo::exists(p)) {
                    QImage img(p);
                    if (!img.isNull())
                        return img.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                }
            }
        }
    }
    return {};
}

static QImage drawLeopard(const QDate &date)
{
    QImage img = loadBlankIcon();
    if (img.isNull())
        return img;
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.translate(256, 256);
    p.rotate(-10.0999);
    p.translate(-256, -256);

    const QString month = QLocale(QLocale::English).monthName(date.month(), QLocale::ShortFormat).left(3).toUpper();
    QFont mf = capFont(false, 44);
    p.setFont(mf);
    QFontMetricsF mfm(mf);
    const qreal natural = mfm.horizontalAdvance(month);
    p.save();
    p.translate(95, 170);
    const qreal sx = qBound(0.85, 106.0 / qMax(1.0, natural - mfm.rightBearing(month.back())), 1.12);
    p.scale(sx, 1);
    p.setPen(Qt::white);
    p.drawText(QPointF(-mfm.leftBearing(month.front()), 0), month);
    p.restore();

    drawMiniMonth(p, QDate(date.year(), date.month(), 1), 244, 125);
    const QDate next = QDate(date.year(), date.month(), 1).addMonths(1);
    drawMiniMonth(p, next, 336, 125);

    const QString day = QString::number(date.day());
    QFont df = capFont(true, 146);
    QFontMetricsF dfm(df);
    const QRectF ink = dfm.tightBoundingRect(day);
    const qreal maxW = day.size() == 1 ? 120 : 214;
    const qreal dsx = ink.width() > maxW ? maxW / ink.width() : 1.0;
    p.save();
    p.translate(258, 357);
    p.scale(dsx, 1);
    QPainterPath path;
    path.addText(QPointF(-ink.left() - ink.width() / 2, 0), df, day);
    QLinearGradient ink2(0, -146, 0, 0);
    ink2.setColorAt(0, QColor(84, 84, 84));
    ink2.setColorAt(0.5, QColor(64, 64, 64));
    ink2.setColorAt(1, QColor(52, 52, 52));
    p.setPen(Qt::NoPen);
    p.setBrush(ink2);
    p.drawPath(path);
    p.restore();
    p.end();
    return img;
}

static bool mojaveIcon()
{
    return Aqua::Theme::designFromFile(QStringLiteral("ical")) == Aqua::Design::Mojave
        || qgetenv("MAVERNIX_DESIGN").toLower().startsWith("mojave");
}

static void drawCentered(QPainter &p, const QString &text, const QFont &font, const QPointF &centre, qreal angle,
                         qreal maxWidth, const QColor &color)
{
    QFontMetricsF fm(font);
    const QRectF ink = fm.tightBoundingRect(text);
    const qreal sx = ink.width() > maxWidth ? maxWidth / ink.width() : 1.0;
    p.save();
    p.translate(centre);
    p.rotate(angle);
    p.scale(sx, 1);
    QPainterPath path;
    path.addText(QPointF(-ink.left() - ink.width() / 2, -ink.top() - ink.height() / 2), font, text);
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawPath(path);
    p.restore();
}

static QImage drawMojave(const QDate &date)
{
    QImage img = loadBlankIcon();
    if (img.isNull())
        return img;
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const qreal angle = -8.95;
    const QString month = QLocale(QLocale::English).monthName(date.month(), QLocale::ShortFormat).left(3).toUpper();
    QFont mf = capFont(false, 46);
    mf.setLetterSpacing(QFont::PercentageSpacing, 104);
    drawCentered(p, month, mf, QPointF(222, 110), angle, 230, QColor(255, 255, 255));
    drawCentered(p, QString::number(date.day()), capFont(false, 150), QPointF(249, 270), angle, 260, QColor(46, 46, 46));
    p.end();
    return img;
}

bool DateIcon::mojaveStyle()
{
    return mojaveIcon();
}

static QImage loadFallbackThemeIcon()
{
    const QString themesRoot = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
        + QStringLiteral("/mavernix/themes");
    const QStringList order = mojaveIcon()
        ? QStringList{QStringLiteral("mojave"), QStringLiteral("mojave-dark")}
        : QStringList{QStringLiteral("sea-lion"), QStringLiteral("sea-lion-dark")};
    for (const QString& theme : order) {
        const QDir iconsDir(themesRoot + QLatin1Char('/') + theme + QStringLiteral("/share/icons"));
        for (const QString& sub : iconsDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            for (const QString& sz : {QStringLiteral("512x512"), QStringLiteral("256x256"), QStringLiteral("128x128")}) {
                const QString p = iconsDir.filePath(sub + QLatin1Char('/') + sz + QStringLiteral("/apps/mavernix-ical.png"));
                if (QFileInfo::exists(p)) {
                    QImage img(p);
                    if (!img.isNull())
                        return img.scaled(512, 512, Qt::KeepAspectRatio, Qt::SmoothTransformation);
                }
            }
        }
    }
    return {};
}

QImage DateIcon::draw(const QDate &date, int size)
{
    static QDate cachedDate;
    static bool cachedMojave = false;
    static QImage cached;
    const bool mojave = mojaveIcon();
    if (cachedDate != date || cachedMojave != mojave || cached.isNull()) {
        cached = mojave ? drawMojave(date) : drawLeopard(date);
        if (cached.isNull())
            cached = loadFallbackThemeIcon();
        cachedDate = date;
        cachedMojave = mojave;
    }
    if (!cached.isNull())
        return cached.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return drawFallback(date, size);
}

static QImage drawFallback(const QDate &date, int size)
{
    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const qreal s = size;
    const QRectF page(s * 0.11, s * 0.09, s * 0.78, s * 0.80);
    const qreal radius = s * 0.055;

    for (int i = 6; i >= 1; --i) {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 0, 0, 10));
        p.drawRoundedRect(page.translated(0, s * 0.012 * i * 0.5).adjusted(-s * 0.006 * i, 0, s * 0.006 * i, s * 0.006 * i), radius, radius);
    }
    for (int i = 2; i >= 1; --i) {
        const QRectF under = page.adjusted(s * 0.008 * i, s * 0.012 * i, -s * 0.008 * i, s * 0.012 * i);
        p.setPen(QPen(QColor(150, 150, 150), qMax(1.0, s / 256)));
        p.setBrush(QColor(236 - i * 10, 236 - i * 10, 236 - i * 10));
        p.drawRoundedRect(under, radius, radius);
    }
    QPainterPath shape;
    shape.addRoundedRect(page, radius, radius);
    QLinearGradient white(page.topLeft(), page.bottomLeft());
    white.setColorAt(0, QColor(255, 255, 255));
    white.setColorAt(0.7, QColor(246, 246, 246));
    white.setColorAt(1, QColor(226, 226, 226));
    p.setPen(QPen(QColor(120, 120, 120), qMax(1.0, s / 200)));
    p.setBrush(white);
    p.drawPath(shape);

    const QRectF band(page.left(), page.top(), page.width(), page.height() * 0.27);
    p.save();
    p.setClipPath(shape);
    QLinearGradient red(band.topLeft(), band.bottomLeft());
    red.setColorAt(0, QColor(246, 98, 86));
    red.setColorAt(0.5, QColor(222, 46, 36));
    red.setColorAt(1, QColor(186, 22, 16));
    p.fillRect(band, red);
    QLinearGradient gloss(band.topLeft(), QPointF(band.left(), band.center().y()));
    gloss.setColorAt(0, QColor(255, 255, 255, 90));
    gloss.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillRect(QRectF(band.left(), band.top(), band.width(), band.height() / 2), gloss);
    p.fillRect(QRectF(band.left(), band.bottom() - qMax(1.0, s / 128), band.width(), qMax(1.0, s / 128)), QColor(120, 10, 8));
    p.restore();

    const QString month = QLocale().monthName(date.month(), QLocale::ShortFormat).remove(QLatin1Char('.')).toUpper();
    QFont mf(boldFamily());
    mf.setBold(true);
    mf.setPixelSize(qMax(5, int(band.height() * 0.62)));
    mf.setLetterSpacing(QFont::PercentageSpacing, 104);
    p.setFont(mf);
    p.setPen(QColor(110, 10, 6, 160));
    p.drawText(band.translated(0, -qMax(1.0, s / 128)), Qt::AlignCenter, month);
    p.setPen(Qt::white);
    p.drawText(band, Qt::AlignCenter, month);

    const QRectF body(page.left(), band.bottom(), page.width(), page.bottom() - band.bottom());
    QFont df(boldFamily());
    df.setBold(true);
    df.setPixelSize(qMax(6, int(body.height() * 0.78)));
    df.setLetterSpacing(QFont::PercentageSpacing, 94);
    const QString day = QString::number(date.day());
    while (QFontMetricsF(df).horizontalAdvance(day) > body.width() * 0.86 && df.pixelSize() > 6)
        df.setPixelSize(df.pixelSize() - 1);
    p.setFont(df);
    p.setPen(QColor(255, 255, 255, 200));
    p.drawText(body.translated(0, qMax(1.0, s / 200)), Qt::AlignCenter, day);
    p.setPen(QColor(34, 34, 34));
    p.drawText(body, Qt::AlignCenter, day);
    return img;
}

QIcon DateIcon::icon(const QDate &date)
{
    QIcon i;
    for (int s : {16, 22, 32, 48, 64, 128, 256})
        i.addPixmap(QPixmap::fromImage(draw(date, s)));
    return i;
}

static void touch(const QString &path)
{
    ::utime(QFile::encodeName(path).constData(), nullptr);
}

bool DateIcon::updateLauncher(QString *iconPath)
{
    const QDate today = QDate::currentDate();
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString dir = data + QStringLiteral("/Mavernix/iCal/icons");
    QDir().mkpath(dir);
    const QString stem = (mojaveIcon() ? QStringLiteral("ical-mojave-") : QStringLiteral("ical-leopard-")) + today.toString(Qt::ISODate);
    const QString png = dir + QLatin1Char('/') + stem + QStringLiteral(".png");
    if (iconPath)
        *iconPath = png;
    const QString name = (mojaveIcon() ? QStringLiteral("mavernix-ical-mojave-") : QStringLiteral("mavernix-ical-")) + today.toString(Qt::ISODate);
    QStringList themeDirs;
    {
        QFile list(data + QStringLiteral("/Mavernix/icon-theme-dirs"));
        if (list.open(QIODevice::ReadOnly))
            for (const QString &l : QString::fromUtf8(list.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                if (QFileInfo(l).isDir())
                    themeDirs << l;
    }
    const QString stamp = dir + QStringLiteral("/done");
    const bool hasBlank = !loadBlankIcon().isNull();
    const QString done = stem + QLatin1Char('\n') + name + QLatin1Char('\n')
        + (hasBlank ? QStringLiteral("blank-v3") : QStringLiteral("theme-v3")) + QLatin1Char('\n')
        + themeDirs.join(QLatin1Char('\n'));
    {
        QFile f(stamp);
        if (f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()) == done && QFileInfo::exists(png)
            && QFileInfo::exists(data + QStringLiteral("/applications/mavernix-ical.desktop")))
            return true;
    }

    if (!draw(today, 512).save(png))
        return false;
    for (const QString &old : QDir(dir).entryList({QStringLiteral("ical-*.png")}, QDir::Files))
        if (dir + QLatin1Char('/') + old != png)
            QFile::remove(dir + QLatin1Char('/') + old);

    auto clean = [&name](const QString &d) {
        for (const QString &old : QDir(d).entryList({QStringLiteral("mavernix-ical-*.png")}, QDir::Files))
            if (old != name + QStringLiteral(".png"))
                QFile::remove(d + QLatin1Char('/') + old);
    };
    for (int s : {16, 22, 24, 32, 48, 64, 128, 256, 512}) {
        const QString d = data + QStringLiteral("/icons/hicolor/%1x%1/apps").arg(s);
        QDir().mkpath(d);
        const QImage img = draw(today, s);
        img.save(d + QStringLiteral("/mavernix-ical.png"));
        img.save(d + QLatin1Char('/') + name + QStringLiteral(".png"));
        clean(d);
    }
    touch(data + QStringLiteral("/icons/hicolor"));
    for (const QString &d : std::as_const(themeDirs)) {
        if (hasBlank) {
            QFile::remove(d + QStringLiteral("/mavernix-ical.png"));
            QFile::copy(png, d + QStringLiteral("/mavernix-ical.png"));
        }
        const QString dated = d + QLatin1Char('/') + name + QStringLiteral(".png");
        QFile::remove(dated);
        QFile::copy(png, dated);
        clean(d);
        touch(QFileInfo(d).absolutePath());
    }

    QString system;
    QStringList templates;
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        templates << d + QStringLiteral("/mavernix-apps/mavernix-ical.desktop");
    for (const QString &d : QStandardPaths::standardLocations(QStandardPaths::ApplicationsLocation))
        templates << d + QStringLiteral("/mavernix-ical.desktop");
    for (const QString &f : std::as_const(templates)) {
        if (!f.startsWith(data) && QFileInfo::exists(f)) {
            system = f;
            break;
        }
    }
    auto finish = [&] {
        QSaveFile out(stamp);
        if (out.open(QIODevice::WriteOnly)) {
            out.write(done.toUtf8());
            out.commit();
        }
        return true;
    };
    if (system.isEmpty())
        return finish();
    QFile in(system);
    if (!in.open(QIODevice::ReadOnly))
        return finish();
    QStringList lines = QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'));
    bool inEntry = false;
    for (QString &l : lines) {
        if (l.startsWith(QLatin1Char('[')))
            inEntry = l.trimmed() == QLatin1String("[Desktop Entry]");
        else if (inEntry && l.startsWith(QLatin1String("Icon=")))
            l = QStringLiteral("Icon=") + name;
    }
    const QString content = lines.join(QLatin1Char('\n'));
    const QString userApps = data + QStringLiteral("/applications");
    QDir().mkpath(userApps);
    QFile::remove(userApps + QStringLiteral("/mavernix-ical.desktop"));
    const QString target = userApps + QStringLiteral("/mavernix-ical.desktop");
    QFile cur(target);
    if (cur.open(QIODevice::ReadOnly) && QString::fromUtf8(cur.readAll()) == content)
        return finish();
    cur.close();
    QSaveFile out(target);
    if (out.open(QIODevice::WriteOnly)) {
        out.write(content.toUtf8());
        out.commit();
    }
    QProcess::startDetached(QStringLiteral("update-desktop-database"), {userApps});
    return finish();
}

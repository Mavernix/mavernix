#include "Lyrics.h"
#include "Cider.h"
#include "Library.h"

#include "AquaTheme.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTextLayout>
#include <QUrlQuery>
#include <QVariantAnimation>
#include <QXmlStreamReader>

#ifdef HAVE_TAGLIB
#include <taglib/fileref.h>
#include <taglib/tpropertymap.h>
#endif

using namespace Aqua;

static qint64 clockToMs(const QString &s)
{
    QString t = s.trimmed();
    if (t.endsWith(QLatin1Char('s')))
        t.chop(1);
    const QStringList parts = t.split(QLatin1Char(':'));
    double secs = 0;
    for (const QString &p : parts)
        secs = secs * 60 + p.toDouble();
    return qint64(secs * 1000);
}

Lyrics LyricsFinder::parseLrc(const QString &text)
{
    Lyrics out;
    static const QRegularExpression stamp(QStringLiteral("\\[(\\d+):(\\d+(?:[.:]\\d+)?)\\]"));
    bool timed = false;
    for (const QString &raw : text.split(QLatin1Char('\n'))) {
        QString line = raw.trimmed();
        QList<qint64> times;
        QRegularExpressionMatch m;
        while ((m = stamp.match(line)).hasMatch() && m.capturedStart() == 0) {
            times << qint64((m.captured(1).toInt() * 60 + QString(m.captured(2)).replace(QLatin1Char(':'), QLatin1Char('.')).toDouble()) * 1000);
            line = line.mid(m.capturedLength()).trimmed();
        }
        if (times.isEmpty()) {
            if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']')))
                continue;
            out << LyricLine{-1, line};
        } else {
            timed = true;
            for (qint64 t : times)
                out << LyricLine{t, line};
        }
    }
    if (timed) {
        out.erase(std::remove_if(out.begin(), out.end(), [](const LyricLine &l) { return l.time < 0; }), out.end());
        std::stable_sort(out.begin(), out.end(), [](const LyricLine &a, const LyricLine &b) { return a.time < b.time; });
    }
    while (!out.isEmpty() && out.first().text.isEmpty())
        out.removeFirst();
    while (!out.isEmpty() && out.last().text.isEmpty())
        out.removeLast();
    return out;
}

Lyrics LyricsFinder::parseTtml(const QString &ttml)
{
    Lyrics out;
    QXmlStreamReader x(ttml);
    int depth = 0;
    LyricLine cur;
    bool inP = false;
    while (!x.atEnd()) {
        x.readNext();
        if (x.isStartElement()) {
            if (x.name() == QLatin1String("p")) {
                inP = true;
                depth = 0;
                cur = LyricLine();
                const QString begin = x.attributes().value(QStringLiteral("begin")).toString();
                cur.time = begin.isEmpty() ? -1 : clockToMs(begin);
            } else if (inP) {
                ++depth;
            } else if (x.name() == QLatin1String("div") && !out.isEmpty() && !out.last().text.isEmpty()) {
                out << LyricLine{out.last().time, QString()};
            }
        } else if (x.isCharacters() && inP) {
            cur.text += x.text();
        } else if (x.isEndElement()) {
            if (x.name() == QLatin1String("p") && inP) {
                inP = false;
                cur.text = cur.text.simplified();
                out << cur;
            } else if (inP && depth > 0) {
                --depth;
            }
        }
    }
    return out;
}

LyricsFinder &LyricsFinder::instance()
{
    static LyricsFinder f;
    return f;
}

LyricsFinder::LyricsFinder()
{
    m_net = new QNetworkAccessManager(this);
}

QString LyricsFinder::cachePath(const QString &key) const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + QStringLiteral("/Mavernix/iTunes/Lyrics");
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Md5).toHex()) + QStringLiteral(".json");
}

static QJsonArray toJson(const Lyrics &l)
{
    QJsonArray a;
    for (const LyricLine &line : l)
        a << QJsonArray{double(line.time), line.text};
    return a;
}

static Lyrics fromJson(const QJsonArray &a)
{
    Lyrics l;
    for (const QJsonValue &v : a)
        l << LyricLine{qint64(v.toArray().at(0).toDouble()), v.toArray().at(1).toString()};
    return l;
}

void LyricsFinder::deliver(int id, const QString &key, const Lyrics &l)
{
    if (!l.isEmpty()) {
        QSaveFile f(cachePath(key));
        if (f.open(QIODevice::WriteOnly)) {
            f.write(QJsonDocument(toJson(l)).toJson(QJsonDocument::Compact));
            f.commit();
        }
    }
    emit found(id, l);
}

void LyricsFinder::find(const Track &t)
{
    const int id = t.id;
    const QString key = t.isRemote() ? t.remoteId : t.path;
    QFile cached(cachePath(key));
    if (cached.open(QIODevice::ReadOnly)) {
        const Lyrics l = fromJson(QJsonDocument::fromJson(cached.readAll()).array());
        if (!l.isEmpty()) {
            emit found(id, l);
            return;
        }
    }
    if (!t.isRemote()) {
        const QFileInfo fi(t.path);
        QFile lrc(fi.absolutePath() + QLatin1Char('/') + fi.completeBaseName() + QStringLiteral(".lrc"));
        if (lrc.open(QIODevice::ReadOnly)) {
            const Lyrics l = parseLrc(QString::fromUtf8(lrc.readAll()));
            if (!l.isEmpty()) {
                emit found(id, l);
                return;
            }
        }
#ifdef HAVE_TAGLIB
        TagLib::FileRef f(QFile::encodeName(t.path).constData(), false);
        if (!f.isNull()) {
            const TagLib::PropertyMap props = f.file()->properties();
            if (props.contains("LYRICS") && !props["LYRICS"].isEmpty()) {
                const Lyrics l = parseLrc(QString::fromStdWString(props["LYRICS"].front().toWString()).replace(QLatin1Char('\r'), QLatin1Char('\n')));
                if (!l.isEmpty()) {
                    emit found(id, l);
                    return;
                }
            }
        }
#endif
        fromLrclib(t);
        return;
    }
    if (!t.catalogId.isEmpty() && Cider::instance().isConnected()) {
        const Track copy = t;
        auto ask = [this, copy, id, key] {
            Cider::instance().query(QStringLiteral("/v1/catalog/%1/songs/%2/lyrics").arg(m_storefront, copy.catalogId),
                                    [this, copy, id, key](const QJsonObject &o) {
                                        const QString ttml = o.value(QStringLiteral("data")).toArray().first().toObject()
                                                                 .value(QStringLiteral("attributes")).toObject()
                                                                 .value(QStringLiteral("ttml")).toString();
                                        const Lyrics l = parseTtml(ttml);
                                        if (!l.isEmpty())
                                            deliver(id, key, l);
                                        else
                                            fromLrclib(copy);
                                    });
        };
        if (m_storefront.isEmpty()) {
            Cider::instance().query(QStringLiteral("/v1/me/storefront"), [this, ask](const QJsonObject &o) {
                m_storefront = o.value(QStringLiteral("data")).toArray().first().toObject().value(QStringLiteral("id")).toString();
                if (m_storefront.isEmpty())
                    m_storefront = QStringLiteral("us");
                ask();
            });
        } else {
            ask();
        }
        return;
    }
    fromLrclib(t);
}

void LyricsFinder::fromLrclib(const Track &t)
{
    QUrl url(QStringLiteral("https://lrclib.net/api/get"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("artist_name"), t.artist.isEmpty() ? t.displayArtist() : t.artist);
    q.addQueryItem(QStringLiteral("track_name"), t.displayTitle());
    if (!t.album.isEmpty())
        q.addQueryItem(QStringLiteral("album_name"), t.album);
    if (t.duration > 0)
        q.addQueryItem(QStringLiteral("duration"), QString::number(qRound(t.duration / 1000.0)));
    url.setQuery(q);
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Mavernix-iTunes/1.0"));
    req.setTransferTimeout(10000);
    QNetworkReply *r = m_net->get(req);
    const int id = t.id;
    const QString key = t.isRemote() ? t.remoteId : t.path;
    connect(r, &QNetworkReply::finished, this, [this, r, id, key] {
        r->deleteLater();
        const QJsonObject o = QJsonDocument::fromJson(r->readAll()).object();
        QString text = o.value(QStringLiteral("syncedLyrics")).toString();
        if (text.isEmpty())
            text = o.value(QStringLiteral("plainLyrics")).toString();
        deliver(id, key, parseLrc(text));
    });
}

class LyricsView::Page : public QWidget {
public:
    Lyrics lines;
    QString message;
    int current = -1;
    bool timed = false;
    QVector<QRectF> rects;
    LyricsView *view = nullptr;

    QFont lineFont() const { return Theme::font(17, true); }

    void relayout()
    {
        rects.clear();
        const qreal w = qMax(100, width() - 40);
        qreal y = 24;
        const QFontMetricsF fm(lineFont());
        for (const LyricLine &l : lines) {
            if (l.text.isEmpty()) {
                rects << QRectF(20, y, w, fm.height() * 0.6);
                y += fm.height() * 0.6;
                continue;
            }
            const QRectF r = fm.boundingRect(QRectF(20, y, w, 10000), Qt::TextWordWrap | Qt::AlignLeft, l.text);
            rects << QRectF(20, y, w, r.height());
            y += r.height() + 10;
        }
        setMinimumHeight(int(y + height() / 2.0));
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const Colors &c = Theme::c();
        p.fillRect(rect(), c.listBase);
        if (lines.isEmpty()) {
            p.setFont(Theme::font(13));
            p.setPen(c.secondaryText);
            p.drawText(QRectF(20, 40, width() - 40, 200), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, message);
            return;
        }
        p.setFont(lineFont());
        for (int i = 0; i < lines.size() && i < rects.size(); ++i) {
            const bool now = timed ? i == current : true;
            QColor col = c.text;
            if (!now)
                col = c.dark ? QColor(255, 255, 255, 80) : QColor(0, 0, 0, 70);
            p.setPen(col);
            p.drawText(rects[i], Qt::TextWordWrap | Qt::AlignLeft, lines[i].text);
        }
    }
    void resizeEvent(QResizeEvent *) override
    {
        if (!rects.isEmpty() && qAbs(rects.first().width() - (width() - 40)) > 1)
            relayout();
    }
    void mousePressEvent(QMouseEvent *e) override
    {
        for (int i = 0; i < rects.size(); ++i)
            if (rects[i].contains(e->position()) && timed && lines[i].time >= 0)
                emit view->seek(lines[i].time);
    }
};

LyricsView::LyricsView(QWidget *parent)
    : QScrollArea(parent)
{
    m_page = new Page;
    m_page->view = this;
    setWidget(m_page);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setMinimumWidth(220);
    m_page->message = tr("Play a song to see its lyrics.");
    connect(&LyricsFinder::instance(), &LyricsFinder::found, this, [this](int id, const Lyrics &l) {
        if (id != m_track)
            return;
        m_page->lines = l;
        m_page->timed = !l.isEmpty() && l.first().time >= 0;
        m_page->current = -1;
        m_page->message = tr("No lyrics were found for this song.");
        m_page->relayout();
        verticalScrollBar()->setValue(0);
    });
    connect(&Theme::instance(), &Theme::changed, m_page, qOverload<>(&QWidget::update));
}

void LyricsView::setTrack(int id)
{
    if (id == m_track)
        return;
    m_track = id;
    m_page->lines.clear();
    m_page->rects.clear();
    m_page->current = -1;
    const Track *t = Library::instance().track(id);
    m_page->message = t ? tr("Looking for the lyrics of “%1”…").arg(t->displayTitle()) : tr("Play a song to see its lyrics.");
    m_page->update();
    if (t)
        LyricsFinder::instance().find(*t);
}

void LyricsView::setPosition(qint64 ms)
{
    if (!m_page->timed || m_page->lines.isEmpty())
        return;
    int cur = -1;
    for (int i = 0; i < m_page->lines.size(); ++i)
        if (m_page->lines[i].time >= 0 && m_page->lines[i].time <= ms + 150)
            cur = i;
    while (cur > 0 && m_page->lines[cur].text.isEmpty())
        --cur;
    if (cur == m_page->current)
        return;
    m_page->current = cur;
    m_page->update();
    if (cur >= 0 && cur < m_page->rects.size()) {
        const int target = qMax(0, int(m_page->rects[cur].top() - viewport()->height() / 3));
        auto *anim = new QVariantAnimation(this);
        anim->setDuration(350);
        anim->setEasingCurve(QEasingCurve::OutCubic);
        anim->setStartValue(verticalScrollBar()->value());
        anim->setEndValue(target);
        connect(anim, &QVariantAnimation::valueChanged, this, [this](const QVariant &v) { verticalScrollBar()->setValue(v.toInt()); });
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

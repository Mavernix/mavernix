#include "AlbumArt.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>

namespace {
const qint64 kMaxTag = 32 * 1024 * 1024;

quint32 be32(const char *p)
{
    const auto *u = reinterpret_cast<const uchar *>(p);
    return quint32(u[0]) << 24 | quint32(u[1]) << 16 | quint32(u[2]) << 8 | u[3];
}

quint32 be24(const char *p)
{
    const auto *u = reinterpret_cast<const uchar *>(p);
    return quint32(u[0]) << 16 | quint32(u[1]) << 8 | u[2];
}

quint32 le32(const char *p)
{
    const auto *u = reinterpret_cast<const uchar *>(p);
    return quint32(u[3]) << 24 | quint32(u[2]) << 16 | quint32(u[1]) << 8 | u[0];
}

quint32 syncsafe(const char *p)
{
    const auto *u = reinterpret_cast<const uchar *>(p);
    return quint32(u[0] & 0x7f) << 21 | quint32(u[1] & 0x7f) << 14 | quint32(u[2] & 0x7f) << 7 | (u[3] & 0x7f);
}

struct Best {
    QByteArray data;
    bool front = false;
    void offer(const QByteArray &bytes, int type)
    {
        if (bytes.isEmpty() || front)
            return;
        if (type == 3 || data.isEmpty()) {
            data = bytes;
            front = type == 3;
        }
    }
};

QByteArray undoUnsync(const QByteArray &in)
{
    QByteArray out;
    out.reserve(in.size());
    for (int i = 0; i < in.size(); ++i) {
        out.append(in[i]);
        if (uchar(in[i]) == 0xff && i + 1 < in.size() && in[i + 1] == 0)
            ++i;
    }
    return out;
}

int textEnd(const QByteArray &d, int from, int encoding)
{
    if (encoding == 1 || encoding == 2) {
        for (int i = from; i + 1 < d.size(); i += 2)
            if (d[i] == 0 && d[i + 1] == 0)
                return i + 2;
        return -1;
    }
    const int z = d.indexOf('\0', from);
    return z < 0 ? -1 : z + 1;
}

QByteArray id3Cover(QFile &f)
{
    f.seek(0);
    const QByteArray head = f.read(10);
    if (head.size() < 10 || !head.startsWith("ID3"))
        return {};
    const int major = uchar(head[3]);
    const int flags = uchar(head[5]);
    const qint64 size = syncsafe(head.constData() + 6);
    if (size <= 0 || size > kMaxTag || major < 2 || major > 4)
        return {};
    QByteArray tag = f.read(size);
    if (major < 4 && (flags & 0x80))
        tag = undoUnsync(tag);
    int pos = 0;
    if (flags & 0x40 && major >= 3 && tag.size() >= 4)
        pos = major == 3 ? 4 + int(be32(tag.constData())) : int(syncsafe(tag.constData()));
    Best best;
    const int idLen = major == 2 ? 3 : 4;
    const int headLen = major == 2 ? 6 : 10;
    while (pos + headLen <= tag.size()) {
        const QByteArray id = tag.mid(pos, idLen);
        if (id[0] == 0)
            break;
        qint64 len;
        int frameFlags = 0;
        if (major == 2)
            len = be24(tag.constData() + pos + 3);
        else if (major == 3)
            len = be32(tag.constData() + pos + 4);
        else
            len = syncsafe(tag.constData() + pos + 4);
        if (major >= 3)
            frameFlags = uchar(tag[pos + 9]);
        if (len <= 0 || pos + headLen + len > tag.size())
            break;
        QByteArray d = tag.mid(pos + headLen, int(len));
        pos += headLen + int(len);
        if (id != "APIC" && id != "PIC")
            continue;
        if (major == 4) {
            if (frameFlags & 0x01)
                d = d.mid(4);
            if (frameFlags & 0x02)
                d = undoUnsync(d);
            if (frameFlags & 0x0c)
                continue;
        }
        if (d.size() < 4)
            continue;
        const int encoding = uchar(d[0]);
        int at;
        if (id == "PIC") {
            at = 4;
        } else {
            at = d.indexOf('\0', 1);
            if (at < 0)
                continue;
            ++at;
        }
        if (at >= d.size())
            continue;
        const int type = uchar(d[at]);
        const int end = textEnd(d, at + 1, encoding);
        if (end < 0)
            continue;
        best.offer(d.mid(end), type);
    }
    return best.data;
}

bool flacPicture(const QByteArray &b, Best &best)
{
    if (b.size() < 32)
        return false;
    int p = 0;
    auto take32 = [&](quint32 &out) {
        if (p + 4 > b.size())
            return false;
        out = be32(b.constData() + p);
        p += 4;
        return true;
    };
    quint32 type, mimeLen, descLen, skip, dataLen;
    if (!take32(type) || !take32(mimeLen) || mimeLen > quint32(b.size()))
        return false;
    p += int(mimeLen);
    if (!take32(descLen) || descLen > quint32(b.size()))
        return false;
    p += int(descLen);
    for (int i = 0; i < 4; ++i)
        if (!take32(skip))
            return false;
    if (!take32(dataLen) || p + qint64(dataLen) > b.size())
        return false;
    best.offer(b.mid(p, int(dataLen)), int(type));
    return true;
}

QByteArray flacCover(QFile &f)
{
    f.seek(0);
    QByteArray magic = f.read(4);
    if (magic == "ID3") {
        f.seek(0);
        const QByteArray head = f.read(10);
        f.seek(10 + syncsafe(head.constData() + 6));
        magic = f.read(4);
    }
    if (magic != "fLaC")
        return {};
    Best best;
    for (int guard = 0; guard < 256; ++guard) {
        const QByteArray h = f.read(4);
        if (h.size() < 4)
            break;
        const bool last = uchar(h[0]) & 0x80;
        const int type = uchar(h[0]) & 0x7f;
        const qint64 len = be24(h.constData() + 1);
        if (type == 6 && len < kMaxTag)
            flacPicture(f.read(len), best);
        else
            f.seek(f.pos() + len);
        if (last || best.front)
            break;
    }
    return best.data;
}

QByteArray findAtom(const QByteArray &buf, int from, int to, const char *name, int *start, int *end)
{
    int p = from;
    while (p + 8 <= to) {
        qint64 len = be32(buf.constData() + p);
        int head = 8;
        if (len == 1 && p + 16 <= to) {
            len = qint64(be32(buf.constData() + p + 8)) << 32 | be32(buf.constData() + p + 12);
            head = 16;
        } else if (len == 0) {
            len = to - p;
        }
        if (len < head || p + len > to)
            break;
        if (buf.mid(p + 4, 4) == name) {
            *start = p + head;
            *end = int(p + len);
            return buf.mid(p + 4, 4);
        }
        p += int(len);
    }
    return {};
}

QByteArray mp4Cover(QFile &f)
{
    f.seek(0);
    QByteArray moov;
    for (int guard = 0; guard < 64 && !f.atEnd(); ++guard) {
        const qint64 at = f.pos();
        const QByteArray h = f.read(16);
        if (h.size() < 8)
            break;
        qint64 len = be32(h.constData());
        if (len == 1 && h.size() >= 16)
            len = qint64(be32(h.constData() + 8)) << 32 | be32(h.constData() + 12);
        else if (len == 0)
            len = f.size() - at;
        if (len < 8)
            break;
        if (h.mid(4, 4) == "moov") {
            if (len > kMaxTag * 2)
                return {};
            f.seek(at);
            moov = f.read(len);
            break;
        }
        f.seek(at + len);
    }
    if (moov.isEmpty())
        return {};
    int s = 8, e = moov.size();
    if (be32(moov.constData()) == 1)
        s = 16;
    int a, b;
    if (findAtom(moov, s, e, "udta", &a, &b).isEmpty())
        return {};
    s = a, e = b;
    if (findAtom(moov, s, e, "meta", &a, &b).isEmpty())
        return {};
    s = a + 4, e = b;
    if (moov.mid(a + 4, 4) == "hdlr")
        s = a;
    if (findAtom(moov, s, e, "ilst", &a, &b).isEmpty())
        return {};
    s = a, e = b;
    if (findAtom(moov, s, e, "covr", &a, &b).isEmpty())
        return {};
    s = a, e = b;
    if (findAtom(moov, s, e, "data", &a, &b).isEmpty() || b - a < 8)
        return {};
    return moov.mid(a + 8, b - a - 8);
}

QByteArray oggCover(QFile &f)
{
    f.seek(0);
    QByteArray packet;
    QList<QByteArray> packets;
    for (int guard = 0; guard < 4096 && packets.size() < 2; ++guard) {
        const QByteArray h = f.read(27);
        if (h.size() < 27 || !h.startsWith("OggS"))
            break;
        const int segments = uchar(h[26]);
        const QByteArray table = f.read(segments);
        if (table.size() < segments)
            break;
        for (int i = 0; i < segments; ++i) {
            const int len = uchar(table[i]);
            packet += f.read(len);
            if (packet.size() > kMaxTag)
                return {};
            if (len < 255) {
                packets << packet;
                packet.clear();
                if (packets.size() == 2)
                    break;
            }
        }
    }
    if (packets.size() < 2)
        return {};
    QByteArray c = packets[1];
    int p;
    if (c.startsWith("\x03vorbis"))
        p = 7;
    else if (c.startsWith("OpusTags"))
        p = 8;
    else
        return {};
    if (p + 4 > c.size())
        return {};
    p += 4 + int(le32(c.constData() + p));
    if (p + 4 > c.size())
        return {};
    const quint32 count = le32(c.constData() + p);
    p += 4;
    Best best;
    for (quint32 i = 0; i < count && p + 4 <= c.size(); ++i) {
        const qint64 len = le32(c.constData() + p);
        p += 4;
        if (p + len > c.size())
            break;
        const QByteArray field = c.mid(p, int(len));
        p += int(len);
        const int eq = field.indexOf('=');
        if (eq < 0)
            continue;
        const QByteArray key = field.left(eq).toUpper();
        if (key == "METADATA_BLOCK_PICTURE")
            flacPicture(QByteArray::fromBase64(field.mid(eq + 1)), best);
        else if (key == "COVERART")
            best.offer(QByteArray::fromBase64(field.mid(eq + 1)), 0);
    }
    return best.data;
}

QImage folderCover(const QString &path)
{
    const QDir dir = QFileInfo(path).absoluteDir();
    static const QStringList names = {QStringLiteral("cover"), QStringLiteral("folder"), QStringLiteral("front"),
                                      QStringLiteral("album"), QStringLiteral("albumart")};
    const QStringList files = dir.entryList({QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png")},
                                            QDir::Files | QDir::Hidden);
    for (const QString &want : names)
        for (const QString &file : files)
            if (QFileInfo(file).completeBaseName().compare(want, Qt::CaseInsensitive) == 0) {
                QImage img(dir.filePath(file));
                if (!img.isNull())
                    return img;
            }
    return {};
}
}

namespace AlbumArt {
bool isMusic(const QString &path)
{
    static const QStringList suffixes = {QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("m4a"),
                                         QStringLiteral("m4b"), QStringLiteral("mp4a"), QStringLiteral("aac"),
                                         QStringLiteral("alac"), QStringLiteral("ogg"), QStringLiteral("oga"),
                                         QStringLiteral("opus"), QStringLiteral("aiff"), QStringLiteral("aif"),
                                         QStringLiteral("wav")};
    return suffixes.contains(QFileInfo(path).suffix().toLower());
}

QImage cover(const QString &path)
{
    QFile f(path);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray head = f.peek(12);
        QByteArray bytes;
        if (head.startsWith("ID3"))
            bytes = id3Cover(f);
        if (bytes.isEmpty() && (head.startsWith("fLaC") || head.startsWith("ID3")))
            bytes = flacCover(f);
        if (bytes.isEmpty() && head.mid(4, 4) == "ftyp")
            bytes = mp4Cover(f);
        if (bytes.isEmpty() && head.startsWith("OggS"))
            bytes = oggCover(f);
        if (!bytes.isEmpty()) {
            QImage img = QImage::fromData(bytes);
            if (!img.isNull())
                return img;
        }
    }
    return folderCover(path);
}
}

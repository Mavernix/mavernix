#include "window-picture-provider.hpp"

#include <QFile>

namespace
{
const QByteArray FIRST_WORD = "WINDOWPICTURE";
const QByteArray PREMULTIPLIED_WORD = "WINDOWPICTURE_P";
const int BYTES_PER_PIXEL = 4;
// Keeps a damaged file from asking for all memory.
const int LARGEST_SIDE = 16384;
} // namespace

WindowPictureProvider::WindowPictureProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

QImage WindowPictureProvider::requestImage(const QString& id, QSize* size, const QSize& requestedSize)
{
    const QString path = id.section(QLatin1Char('?'), 0, 0);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        qWarning().noquote() << "Shell.Native: no window picture at" << path;
        return {};
    }

    const QList<QByteArray> words = file.readLine().trimmed().split(' ');
    const QByteArray tag = words.value(0);
    const bool premultiplied = (tag == PREMULTIPLIED_WORD);
    const int width = words.value(1).toInt();
    const int height = words.value(2).toInt();
    const bool sound = (premultiplied || (tag == FIRST_WORD)) && (width > 0) && (height > 0) &&
                       (width <= LARGEST_SIDE) && (height <= LARGEST_SIDE);
    if (!sound)
    {
        qWarning().noquote() << "Shell.Native:" << path << "is not a whole window picture";
        return {};
    }

    // Read directly into QImage's pixel buffer to avoid a second full-frame copy.
    // Premultiplied RGBA uploads to Qt Quick's OpenGL scene graph without CPU conversion.
    QImage picture(width, height,
        premultiplied ? QImage::Format_RGBA8888_Premultiplied : QImage::Format_RGBA8888);
    if (picture.isNull())
    {
        return {};
    }
    const qint64 expected = qint64(width) * height * BYTES_PER_PIXEL;
    if (file.read(reinterpret_cast<char*>(picture.bits()), expected) != expected)
    {
        qWarning().noquote() << "Shell.Native:" << path << "is not a whole window picture";
        return {};
    }
    if (size != nullptr)
    {
        *size = picture.size();
    }
    if (requestedSize.isValid() && !requestedSize.isEmpty())
    {
        picture = picture.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return picture;
}

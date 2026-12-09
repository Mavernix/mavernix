#include "overview-gesture.hpp"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

#include <algorithm>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

OverviewGesture::OverviewGesture(QObject* parent) : QObject(parent)
{
    const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (runtime.isEmpty())
    {
        return;
    }
    const QString dir = runtime + QStringLiteral("/mavernix");
    QDir().mkpath(dir);
    socket_path = dir + QStringLiteral("/overview-gesture.sock");
    open_flag_path = dir + QStringLiteral("/overview-open");
    QFile::remove(open_flag_path);

    sock_fd = ::socket(AF_UNIX, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (sock_fd < 0)
    {
        return;
    }

    QFile::remove(socket_path);
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    const QByteArray encoded = socket_path.toUtf8();
    if (encoded.size() >= int(sizeof(addr.sun_path)))
    {
        ::close(sock_fd);
        sock_fd = -1;
        return;
    }
    std::copy(encoded.cbegin(), encoded.cend(), addr.sun_path);
    if (::bind(sock_fd, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) != 0)
    {
        ::close(sock_fd);
        sock_fd = -1;
        return;
    }

    notifier = new QSocketNotifier(sock_fd, QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, &OverviewGesture::onReadyRead);
}

OverviewGesture::~OverviewGesture()
{
    if (!open_flag_path.isEmpty())
    {
        QFile::remove(open_flag_path);
    }
    if (!socket_path.isEmpty())
    {
        QFile::remove(socket_path);
    }
    if (sock_fd >= 0)
    {
        ::close(sock_fd);
    }
}

void OverviewGesture::setOpen(bool open)
{
    if (open_flag_path.isEmpty())
    {
        return;
    }
    if (open)
    {
        QFile file(open_flag_path);
        (void)file.open(QIODevice::WriteOnly | QIODevice::Truncate);
    }
    else
    {
        QFile::remove(open_flag_path);
    }
}

void OverviewGesture::onReadyRead()
{
    char buf[128];
    bool has_pending_update = false;
    double pending_update = 0.0;
    const auto flush_update = [&]() {
        if (has_pending_update)
        {
            has_pending_update = false;
            emit gestureUpdated(pending_update);
        }
    };

    while (true)
    {
        const ssize_t n = ::recv(sock_fd, buf, sizeof(buf) - 1, 0);
        if (n <= 0)
        {
            break;
        }
        buf[n] = '\0';
        const QString msg = QString::fromUtf8(buf).trimmed();
        if (msg == QLatin1Char('B'))
        {
            has_pending_update = false;
            emit gestureStarted();
        }
        else if (msg.startsWith(QLatin1String("U ")))
        {
            const QString payload = msg.mid(2);
            bool ok = false;
            double value = 0.0;
            if (payload.contains(QLatin1Char('.')))
            {
                value = payload.toDouble(&ok);
            }
            else
            {
                value = payload.toInt(&ok) / 1000.0;
            }
            if (ok)
            {
                pending_update = std::clamp(value, 0.0, 1.0);
                has_pending_update = true;
            }
        }
        else if (msg.startsWith(QLatin1String("E ")))
        {
            flush_update();
            emit gestureEnded(msg.mid(2) == QLatin1String("1"));
        }
    }
    flush_update();
}

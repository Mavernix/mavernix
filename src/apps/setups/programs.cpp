#include "programs.hpp"

#include <QFileInfo>
#include <QIcon>
#include <QImageReader>

#include "icon-theme-names.hpp"
#include "installed-applications.hpp"

static const QString provider_name = QStringLiteral("icon");
static const int usual_size_px = 48;

// Anything not beginning with "/" is a theme icon's name, as the shell reads
// it (src/shell/IconSource.qml).
static bool isFile(const QString& icon)
{
    return icon.startsWith(QLatin1Char('/'));
}

Programs::Programs(QObject* parent) : QObject(parent)
{
    for (const InstalledApplication& program : installed_applications())
    {
        programs.append(QVariantMap{{QStringLiteral("id"), program.id}, {QStringLiteral("name"), program.name},
            {QStringLiteral("icon"), program.icon}});
    }

    // For people from Plasma or GNOME, who know their icons by their look.
    const QString plasma = plasma_icon_theme();
    const QString gnome = gnome_icon_theme();
    for (const InstalledIconTheme& theme : installed_icon_themes())
    {
        // Plasma copies its choice into GNOME's settings, so in both it is Plasma's.
        const QString mark = theme.folder == plasma  ? QStringLiteral(" (Plasma)")
                             : theme.folder == gnome ? QStringLiteral(" (GNOME)")
                                                     : QString();
        icon_themes.append(
            QVariantMap{{QStringLiteral("name"), theme.folder}, {QStringLiteral("title"), theme.name + mark}});
    }
}

QStringList Programs::iconNames()
{
    if (icon_names.isEmpty())
    {
        icon_names = icon_theme_names();
    }
    return icon_names;
}

bool Programs::canShow(const QString& icon) const
{
    return isFile(icon) ? QFileInfo(icon).isFile() && QImageReader(icon).canRead() : QIcon::hasThemeIcon(icon);
}

QString Programs::picture(const QString& icon) const
{
    return QStringLiteral("image://") + provider_name + QLatin1Char('/') +
           QString::fromLatin1(QUrl::toPercentEncoding(icon));
}

IconPictures::IconPictures() : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

QPixmap IconPictures::requestPixmap(const QString& id, QSize* size, const QSize& wanted)
{
    const QString name = QUrl::fromPercentEncoding(id.toUtf8());
    const QIcon none = QIcon::fromTheme(QStringLiteral("application-x-executable"));
    const QIcon icon = isFile(name) ? QIcon(name) : QIcon::fromTheme(name, none);
    const QSize drawn = wanted.isValid() && !wanted.isEmpty() ? wanted : QSize(usual_size_px, usual_size_px);
    QPixmap picture = icon.pixmap(drawn);
    if (picture.isNull())
    {
        picture = none.pixmap(drawn);
    }
    if (size != nullptr)
    {
        *size = picture.size();
    }
    return picture;
}

// The installed programs and the icons there are for them, for the Icons
// page. Which icon a program has in a setup is setups.py's business.

#pragma once

#include <QObject>
#include <QQuickImageProvider>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

class Programs : public QObject
{
    Q_OBJECT
    // By name: { id, name, icon }.
    Q_PROPERTY(QVariantList all READ all CONSTANT)
    // Those that can be picked: { name, title }, the folder's name first.
    Q_PROPERTY(QVariantList iconThemes READ iconThemes CONSTANT)

  public:
    explicit Programs(QObject* parent = nullptr);

    QVariantList all() const { return programs; }
    QVariantList iconThemes() const { return icon_themes; }

    // Every icon name of the icon theme in use; read when first asked for.
    Q_INVOKABLE QStringList iconNames();
    // Whether an icon's name or a picture file can be shown.
    Q_INVOKABLE bool canShow(const QString& icon) const;
    // The address of an icon's name or a picture file for an Image.
    Q_INVOKABLE QString picture(const QString& icon) const;

  private:
    QVariantList programs;
    QVariantList icon_themes;
    QStringList icon_names;
};

// Draws image://icon/NAME, by icon name or path; a plain program for one
// there is not.
class IconPictures : public QQuickImageProvider
{
  public:
    IconPictures();
    QPixmap requestPixmap(const QString& id, QSize* size, const QSize& wanted) override;
};

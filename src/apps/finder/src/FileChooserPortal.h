#pragma once

#include <QDBusContext>
#include <QDBusObjectPath>
#include <QObject>
#include <QVariantMap>

class FileChooserPortal : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.impl.portal.FileChooser")
    Q_PROPERTY(uint version READ version CONSTANT)
public:
    explicit FileChooserPortal(QObject *parent = nullptr);
    uint version() const { return 4; }
    bool registerOnBus();

public slots:
    uint OpenFile(const QDBusObjectPath &handle, const QString &appId, const QString &parentWindow, const QString &title,
                  const QVariantMap &options, QVariantMap &results);
    uint SaveFile(const QDBusObjectPath &handle, const QString &appId, const QString &parentWindow, const QString &title,
                  const QVariantMap &options, QVariantMap &results);
    uint SaveFiles(const QDBusObjectPath &handle, const QString &appId, const QString &parentWindow, const QString &title,
                   const QVariantMap &options, QVariantMap &results);

private:
    enum Kind { OpenKind, SaveKind, SaveManyKind };
    void run(Kind kind, const QDBusObjectPath &handle, const QString &parentWindow, const QString &title, const QVariantMap &options);
};

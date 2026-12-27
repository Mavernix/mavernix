#pragma once

#include "Library.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

#include <atomic>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;
class QTimer;

struct SyncApp {
    QString bundleId;
    QString name;
    bool preferred = false;
};

struct IDeviceInfo {
    enum Kind {
        Unknown,
        IOS,
        ClassicIPod,
    };

    QString id;              // UDID (iOS) or mount path (iPod)
    QString name;            // User-assigned device name
    QString model;           // ProductType or iPod model
    QString osVersion;       // iOS version (if iOS)
    QString mountPath;       // Filesystem mount (Classic iPod)
    Kind kind = Unknown;
    qint64 totalBytes = 0;
    qint64 freeBytes = 0;
    bool paired = true;
    bool jailbreakMode = false;
    QList<SyncApp> apps;     // UIFileSharingEnabled apps (iOS)

    QString displaySubtitle() const;
    QString kindLabel() const;
};

class DeviceManager : public QObject {
    Q_OBJECT
public:
    static DeviceManager &instance();

    QList<IDeviceInfo> devices() const { return m_devices; }
    IDeviceInfo device(const QString &id) const;
    bool syncing() const { return m_syncing.load(); }

    void refresh();
    void eject(const QString &id);
    void startSync(const QString &deviceId,
                   const QVector<Track> &tracks,
                   const QString &targetAppBundleId,
                   bool stageForMImport,
                   bool transcodeUnsupported,
                   bool pruneMissing = false);
    void cancelSync();
    bool backupIPodDatabase(const QString &mountPath, QString *backupDirOut = nullptr, QString *errorOut = nullptr);
    bool restoreLatestIPodBackup(const QString &mountPath, QString *errorOut = nullptr);
    QString latestIPodBackup(const QString &mountPath) const;

signals:
    void devicesChanged();
    void syncStarted(const QString &deviceId, int total);
    void syncProgress(int done, int total, const QString &status);
    void syncFinished(bool ok, const QString &message);

private:
    explicit DeviceManager(QObject *parent = nullptr);
    void scanNow();

    QList<IDeviceInfo> m_devices;
    QTimer *m_poll = nullptr;
    std::atomic<bool> m_scanning{false};
    std::atomic<bool> m_syncing{false};
    std::atomic<bool> m_cancel{false};
};

class DevicePage : public QWidget {
    Q_OBJECT
public:
    explicit DevicePage(QWidget *parent = nullptr);
    void setDevice(const QString &deviceId);
    QString deviceId() const { return m_deviceId; }

signals:
    void ejectRequested(const QString &deviceId);

private:
    void reloadDevice();
    void populateTargets();
    void startSync();

    QString m_deviceId;
    QLabel *m_title = nullptr;
    QLabel *m_subtitle = nullptr;
    QLabel *m_storageText = nullptr;
    QProgressBar *m_storageBar = nullptr;
    QComboBox *m_targetApp = nullptr;
    QCheckBox *m_mimportMode = nullptr;
    QCheckBox *m_transcode = nullptr;
    QCheckBox *m_pruneMissing = nullptr;
    QListWidget *m_playlists = nullptr;
    QProgressBar *m_syncBar = nullptr;
    QLabel *m_status = nullptr;
    QLabel *m_helpNote = nullptr;
    QPushButton *m_syncBtn = nullptr;
    QPushButton *m_restoreBtn = nullptr;
    QPushButton *m_ejectBtn = nullptr;
};

#pragma once

#include <QColor>
#include <QDateTime>
#include <QFileInfo>
#include <QIcon>
#include <QImage>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace FileUtil {
struct DesktopEntry {
    bool valid = false;
    QString name, icon, exec, type, url, workDir, wmClass;
    bool terminal = false;
    bool noDisplay = false;
};

bool isDesktopFile(const QString &path);
DesktopEntry desktopEntry(const QString &path);

QString displayName(const QFileInfo &fi);
QString kind(const QFileInfo &fi);
QString mimeName(const QFileInfo &fi);
QIcon icon(const QFileInfo &fi);
QIcon themeIcon(const QString &name, const QString &fallback = QString());
QIcon appIcon(const QString &desktopPath);
QString sizeString(qint64 bytes);
QString dateString(const QDateTime &dt, int style = 0);
QString freeSpaceString(const QString &path);

QString rootDiskName();
QString hardDiskIcon();
QString hardDiskIconChoice();
QString applicationsPath();
QSet<QString> hiddenNames(const QString &dir);
bool isListedHidden(const QString &path);
void setListedHidden(const QStringList &paths, bool hidden);
QString trashFilesPath();
QString trashInfoPath();
bool isInTrash(const QString &path);
QString pathForLocation(const QString &location);

bool launch(const QString &desktopPath, const QStringList &files = {});
bool isProgram(const QFileInfo &fi);
bool isScript(const QFileInfo &fi);
bool runProgram(const QString &path, bool inTerminal);
bool openTerminal(const QString &dir, const QStringList &command = {});
bool openTerminalTab(const QString &dir);
QStringList installedTerminals();
bool setDesktopPicture(const QString &path);
bool isImage(const QString &path);
void setDefaultApp(const QString &desktopPath, const QString &forFile);

struct Prefs {
    bool showExtensions = true;
    bool relativeDates = true;
    bool foldersFirst = false;
    bool iconPreview = true;
    bool calculateSizes = false;
    bool springLoading = true;
    int springDelay = 650;
};
Prefs &prefs();
void loadPrefs();
void open(const QString &path);

struct App {
    QString desktopPath, name;
    QIcon icon;
};
QVector<App> appsFor(const QString &path);

struct TagDef {
    QString name;
    QColor color;
};
const QVector<TagDef> &tagDefs();
QColor tagColor(const QString &name);
QStringList tags(const QString &path);
bool setTags(const QString &path, const QStringList &tags);

QString uniqueName(const QString &dir, const QString &fileName, bool asCopy);

void clearCaches();
}

class Thumbnails : public QObject {
    Q_OBJECT
public:
    static Thumbnails &instance();
    QImage get(const QString &path);
    void clear();

signals:
    void ready(const QString &path);

private:
    Thumbnails() = default;
    QHash<QString, QImage> m_cache;
    QSet<QString> m_pending;
    QSet<QString> m_failed;
};

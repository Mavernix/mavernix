#pragma once

#include "Alert.h"

#include <QDialog>
#include <QObject>

class QLineEdit;
class QListWidget;

class PrefsNotifier : public QObject {
    Q_OBJECT
public:
    static PrefsNotifier &instance();
    void notify() { emit changed(); }

signals:
    void changed();
    void menuBarModeChanged();
};

class PreferencesDialog : public MacDialog {
    Q_OBJECT
public:
    explicit PreferencesDialog(QWidget *parent);
    static void showFor(QWidget *parent);
};

class ViewOptions : public MacDialog {
    Q_OBJECT
public:
    enum Mode { Icons, List, Columns, CoverFlow };
    ViewOptions(Mode mode, const QString &folderName, int sortColumn, int iconSize, QWidget *parent);

signals:
    void sortChanged(int column, Qt::SortOrder order);
    void iconSizeChanged(int px);
    void useAsDefaultsRequested();
};

class ConnectDialog : public MacDialog {
    Q_OBJECT
public:
    explicit ConnectDialog(QWidget *parent);

signals:
    void connected(const QString &mountPath);

private:
    void connectNow();
    QLineEdit *m_address;
    QListWidget *m_favorites;
};

namespace Panels {
void showAbout(QWidget *parent);
void showHelp(QWidget *parent);
bool editTags(QWidget *parent, const QStringList &paths);
}

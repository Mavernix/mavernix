#pragma once

#include <QList>
#include <QObject>
#include <QTimer>
#include <functional>

class FinderWindow;
class QMenu;

class DesktopMenu : public QObject {
    Q_OBJECT
public:
    using WindowOpener = std::function<FinderWindow *(const QString &path)>;
    explicit DesktopMenu(WindowOpener openWindow, QObject *parent = nullptr);
    ~DesktopMenu() override;
    QList<QMenu *> menus() const { return m_menus; }

    static void syncHardDiskIcon();

private:
    void refreshDynamic();
    QMenu *menu(const QString &title);

    WindowOpener m_open;
    QList<QMenu *> m_menus;
    QMenu *m_recent = nullptr;
    QMenu *m_windows = nullptr;
    QMenu *m_newDocument = nullptr;
    QTimer m_poll;
    QString m_recentKey, m_windowsKey, m_templatesKey;
};

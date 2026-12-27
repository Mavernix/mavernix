// The compositor's desktops (Wayfire workspaces in one row): how many, which
// is shown, and switching. The count is a session setting; this class only
// moves windows out of the way before it shrinks. Only the first screen is
// followed.
//
// Usage in QML:
//   Desktops { id: desktops }
//   desktops.show(1)        (the first desktop is 0)
//   desktops.closeGap(1)    then, on `gapClosed`, lower the setting by one

#pragma once

#include <QObject>

#include "compositor-socket.hpp"

class Desktops : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY changed)
    Q_PROPERTY(int current READ current NOTIFY changed)
    // In points; also the offset from one desktop to the next.
    Q_PROPERTY(qreal screenWidth READ screenWidth NOTIFY changed)
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY screenNameChanged)
    Q_PROPERTY(bool currentHasFullscreen READ currentHasFullscreen NOTIFY changed)
    Q_PROPERTY(bool swipeActive READ swipeActive NOTIFY swipeChanged)
    Q_PROPERTY(qreal swipeDockSunk READ swipeDockSunk NOTIFY swipeChanged)
    Q_PROPERTY(bool titlebarHovered READ titlebarHovered NOTIFY titlebarHoveredChanged)

  public:
    explicit Desktops(QObject* parent = nullptr);

    int count() const;
    int current() const;
    qreal screenWidth() const;
    QString screenName() const;
    void setScreenName(const QString& name);
    bool currentHasFullscreen() const;
    bool swipeActive() const;
    qreal swipeDockSunk() const;
    bool titlebarHovered() const;

    Q_INVOKABLE void show(int index);
    // The compositor sends no event when the count changes; whoever
    // changed the setting calls this.
    Q_INVOKABLE void refresh();
    // Before a desktop is removed: shifts the windows of it and every later
    // desktop one to the left so that the last one is empty, then emits
    // `gapClosed`.
    Q_INVOKABLE void closeGap(int index);

    // Coordinates are relative to the desktop shown.
    Q_INVOKABLE void placeWindow(int id, qreal x, qreal y, qreal windowWidth, qreal windowHeight);

    // Asks the window to close, as its close button would.
    Q_INVOKABLE void closeWindow(int id);

  signals:
    void changed();
    void gapClosed();
    void screenNameChanged();
    void swipeChanged();
    void titlebarHoveredChanged();

  private slots:
    void onClientTitlebarHover(const QString& output, bool hovered);

  private:
    void startWatching();
    void takeScreen(const QJsonObject& screen);

    CompositorSocket compositor;

    // -1 until the compositor has answered.
    int screenId = -1;
    int desktopCount = 1;
    int currentDesktop = 0;
    qreal width = 0;
    QString targetScreenName;
    bool hasFullscreenOnCurrent = false;
    bool m_swipeActive = false;
    qreal m_swipeDockSunk = 0.0;
    bool clientTitlebarHovered = false;
};

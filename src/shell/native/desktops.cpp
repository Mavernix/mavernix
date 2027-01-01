#include "desktops.hpp"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QJsonArray>

#include <algorithm>
#include <cmath>

namespace
{
int mapMoveColumn(int oldCol, int from, int to)
{
    if (oldCol == from)
    {
        return to;
    }
    if ((from < to) && (oldCol > from) && (oldCol <= to))
    {
        return oldCol - 1;
    }
    if ((from > to) && (oldCol >= to) && (oldCol < from))
    {
        return oldCol + 1;
    }
    return oldCol;
}
} // namespace

Desktops::Desktops(QObject* parent) : QObject(parent)
{
    QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/org/mavernix/Shell/FullscreenBar"),
        QStringLiteral("org.mavernix.Shell.FullscreenBar"), QStringLiteral("TitlebarHover"), this,
        SLOT(onClientTitlebarHover(QString, bool)));

    connect(&compositor, &CompositorSocket::connected, this, &Desktops::startWatching);
    connect(&compositor, &CompositorSocket::disconnected, this, [this] {
        fullscreenSpaceList.clear();
        hasFullscreenOnCurrent = false;
        hasAuthoritativeFullscreen = false;
        if (m_swipeActive || !qFuzzyIsNull(m_swipeDockSunk) || !qFuzzyCompare(m_swipeDockTarget, -1.0))
        {
            m_swipeActive = false;
            m_swipeDockSunk = 0.0;
            m_swipeDockTarget = -1.0;
            emit swipeChanged();
        }
        if (fullscreenTitlebarHovered)
        {
            fullscreenTitlebarHovered = false;
            if (!clientTitlebarHovered)
            {
                emit titlebarHoveredChanged();
            }
        }
        emit fullscreenStateChanged();
        emit changed();
    });
    connect(&compositor, &CompositorSocket::eventReceived, this, [this](const QJsonObject& event) {
        const QString name = event.value("event").toString();
        if (name == "wset-workspace-changed")
        {
            takeScreen(event.value("output-data").toObject());
        }
        else if (name == "fullscreen-desktops-changed")
        {
            const QString outName = event.value("output").toString();
            const int id = event.value("output-id").toInt(-1);
            if (!targetScreenName.isEmpty() && !outName.isEmpty() && (outName != targetScreenName))
            {
                return;
            }
            if ((screenId != -1) && (id != -1) && (id != screenId))
            {
                return;
            }
            if (id != -1)
            {
                screenId = id;
            }
            desktopCount = event.value("count").toInt(desktopCount);
            currentDesktop = event.value("current").toInt(currentDesktop);
            QVariantList spaces;
            for (const QJsonValue& val : event.value("fullscreen").toArray())
            {
                spaces.append(val.toInt());
            }
            fullscreenSpaceList = std::move(spaces);
            hasFullscreenOnCurrent =
                event.value("current-has-fullscreen").toBool(event.value("has-fullscreen").toBool(false));
            hasAuthoritativeFullscreen = true;
            emit fullscreenStateChanged();
            emit changed();
            if (event.value("vswipe-settled").toBool(false))
            {
                emit swipeSettled();
            }
        }
        else if (name == "fullscreen-desktops-swipe")
        {
            const QString outName = event.value("output").toString();
            if (!targetScreenName.isEmpty() && !outName.isEmpty() && (outName != targetScreenName))
            {
                return;
            }
            const bool active = event.value("active").toBool(false);
            const qreal sunk = event.value("sunk").toDouble(0.0);
            const qreal target = event.value("target").toDouble(-1.0);
            if ((active != m_swipeActive) || !qFuzzyCompare(sunk, m_swipeDockSunk) ||
                !qFuzzyCompare(target, m_swipeDockTarget))
            {
                m_swipeActive = active;
                m_swipeDockSunk = sunk;
                m_swipeDockTarget = target;
                emit swipeChanged();
            }
        }
        else if (name == "fullscreen-titlebar-hover")
        {
            const bool before = titlebarHovered();
            fullscreenTitlebarHovered = event.value("hovered").toBool(false);
            if (titlebarHovered() != before)
            {
                emit titlebarHoveredChanged();
            }
        }
    });

    compositor.open();
}

int Desktops::count() const
{
    return desktopCount;
}

int Desktops::current() const
{
    return currentDesktop;
}

qreal Desktops::screenWidth() const
{
    return width;
}

QString Desktops::screenName() const
{
    return targetScreenName;
}

void Desktops::setScreenName(const QString& name)
{
    if (targetScreenName != name)
    {
        targetScreenName = name;
        screenId = -1;
        fullscreenSpaceList.clear();
        hasFullscreenOnCurrent = false;
        hasAuthoritativeFullscreen = false;
        if (m_swipeActive || !qFuzzyIsNull(m_swipeDockSunk) || !qFuzzyCompare(m_swipeDockTarget, -1.0))
        {
            m_swipeActive = false;
            m_swipeDockSunk = 0.0;
            m_swipeDockTarget = -1.0;
            emit swipeChanged();
        }
        emit screenNameChanged();
        emit fullscreenStateChanged();
        emit changed();
        if (compositor.isConnected())
        {
            refresh();
            compositor.request("fullscreen-desktops/watch", {}, [](const QJsonObject&) {});
        }
    }
}

QVariantList Desktops::fullscreenSpaces() const
{
    return fullscreenSpaceList;
}

bool Desktops::currentHasFullscreen() const
{
    return hasFullscreenOnCurrent;
}

bool Desktops::authoritativeFullscreen() const
{
    return hasAuthoritativeFullscreen;
}

bool Desktops::swipeActive() const
{
    return m_swipeActive;
}

qreal Desktops::swipeDockSunk() const
{
    return m_swipeDockSunk;
}

qreal Desktops::swipeDockTarget() const
{
    return m_swipeDockTarget;
}

bool Desktops::titlebarHovered() const
{
    return fullscreenTitlebarHovered || clientTitlebarHovered;
}

void Desktops::onClientTitlebarHover(const QString& output, bool hovered)
{
    if (!targetScreenName.isEmpty() && !output.isEmpty() && (output != targetScreenName))
    {
        return;
    }
    const bool before = titlebarHovered();
    clientTitlebarHovered = hovered;
    if (titlebarHovered() != before)
    {
        emit titlebarHoveredChanged();
    }
}

void Desktops::startWatching()
{
    const QJsonObject wanted{{"events", QJsonArray{"wset-workspace-changed"}}};
    compositor.request("window-rules/events/watch", wanted, [](const QJsonObject&) {});
    compositor.request("fullscreen-desktops/watch", {}, [](const QJsonObject&) {});
    compositor.request("themed-decoration/watch", {}, [](const QJsonObject&) {});
    refresh();
}

void Desktops::refresh()
{
    compositor.request("window-rules/list-outputs", {}, [this](const QJsonObject& answer) {
        const QJsonArray screens = answer.value("list").toArray();
        if (screens.isEmpty())
        {
            return;
        }
        if (!targetScreenName.isEmpty())
        {
            for (const QJsonValue& value : screens)
            {
                const QJsonObject screen = value.toObject();
                if (screen.value("name").toString() == targetScreenName)
                {
                    takeScreen(screen);
                    return;
                }
            }
        }
        takeScreen(screens.first().toObject());
    });
}

void Desktops::takeScreen(const QJsonObject& screen)
{
    if (!targetScreenName.isEmpty())
    {
        const QString name = screen.value("name").toString();
        if (!name.isEmpty() && name != targetScreenName)
        {
            return;
        }
    }
    const int id = screen.value("id").toInt(-1);
    if ((screenId != -1) && (id != screenId))
    {
        return;
    }
    screenId = id;

    const QJsonObject place = screen.value("workspace").toObject();
    desktopCount = place.value("grid_width").toInt(1);
    currentDesktop = place.value("x").toInt(0);
    width = screen.value("geometry").toObject().value("width").toDouble();
    emit changed();
}

void Desktops::show(int index)
{
    if ((screenId == -1) || (index < 0) || (index >= desktopCount) || (index == currentDesktop))
    {
        return;
    }
    const QJsonObject where{{"x", index}, {"y", 0}, {"output-id", screenId}};
    compositor.request("vswitch/set-workspace", where, [](const QJsonObject&) {});
}

void Desktops::placeWindow(int id, qreal x, qreal y, qreal windowWidth, qreal windowHeight)
{
    const QJsonObject place{{"x", x}, {"y", y}, {"width", windowWidth}, {"height", windowHeight}};
    const QJsonObject wish{{"id", id}, {"geometry", place}};
    compositor.request("window-rules/configure-view", wish, [](const QJsonObject&) {});
}

void Desktops::closeWindow(int id)
{
    compositor.request("window-rules/close-view", QJsonObject{{"id", id}}, [](const QJsonObject&) {});
}

void Desktops::moveSpace(int from, int to)
{
    if ((screenId == -1) || (from == to) || (from < 0) || (to < 0) || (from >= desktopCount) || (to >= desktopCount))
    {
        return;
    }

    const QJsonObject wish{{"output-id", screenId}, {"from", from}, {"to", to}};
    compositor.request("fullscreen-desktops/move-space", wish, [this, from, to](const QJsonObject& answer) {
        if (answer.value("result").toString() == "ok")
        {
            QVariantList remapped;
            for (const QVariant& item : fullscreenSpaceList)
            {
                remapped.append(mapMoveColumn(item.toInt(), from, to));
            }
            fullscreenSpaceList = std::move(remapped);
            currentDesktop = mapMoveColumn(currentDesktop, from, to);
            emit changed();
        }
    });
}

void Desktops::setFullscreenBar(
    const QString& output, bool shown, qreal panelHeight, int durationMs, const QString& curve)
{
    const QJsonObject wish{
        {"output", output},
        {"shown", shown},
        {"panel_height", panelHeight},
        {"duration_ms", durationMs},
        {"curve", curve},
    };
    compositor.request("themed-decoration/set-fullscreen-bar", wish, [](const QJsonObject&) {});

    QDBusMessage sig = QDBusMessage::createSignal(QStringLiteral("/org/mavernix/Shell/FullscreenBar"),
        QStringLiteral("org.mavernix.Shell.FullscreenBar"), QStringLiteral("Changed"));
    sig << output << shown << int(std::round(panelHeight)) << durationMs << curve;
    QDBusConnection::sessionBus().send(sig);
}

void Desktops::closeGap(int index, int firstDesktop)
{
    if ((screenId == -1) || (width <= 0) || (index < firstDesktop) || (index >= desktopCount) || (desktopCount < 2))
    {
        return;
    }

    const QJsonObject removeWish{
        {"output-id", screenId},
        {"index", index},
        {"first-desktop", firstDesktop},
    };
    compositor.request(
        "fullscreen-desktops/remove-space", removeWish, [this, index, firstDesktop](const QJsonObject& answer) {
        if (answer.value("result").toString() == "ok")
        {
            emit gapClosed();
            return;
        }

        // Fallback if the compositor plugin is unavailable.
        const int first_to_move = std::max(index, firstDesktop + 1);
        const int shown = currentDesktop;

        compositor.request("window-rules/list-views", {}, [this, first_to_move, shown](const QJsonObject& viewsAnswer) {
            for (const QJsonValue& value : viewsAnswer.value("list").toArray())
            {
                const QJsonObject window = value.toObject();
                if ((window.value("role").toString() != "toplevel") || (window.value("output-id").toInt() != screenId))
                {
                    continue;
                }

                // A window belongs to the desktop its middle is on.
                QJsonObject place = window.value("geometry").toObject();
                const double middle = place.value("x").toDouble() + place.value("width").toDouble() / 2;
                const int desktop = shown + int(std::floor(middle / width));
                if (desktop < first_to_move)
                {
                    continue;
                }

                place["x"] = place.value("x").toDouble() - width;
                const QJsonObject wish{{"id", window.value("id").toInt()}, {"geometry", place}};
                compositor.request("window-rules/configure-view", wish, [](const QJsonObject&) {});
            }

            // Answers come in request order, so this one follows all the moves.
            const int shown_after = shown >= first_to_move ? shown - 1 : shown;
            const QJsonObject where{{"x", shown_after}, {"y", 0}, {"output-id", screenId}};
            compositor.request("vswitch/set-workspace", where, [this](const QJsonObject&) { emit gapClosed(); });
        });
    });
}

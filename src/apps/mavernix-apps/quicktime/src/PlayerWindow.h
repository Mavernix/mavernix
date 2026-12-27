#pragma once

#include "AquaWindow.h"

#include <QPointer>
#include <QTimer>
#include <QUrl>

class Controller;
class Engine;
class QActionGroup;
class QMenu;
class QVariantAnimation;

class PlayerWindow : public Aqua::Window {
    Q_OBJECT
public:
    static PlayerWindow *open(const QUrl &url);
    static void openLocation(QWidget *parent);
    static void showOpenPanel(QWidget *parent);
    static QList<PlayerWindow *> all();
    static PlayerWindow *active();
    static QStringList fileFilters();

    explicit PlayerWindow(const QUrl &url);
    ~PlayerWindow() override;

    Engine *engine() const { return m_engine; }
    QUrl url() const { return m_url; }
    void togglePlay();
    void applyDesign();

protected:
    bool eventFilter(QObject *o, QEvent *e) override;
    void closeEvent(QCloseEvent *e) override;
    void changeEvent(QEvent *e) override;
    void dragEnterEvent(QDragEnterEvent *e) override;
    void dropEvent(QDropEvent *e) override;

private:
    void buildMenus();
    void buildArea();
    void layoutArea();
    void fitToVideo(double scale);
    void resizeContent(const QSize &content);
    void poke();
    void fadeTo(qreal target);
    void setShown(qreal f);
    void rewind();
    void fastForward();
    void stopScanning();
    void seekBy(double seconds);
    void updateTitle();
    void rememberPosition();
    void fillTrackMenu(QMenu *menu, const QString &type);
    void copyFrame();
    void saveFrame();
    void showShareMenu(const QPoint &global);
    void setAudioOnly(bool on);
    void toggleFullScreen();

    QUrl m_url;
    Engine *m_engine = nullptr;
    QWidget *m_area = nullptr;
    QWidget *m_surface = nullptr;
    Controller *m_ctrl = nullptr;
    QWidget *m_placeholder = nullptr;
    QTimer m_hideTimer;
    QTimer m_scanTimer;
    QVariantAnimation *m_fade = nullptr;
    qreal m_shown = 1;
    double m_reverseRate = 0;
    int m_rotation = 0;
    bool m_flipH = false, m_flipV = false;
    bool m_fill = false;
    bool m_audioOnly = false;
    bool m_sized = false;
    bool m_resumeChecked = false;
    QPointF m_ctrlPos{-1, -1};
    double m_scale = 1;
};

class Inspector : public Aqua::Panel {
    Q_OBJECT
public:
    static Inspector *instance();
    void refresh();

private:
    Inspector();
    QWidget *m_body;
    QTimer m_timer;
};

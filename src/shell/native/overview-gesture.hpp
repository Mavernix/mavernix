// Receives 1:1 touchpad swipe progress for the window overview from the
// compositor's touchpad-gestures plugin over a runtime datagram socket.

#pragma once

#include <QObject>
#include <QSocketNotifier>
#include <QString>

class OverviewGesture : public QObject
{
    Q_OBJECT

  public:
    explicit OverviewGesture(QObject* parent = nullptr);
    ~OverviewGesture() override;

    Q_INVOKABLE void setOpen(bool open);

  signals:
    void gestureStarted();
    void gestureUpdated(double progress);
    void gestureEnded(bool commit);

  private slots:
    void onReadyRead();

  private:
    int sock_fd = -1;
    QSocketNotifier* notifier = nullptr;
    QString socket_path;
    QString open_flag_path;
};

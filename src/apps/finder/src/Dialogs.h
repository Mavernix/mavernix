#pragma once

#include "Alert.h"

#include <QDialog>
#include <QImage>
#include <QPixmap>
#include <QRectF>
#include <QWidget>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QTimer;
class QVariantAnimation;

class QuickLook : public QWidget {
    Q_OBJECT
public:
    explicit QuickLook(QWidget *parent);
    void showPath(const QString &path, const QRect &sourceIconRect = QRect(), const QPixmap &sourceIcon = QPixmap());
    void closeAnimated(const QRect &targetIconRect = QRect());
    void syncToParent();
    bool isOpen() const { return isVisible() && m_animMode != Closing; }
    QString path() const { return m_path; }

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void hideEvent(QHideEvent *e) override;
    void leaveEvent(QEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;

private:
    enum AnimMode { Idle, Opening, Closing, Resizing };

    QRect availableBounds() const;
    QRect fitPanelRect(const QSize &want, const QPoint &preferredCenter, bool usePreferred) const;
    QRect contentRect(const QRect &panel) const;
    QRect openRect(const QRect &panel) const;
    QRectF controlsRect(const QRect &panel) const;
    QRect iconPreviewRect(const QRect &panel) const;
    bool isIconOnlyPreview() const;
    bool showsControls() const;
    void applyMaskFor(const QRectF &r);
    void clearMaskForTransition();
    QRect paddedRect(const QRectF &r) const;
    void updateTextGeometry();
    void startAnim(AnimMode mode, int durationMs, bool easeIn);
    void paintPanel(QPainter &p, const QRect &panel, bool drawTextSnap, const QPoint &backdropOrigin = QPoint(-1, -1));
    QPixmap renderPanelSnapshot(const QRect &panel);
    void captureBackdrop();

    QString m_path;
    QImage m_image;
    class MediaPreview *m_media = nullptr;
    QImage m_art;
    bool m_isMedia = false;
    bool m_isVideo = false;
    bool m_sizedToVideo = false;
    bool m_scrubbing = false;
    bool m_volumeDragging = false;
    bool m_hover = false;
    QPlainTextEdit *m_text;
    bool m_hasText = false;
    bool m_closePressed = false;
    QPoint m_pressPos;
    QPoint m_dragPanelOrigin;
    bool m_dragArmed = false;

    QRect m_panelRect;
    QRect m_lastDrawRect;
    bool m_hasMask = false;
    QRectF m_animFrom;
    QRectF m_animTo;
    QRect m_sourceRect;
    QPixmap m_sourceIcon;
    QPixmap m_panelSnap;
    QPixmap m_textSnap;
    QPixmap m_backdrop;
    QString m_cachedIconPath;
    QSize m_cachedIconSize;
    QPixmap m_cachedIcon;
    qreal m_animProgress = 1.0;
    AnimMode m_animMode = Idle;
    QVariantAnimation *m_anim = nullptr;
    QTimer *m_maskTimer = nullptr;
};

class InfoDialog : public MacDialog {
    Q_OBJECT
public:
    InfoDialog(const QString &path, QWidget *parent);

private:
    void rename();
    QString m_path;
    QLineEdit *m_name;
};

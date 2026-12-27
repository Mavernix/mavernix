#pragma once

#include "AquaWindow.h"

#include <QColor>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QSlider;
class QStackedWidget;
namespace Aqua {
class SearchField;
class Segmented;
}

class FontsPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static FontsPanel *instance();
    void sync();

private:
    FontsPanel();
    void fillFamilies();
    void fillFaces();
    void apply();

    QListWidget *m_collections, *m_families, *m_faces, *m_sizes;
    QLineEdit *m_sizeField;
    Aqua::SearchField *m_search;
    bool m_syncing = false;
};

class CrayonBox : public QWidget {
    Q_OBJECT
public:
    explicit CrayonBox(QWidget *parent = nullptr);
    void setColor(const QColor &c);
    QSize sizeHint() const override { return QSize(264, 214); }

signals:
    void picked(const QColor &c);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    QRectF crayonRect(int i) const;
    int crayonAt(const QPointF &p) const;
    int m_selected = -1, m_hover = -1;
};

class ColorWheel : public QWidget {
    Q_OBJECT
public:
    explicit ColorWheel(QWidget *parent = nullptr);
    void setColor(const QColor &c);
    QColor color() const { return QColor::fromHsvF(m_h, m_s, m_v); }
    QSize sizeHint() const override { return QSize(220, 200); }

signals:
    void picked(const QColor &c);

protected:
    void paintEvent(QPaintEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void resizeEvent(QResizeEvent *e) override;

private:
    QRectF disc() const;
    void pick(const QPointF &p);
    QImage m_wheel;
    float m_h = 0, m_s = 0, m_v = 0;
};

class ColorsPanel : public Aqua::Panel {
    Q_OBJECT
public:
    static ColorsPanel *instance();
    void setColor(const QColor &c);

private:
    ColorsPanel();
    void choose(const QColor &c, bool apply);
    QWidget *m_well;
    Aqua::Segmented *m_modes;
    QStackedWidget *m_pages;
    ColorWheel *m_wheel;
    CrayonBox *m_crayons;
    QSlider *m_bright;
    QColor m_color = Qt::black;
};

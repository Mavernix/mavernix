#pragma once

#include <QPointer>
#include <QProxyStyle>
#include <QSet>
#include <QTimer>

namespace Aqua {
class Style : public QProxyStyle {
    Q_OBJECT
public:
    Style();

    QPalette standardPalette() const override;
    void polish(QWidget *w) override;
    void unpolish(QWidget *w) override;
    void polish(QPalette &pal) override;
    void polish(QApplication *app) override;

    int pixelMetric(PixelMetric m, const QStyleOption *opt = nullptr, const QWidget *w = nullptr) const override;
    int styleHint(StyleHint h, const QStyleOption *opt = nullptr, const QWidget *w = nullptr,
                  QStyleHintReturn *ret = nullptr) const override;
    QSize sizeFromContents(ContentsType t, const QStyleOption *opt, const QSize &size, const QWidget *w) const override;
    QRect subElementRect(SubElement e, const QStyleOption *opt, const QWidget *w) const override;
    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc, const QWidget *w) const override;
    SubControl hitTestComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, const QPoint &pt,
                                     const QWidget *w) const override;

    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w = nullptr) const override;
    void drawControl(ControlElement ce, const QStyleOption *opt, QPainter *p, const QWidget *w = nullptr) const override;
    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p,
                            const QWidget *w = nullptr) const override;

protected:
    bool eventFilter(QObject *o, QEvent *e) override;

private:
    void tick();
    void drawScrollBar(const QStyleOptionComplex *opt, QPainter *p, const QWidget *w) const;
    void drawCheck(const QStyleOption *opt, QPainter *p, bool radio) const;

    QTimer m_timer;
    QSet<QWidget *> m_animated;
    qint64 m_phaseStart = 0;
};

void install();
void applyPalette();
qreal phase(qreal periodMs);
}

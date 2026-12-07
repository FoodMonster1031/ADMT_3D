#include "LegendWidget.h"
#include <QPainter>
#include <cmath>

LegendWidget::LegendWidget(QWidget *parent) : QWidget(parent), m_title(tr("Value"))
{
    setMinimumHeight(160);
}

void LegendWidget::setColorMap(const ColorMap &cmap) { m_cmap = cmap; update(); }
void LegendWidget::setTitle(const QString &title) { m_title = title; update(); }

void LegendWidget::setMarker(bool enabled, double value)
{
    m_markerOn = enabled;
    m_marker = value;
    update();
}

void LegendWidget::setBand(bool enabled, double lo, double hi)
{
    m_bandOn = enabled;
    m_bandLo = lo;
    m_bandHi = hi;
    update();
}

void LegendWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRect r = rect().adjusted(8, 34, -8, -10);  // room for title + top tick label
    p.setPen(palette().color(QPalette::WindowText));
    p.drawText(QRect(0, 2, width(), 20), Qt::AlignCenter, m_title);

    const QRect bar(r.left(), r.top(), 24, r.height());
    QLinearGradient g(bar.bottomLeft(), bar.topLeft());
    for (int i = 0; i <= 256; ++i)  // fine steps keep the Classes scale's edges sharp
        g.setColorAt(i / 256.0, m_cmap.mapNormalized(i / 256.0));
    p.fillRect(bar, g);
    p.drawRect(bar);

    auto yOf = [&](double v) { return bar.bottom() - int(m_cmap.normalize(v) * bar.height()); };
    if (m_cmap.scale() == ColorMap::Log) {  // unlabelled minor ticks 2..9 inside each decade
        const QVector<double> major = m_cmap.ticks();
        for (double d : major)
            for (int m = 2; m <= 9; ++m)
                for (double v : {d * m, d * m / 10.0})
                    if (v > m_cmap.minValue() && v < m_cmap.maxValue())
                        p.drawLine(bar.right(), yOf(v), bar.right() + 3, yOf(v));
    }
    for (double v : m_cmap.ticks()) {
        const int y = yOf(v);
        p.drawLine(bar.right(), y, bar.right() + 6, y);
        p.drawText(QRect(bar.right() + 9, y - 8, r.width() - bar.width() - 9, 16),
                   Qt::AlignLeft | Qt::AlignVCenter, ColorMap::formatValue(v));
    }
    if (m_bandOn) {
        const bool openLo = std::isinf(m_bandLo) && m_bandLo < 0, openHi = std::isinf(m_bandHi) && m_bandHi > 0;
        const int yLo = openLo ? bar.bottom() : bar.bottom() - int(m_cmap.normalize(m_bandLo) * bar.height());
        const int yHi = openHi ? bar.top() : bar.bottom() - int(m_cmap.normalize(m_bandHi) * bar.height());
        const QColor shade = palette().color(QPalette::Window).lightness() < 128 ? QColor(10, 12, 15, 170)
                                                                                 : QColor(255, 255, 255, 190);
        p.setPen(Qt::NoPen);
        p.setBrush(shade);
        if (yLo < bar.bottom())
            p.drawRect(QRect(QPoint(bar.left(), yLo), bar.bottomRight()));
        if (yHi > bar.top())
            p.drawRect(QRect(bar.topLeft(), QPoint(bar.right(), yHi)));
        p.setPen(QPen(palette().color(QPalette::Highlight), 2));
        if (!openLo)
            p.drawLine(bar.left() - 4, yLo, bar.right() + 4, yLo);
        if (!openHi)
            p.drawLine(bar.left() - 4, yHi, bar.right() + 4, yHi);
        p.setPen(palette().color(QPalette::WindowText));
        p.setBrush(Qt::NoBrush);
    }
    if (m_markerOn) {
        const int y = bar.bottom() - int(m_cmap.normalize(m_marker) * bar.height());
        p.setPen(QPen(Qt::white, 2));
        p.drawLine(bar.left() - 4, y, bar.right() + 4, y);
        p.setPen(QPen(Qt::black, 1));
        p.drawLine(bar.left() - 4, y + 2, bar.right() + 4, y + 2);
    }
}

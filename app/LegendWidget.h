#ifndef ADMT_LEGENDWIDGET_H
#define ADMT_LEGENDWIDGET_H

#include "ColorMap.h"
#include <QWidget>

// Vertical colour bar with value labels and an optional threshold marker.
class LegendWidget : public QWidget
{
    Q_OBJECT
public:
    explicit LegendWidget(QWidget *parent = nullptr);
    void setColorMap(const ColorMap &cmap);
    void setTitle(const QString &title);
    QString title() const { return m_title; }
    void setMarker(bool enabled, double value);
    // Shade the bar outside lo..hi (data units; +-inf = open end).
    void setBand(bool enabled, double lo, double hi);
    QSize sizeHint() const override { return QSize(160, 220); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    ColorMap m_cmap;
    QString m_title;
    bool m_markerOn = false;
    double m_marker = 0.0;
    bool m_bandOn = false;
    double m_bandLo = 0.0, m_bandHi = 0.0;
};

#endif

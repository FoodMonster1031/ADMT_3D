#ifndef ADMT_COLORMAP_H
#define ADMT_COLORMAP_H

#include <QColor>
#include <QStringList>
#include <QVector>

class ColorMap
{
public:
    enum Type { Jet = 0, Viridis, Grayscale, WaterBlue };
    // Linear:     equal value steps get equal colour steps.
    // Log:        each decade gets an equal share (data spanning e.g. 0.0001 .. 200);
    //             values <= 0 clamp to the bottom of the scale.
    // EqualCount: each colour covers the same number of readings (histogram
    //             equalisation, needs setDistribution(); falls back to suggestScale()).
    // Classes:    one solid colour per class between user breaks (setClassBreaks()).
    enum Scale { Linear = 0, Log, EqualCount, Classes };

    ColorMap(Type type = Jet, double minValue = 0.0, double maxValue = 1.0);

    void setType(Type t) { m_type = t; }
    void setRange(double minValue, double maxValue);
    void setScale(Scale s) { m_scale = s; }
    Type type() const { return m_type; }
    Scale scale() const { return m_scale; }
    double minValue() const { return m_min; }
    double maxValue() const { return m_max; }
    // True when value boundaries are best placed in log10 space (iso / band surfaces).
    bool usesLogSpace() const;

    // Equal-count: the readings the colours are spread over (NaN ignored).
    void setDistribution(const QVector<double> &values);
    bool hasDistribution() const { return m_quantiles.size() >= 2; }

    // Classes: interior class edges in data units; sorted, duplicates / NaN removed.
    // Breaks outside the colour range are ignored.
    void setClassBreaks(const QVector<double> &breaks);
    QVector<double> classBreaks() const { return m_breaks; }
    int classCount() const;              // classes inside the current range (>= 1)
    int classIndex(double v) const;      // 0 .. classCount()-1; a break belongs to the class above
    static QVector<double> defaultClassBreaks();  // 1, 10, 100 ohm-m
    // "1, 10, 100" (commas, semicolons or spaces) -> sorted unique breaks; false if empty or invalid.
    static bool parseBreaks(const QString &text, QVector<double> *out);
    static QString formatBreaks(const QVector<double> &breaks);

    double normalize(double v) const;  // 0..1, clamped
    QColor map(double v) const;
    QColor mapNormalized(double t) const;
    double valueAt(double t) const;    // inverse of normalize, t in 0..1
    QVector<double> ticks() const;     // legend tick values, ascending

    static QStringList names();
    static QStringList scaleNames();
    // Log if the range is positive and spans >= 3 decades.
    static Scale suggestScale(double minValue, double maxValue);
    // Compact label with `digits` significant digits (0.00045, 12.3, 198).
    static QString formatValue(double v, int digits = 3);

private:
    double logMin() const;  // positive lower bound used by the log scale
    Scale effectiveScale() const;  // EqualCount without data -> Linear / Log
    double normalizeBasic(double v, Scale s) const;  // Linear / Log
    double valueAtBasic(double t, Scale s) const;
    double cdf(double v) const;        // equal-count: fraction of readings <= v (interpolated)
    double inverseCdf(double p) const;
    void updateEdges();                // m_edges = min, breaks inside the range, max

    Type m_type;
    Scale m_scale = Linear;
    double m_min;
    double m_max;
    QVector<double> m_quantiles;  // equal-count lookup table, ascending
    QVector<double> m_breaks;
    QVector<double> m_edges;      // cached class edges (normalize() runs per vertex)
};

#endif

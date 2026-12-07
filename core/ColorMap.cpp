#include "ColorMap.h"
#include <QLocale>
#include <QRegularExpression>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace {

struct Stop { double t; int r, g, b; };

QColor interpolateStops(const Stop *stops, int n, double t)
{
    if (t <= stops[0].t)
        return QColor(stops[0].r, stops[0].g, stops[0].b);
    for (int i = 1; i < n; ++i) {
        if (t <= stops[i].t) {
            const Stop &a = stops[i - 1];
            const Stop &b = stops[i];
            const double u = (t - a.t) / (b.t - a.t);
            return QColor(qRound(a.r + u * (b.r - a.r)), qRound(a.g + u * (b.g - a.g)), qRound(a.b + u * (b.b - a.b)));
        }
    }
    const Stop &l = stops[n - 1];
    return QColor(l.r, l.g, l.b);
}

const Stop kViridis[] = {
    {0.000, 68, 1, 84},   {0.125, 71, 44, 122}, {0.250, 59, 81, 139},
    {0.375, 44, 113, 142}, {0.500, 33, 144, 141}, {0.625, 39, 173, 129},
    {0.750, 92, 200, 99},  {0.875, 170, 220, 50}, {1.000, 253, 231, 37},
};

// Low potential (water-bearing) = deep blue, high = sandy/brown.
const Stop kWater[] = {
    {0.0, 8, 29, 88}, {0.25, 34, 94, 168}, {0.5, 65, 182, 196},
    {0.75, 237, 218, 160}, {1.0, 140, 81, 10},
};

QColor jet(double t)
{
    auto ch = [](double v) { return qBound(0, qRound(255.0 * qBound(0.0, v, 1.0)), 255); };
    const double r = 1.5 - std::fabs(4.0 * t - 3.0);
    const double g = 1.5 - std::fabs(4.0 * t - 2.0);
    const double b = 1.5 - std::fabs(4.0 * t - 1.0);
    return QColor(ch(r), ch(g), ch(b));
}

bool isFinite(double v) { return !std::isnan(v) && !std::isinf(v); }

QVector<double> sortedUnique(QVector<double> v)
{
    QVector<double> out;
    for (double x : v)
        if (isFinite(x))
            out << x;
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
    return out;
}

const int kEqualCountSteps = 256;  // resolution of the equal-count lookup table

} // namespace

ColorMap::ColorMap(Type type, double minValue, double maxValue)
    : m_type(type), m_min(0), m_max(1), m_breaks(defaultClassBreaks())
{
    setRange(minValue, maxValue);
}

void ColorMap::setRange(double minValue, double maxValue)
{
    m_min = qMin(minValue, maxValue);
    m_max = qMax(minValue, maxValue);
    updateEdges();
}

double ColorMap::logMin() const
{
    if (m_min > 0.0)
        return m_min;
    return m_max > 0.0 ? m_max * 1e-6 : 1e-6;
}

// ---------------------------------------------------------------- equal-count

void ColorMap::setDistribution(const QVector<double> &values)
{
    QVector<double> v;
    v.reserve(values.size());
    for (double x : values)
        if (isFinite(x))
            v << x;
    std::sort(v.begin(), v.end());
    m_quantiles.clear();
    if (v.size() < 2 || v.first() == v.last())
        return;  // no spread: equal-count is undefined
    const int k = qMin(kEqualCountSteps, v.size() - 1);
    m_quantiles.reserve(k + 1);
    for (int j = 0; j <= k; ++j) {
        const double pos = double(j) * (v.size() - 1) / k;
        const int i0 = int(std::floor(pos));
        const int i1 = qMin(i0 + 1, v.size() - 1);
        m_quantiles << v[i0] + (pos - i0) * (v[i1] - v[i0]);
    }
}

double ColorMap::cdf(double v) const
{
    const QVector<double> &q = m_quantiles;
    if (v <= q.first())
        return 0.0;
    if (v >= q.last())
        return 1.0;
    const int j = int(std::upper_bound(q.begin(), q.end(), v) - q.begin()) - 1;  // q[j] <= v < q[j+1]
    return (j + (v - q[j]) / (q[j + 1] - q[j])) / (q.size() - 1);
}

double ColorMap::inverseCdf(double p) const
{
    const QVector<double> &q = m_quantiles;
    const int k = q.size() - 1;
    const double x = qBound(0.0, p, 1.0) * k;
    const int j = qMin(k - 1, int(std::floor(x)));
    return q[j] + (x - j) * (q[j + 1] - q[j]);
}

ColorMap::Scale ColorMap::effectiveScale() const
{
    if (m_scale == EqualCount && !(hasDistribution() && cdf(m_max) - cdf(m_min) > 1e-12))
        return suggestScale(m_min, m_max);  // no readings inside the range to spread
    return m_scale;
}

bool ColorMap::usesLogSpace() const
{
    switch (effectiveScale()) {
    case Log:
        return true;
    case EqualCount:
    case Classes:
        return suggestScale(m_min, m_max) == Log;
    default:
        return false;
    }
}

// ---------------------------------------------------------------- classes

QVector<double> ColorMap::defaultClassBreaks()
{
    return QVector<double>() << 1.0 << 10.0 << 100.0;
}

void ColorMap::setClassBreaks(const QVector<double> &breaks)
{
    m_breaks = sortedUnique(breaks);
    updateEdges();
}

void ColorMap::updateEdges()
{
    m_edges.clear();
    m_edges << m_min;
    for (double b : m_breaks)
        if (b > m_min && b < m_max)
            m_edges << b;
    m_edges << m_max;
}

int ColorMap::classCount() const { return qMax(1, m_edges.size() - 1); }

int ColorMap::classIndex(double v) const
{
    int i = 0;
    for (int k = 1; k < m_edges.size() - 1; ++k)
        if (v >= m_edges[k])
            i = k;
    return i;
}

bool ColorMap::parseBreaks(const QString &text, QVector<double> *out)
{
    static const QRegularExpression sep(QStringLiteral("[,;\\s]+"));
    const QStringList parts = text.split(sep, QString::SkipEmptyParts);
    if (parts.isEmpty())
        return false;
    QVector<double> v;
    for (const QString &p : parts) {
        bool ok = false;
        const double d = QLocale::c().toDouble(p, &ok);
        if (!ok || !isFinite(d))
            return false;
        v << d;
    }
    *out = sortedUnique(v);
    return true;
}

QString ColorMap::formatBreaks(const QVector<double> &breaks)
{
    QStringList parts;
    for (double b : breaks)
        parts << formatValue(b, 6);
    return parts.join(QStringLiteral(", "));
}

// ---------------------------------------------------------------- mapping

double ColorMap::normalizeBasic(double v, Scale s) const
{
    if (s == Log) {
        const double lo = std::log10(logMin());
        const double hi = std::log10(qMax(m_max, logMin()));
        if (hi - lo <= 0.0)
            return 0.5;
        if (v <= 0.0)
            return 0.0;
        return qBound(0.0, (std::log10(v) - lo) / (hi - lo), 1.0);
    }
    const double span = m_max - m_min;
    if (span <= 0.0)
        return 0.5;
    return qBound(0.0, (v - m_min) / span, 1.0);
}

double ColorMap::valueAtBasic(double t, Scale s) const
{
    if (s == Log) {
        const double lo = std::log10(logMin());
        const double hi = std::log10(qMax(m_max, logMin()));
        return std::pow(10.0, lo + t * (hi - lo));
    }
    return m_min + t * (m_max - m_min);
}

double ColorMap::normalize(double v) const
{
    if (std::isnan(v))
        return 0.0;
    const Scale s = effectiveScale();
    if (s == EqualCount) {
        const double c0 = cdf(m_min), c1 = cdf(m_max);
        return qBound(0.0, (cdf(qBound(m_min, v, m_max)) - c0) / (c1 - c0), 1.0);
    }
    if (s == Classes) {
        if (!(m_max > m_min))
            return 0.5;
        // Each class gets an equal share of t; inside a class t runs linearly (log10 for
        // positive edges) so the filter sliders still move smoothly through the values.
        const int n = classCount();
        const int i = classIndex(v);
        const double a = m_edges[i], b = m_edges[i + 1];
        const double x = qBound(a, v, b);
        const double f = a > 0.0 ? (std::log10(x) - std::log10(a)) / (std::log10(b) - std::log10(a))
                                 : (x - a) / (b - a);
        return qBound(0.0, (i + f) / n, 1.0);
    }
    return normalizeBasic(v, s);
}

QColor ColorMap::map(double v) const { return mapNormalized(normalize(v)); }

QColor ColorMap::mapNormalized(double t) const
{
    t = qBound(0.0, t, 1.0);
    if (m_scale == Classes) {
        // one solid colour per class, spread over the whole palette
        const int n = classCount();
        const int i = qMin(n - 1, int(std::floor(t * n + 1e-9)));
        t = n > 1 ? double(i) / (n - 1) : 0.5;
    }
    switch (m_type) {
    case Viridis:
        return interpolateStops(kViridis, int(sizeof(kViridis) / sizeof(Stop)), t);
    case Grayscale: {
        const int g = qRound(255.0 * t);
        return QColor(g, g, g);
    }
    case WaterBlue:
        return interpolateStops(kWater, int(sizeof(kWater) / sizeof(Stop)), t);
    case Jet:
    default:
        return jet(t);
    }
}

double ColorMap::valueAt(double t) const
{
    t = qBound(0.0, t, 1.0);
    const Scale s = effectiveScale();
    if (s == EqualCount) {
        if (t <= 0.0)
            return m_min;
        if (t >= 1.0)
            return m_max;
        const double c0 = cdf(m_min), c1 = cdf(m_max);
        return qBound(m_min, inverseCdf(c0 + t * (c1 - c0)), m_max);
    }
    if (s == Classes) {
        if (!(m_max > m_min))
            return m_min;
        const int n = classCount();
        const double x = t * n;
        const int i = qMin(n - 1, int(std::floor(x)));
        const double f = x - i;
        const double a = m_edges[i], b = m_edges[i + 1];
        if (a > 0.0)
            return std::pow(10.0, std::log10(a) + f * (std::log10(b) - std::log10(a)));
        return a + f * (b - a);
    }
    return valueAtBasic(t, s);
}

QVector<double> ColorMap::ticks() const
{
    const Scale s = effectiveScale();
    if (s == Classes)
        return m_edges;  // class edges
    QVector<double> out;
    if (s == Log) {
        const double lo = std::log10(logMin()), hi = std::log10(qMax(m_max, logMin()));
        const double eps = 1e-9;
        for (int k = int(std::ceil(lo - eps)); k <= int(std::floor(hi + eps)); ++k)
            out << std::pow(10.0, k);
        if (out.size() >= 2)
            return out;
        out.clear();  // fewer than two decades inside: fall through to even steps
    }
    const int n = 5;
    for (int i = 0; i <= n; ++i)
        out << valueAt(double(i) / n);
    return out;
}

ColorMap::Scale ColorMap::suggestScale(double minValue, double maxValue)
{
    return (minValue > 0.0 && maxValue / minValue >= 1000.0) ? Log : Linear;
}

QString ColorMap::formatValue(double v, int digits)
{
    if (v == 0.0)
        return QStringLiteral("0");
    return QString::number(v, 'g', digits);
}

QStringList ColorMap::scaleNames()
{
    return QStringList() << QStringLiteral("Linear") << QStringLiteral("Logarithmic")
                         << QStringLiteral("Equal-count") << QStringLiteral("Classes");
}

QStringList ColorMap::names()
{
    return QStringList() << QStringLiteral("Jet") << QStringLiteral("Viridis")
                         << QStringLiteral("Grayscale") << QStringLiteral("Water (blue=low)");
}

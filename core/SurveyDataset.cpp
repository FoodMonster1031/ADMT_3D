#include "SurveyDataset.h"
#include <QSet>
#include <algorithm>
#include <limits>

void SurveyDataset::add(const SurveyPoint &p) { m_points.append(p); }
void SurveyDataset::append(const SurveyDataset &other)
{
    if (m_points.isEmpty())
        setValueInfo(other.m_valueName, other.m_valueUnit);
    m_points += other.m_points;
}

void SurveyDataset::clear()
{
    m_points.clear();
    setValueInfo(QStringLiteral("Value"), QString());
}

void SurveyDataset::setValueInfo(const QString &name, const QString &unit)
{
    m_valueName = name;
    m_valueUnit = unit;
}

QString SurveyDataset::valueLabel() const
{
    return m_valueUnit.isEmpty() ? m_valueName : QStringLiteral("%1 (%2)").arg(m_valueName, m_valueUnit);
}

Bounds SurveyDataset::bounds() const
{
    Bounds b;
    if (m_points.isEmpty())
        return b;
    const SurveyPoint &f = m_points.first();
    b.minX = b.maxX = f.x;
    b.minY = b.maxY = f.y;
    b.minDepth = b.maxDepth = f.depth;
    for (const SurveyPoint &p : m_points) {
        b.minX = std::min(b.minX, p.x);
        b.maxX = std::max(b.maxX, p.x);
        b.minY = std::min(b.minY, p.y);
        b.maxY = std::max(b.maxY, p.y);
        b.minDepth = std::min(b.minDepth, p.depth);
        b.maxDepth = std::max(b.maxDepth, p.depth);
    }
    b.valid = true;
    return b;
}

double SurveyDataset::minValue() const
{
    double m = std::numeric_limits<double>::max();
    for (const SurveyPoint &p : m_points)
        m = std::min(m, p.value);
    return m_points.isEmpty() ? 0.0 : m;
}

double SurveyDataset::maxValue() const
{
    double m = std::numeric_limits<double>::lowest();
    for (const SurveyPoint &p : m_points)
        m = std::max(m, p.value);
    return m_points.isEmpty() ? 0.0 : m;
}

QStringList SurveyDataset::lineIds() const
{
    QSet<QString> ids;
    for (const SurveyPoint &p : m_points)
        ids.insert(p.lineId);
    QStringList list = ids.toList();
    list.sort();
    return list;
}

QVector<SurveyPoint> SurveyDataset::pointsForLine(const QString &lineId) const
{
    QVector<SurveyPoint> out;
    for (const SurveyPoint &p : m_points)
        if (p.lineId == lineId)
            out.append(p);
    return out;
}

double SurveyDataset::valuePercentile(double p) const
{
    if (m_points.isEmpty())
        return 0.0;
    QVector<double> v;
    v.reserve(m_points.size());
    for (const SurveyPoint &pt : m_points)
        v << pt.value;
    std::sort(v.begin(), v.end());
    const double pos = qBound(0.0, p, 100.0) / 100.0 * (v.size() - 1);
    const int lo = int(pos);
    const int hi = qMin(lo + 1, v.size() - 1);
    return v[lo] + (v[hi] - v[lo]) * (pos - lo);
}

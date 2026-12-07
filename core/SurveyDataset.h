#ifndef ADMT_SURVEYDATASET_H
#define ADMT_SURVEYDATASET_H

#include "SurveyPoint.h"
#include <QStringList>
#include <QVector>

struct Bounds
{
    double minX = 0, maxX = 0;
    double minY = 0, maxY = 0;
    double minDepth = 0, maxDepth = 0;
    bool valid = false;

    double sizeX() const { return maxX - minX; }
    double sizeY() const { return maxY - minY; }
    double sizeDepth() const { return maxDepth - minDepth; }
};

class SurveyDataset
{
public:
    void add(const SurveyPoint &p);
    void append(const SurveyDataset &other);
    void clear();

    int size() const { return m_points.size(); }
    bool isEmpty() const { return m_points.isEmpty(); }
    const SurveyPoint &at(int i) const { return m_points.at(i); }
    const QVector<SurveyPoint> &points() const { return m_points; }

    Bounds bounds() const;
    double minValue() const;
    double maxValue() const;
    // p in 0..100, linear interpolation between sorted values; 0 if empty.
    double valuePercentile(double p) const;
    QStringList lineIds() const;  // sorted, unique
    QVector<SurveyPoint> pointsForLine(const QString &lineId) const;

    // What the measured value is, e.g. ("Resistivity", "Ω·m") or ("Potential", "mV").
    void setValueInfo(const QString &name, const QString &unit);
    QString valueName() const { return m_valueName; }
    QString valueUnit() const { return m_valueUnit; }
    QString valueLabel() const;  // "Resistivity (Ω·m)"

private:
    QVector<SurveyPoint> m_points;
    QString m_valueName = QStringLiteral("Value");
    QString m_valueUnit;
};

#endif

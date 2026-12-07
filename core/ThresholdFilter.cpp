#include "ThresholdFilter.h"
#include <cmath>

bool ThresholdFilter::passes(double v, double threshold, Mode mode)
{
    if (std::isnan(v))
        return false;
    switch (mode) {
    case Below: return v <= threshold;
    case Above: return v >= threshold;
    case All:
    default: return true;
    }
}

QVector<int> ThresholdFilter::filterPoints(const SurveyDataset &data, double threshold, Mode mode)
{
    QVector<int> out;
    for (int i = 0; i < data.size(); ++i)
        if (passes(data.at(i).value, threshold, mode))
            out.append(i);
    return out;
}

QVector<int> ThresholdFilter::filterVoxels(const VoxelGrid &grid, double threshold, Mode mode)
{
    QVector<int> out;
    for (int i = 0; i < grid.count(); ++i)
        if (passes(grid.valueAt(i), threshold, mode))
            out.append(i);
    return out;
}

bool ThresholdFilter::inBand(double v, double lo, double hi)
{
    return !std::isnan(v) && v >= lo && v <= hi;
}

QVector<int> ThresholdFilter::filterPoints(const SurveyDataset &data, double lo, double hi)
{
    QVector<int> out;
    for (int i = 0; i < data.size(); ++i)
        if (inBand(data.at(i).value, lo, hi))
            out.append(i);
    return out;
}

QVector<int> ThresholdFilter::filterVoxels(const VoxelGrid &grid, double lo, double hi)
{
    QVector<int> out;
    for (int i = 0; i < grid.count(); ++i)
        if (inBand(grid.valueAt(i), lo, hi))
            out.append(i);
    return out;
}

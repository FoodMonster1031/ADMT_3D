#ifndef ADMT_THRESHOLDFILTER_H
#define ADMT_THRESHOLDFILTER_H

#include "SurveyDataset.h"
#include "VoxelGrid.h"
#include <QVector>

class ThresholdFilter
{
public:
    enum Mode { All, Below, Above };

    static bool passes(double v, double threshold, Mode mode);  // NaN never passes
    static QVector<int> filterPoints(const SurveyDataset &data, double threshold, Mode mode);
    static QVector<int> filterVoxels(const VoxelGrid &grid, double threshold, Mode mode);

    // Value band lo <= v <= hi (inclusive). Use -inf / +inf for an open end. NaN never passes.
    static bool inBand(double v, double lo, double hi);
    static QVector<int> filterPoints(const SurveyDataset &data, double lo, double hi);
    static QVector<int> filterVoxels(const VoxelGrid &grid, double lo, double hi);
};

#endif

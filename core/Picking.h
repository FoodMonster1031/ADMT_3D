#ifndef ADMT_PICKING_H
#define ADMT_PICKING_H

#include "SceneBuilder.h"
#include "VoxelGrid.h"
#include <QVector3D>
#include <limits>

struct PickResult
{
    bool hit = false;
    QVector3D survey;   // (x, y, depth)
    float value = 0.0f;
};

// Mouse probe: finds the first visible point of the interpolated volume along a
// render-space ray (the solid block, honouring the cut-away; NaN is transparent).
class Picking
{
public:
    // bandLo / bandHi: values outside are see-through (filter in "hide" mode).
    static PickResult pickVolume(const VoxelGrid &grid, const BlockCut &cut, const WorldTransform &xf,
                                 const QVector3D &origin, const QVector3D &dir,
                                 double bandLo = -std::numeric_limits<double>::infinity(),
                                 double bandHi = std::numeric_limits<double>::infinity());
    // Where a render-space ray meets the level plane at `elevation` (m): survey x / y.
    // False if the ray runs level or away from it.
    static bool pickGround(const QVector3D &origin, const QVector3D &dir, const WorldTransform &xf,
                           double elevation, double *x, double *y);
};

#endif

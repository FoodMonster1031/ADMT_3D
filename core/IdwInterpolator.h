#ifndef ADMT_IDWINTERPOLATOR_H
#define ADMT_IDWINTERPOLATOR_H

#include "SurveyDataset.h"
#include "VoxelGrid.h"

struct IdwParams
{
    double power = 2.0;
    double radius = 0.0;     // 0 = unlimited search radius (metres, after scaling)
    int maxNeighbors = 12;   // 0 = use all samples
    double depthScale = 1.0; // anisotropy: depth differences multiplied by this
};

// Inverse-distance-weighted interpolation of scattered survey samples.
// Coordinates: (x, y, depth) in metres.
class IdwInterpolator
{
public:
    explicit IdwInterpolator(const SurveyDataset &data, const IdwParams &params = IdwParams());

    // Returns false (and leaves *out untouched) if no sample is in range.
    bool interpolate(double x, double y, double depth, double *out) const;

    // Fill a grid spanning the dataset bounds; cells with no data are NaN.
    VoxelGrid buildGrid(int nx, int ny, int nz) const;

    const IdwParams &params() const { return m_params; }

private:
    struct Sample { double x, y, z, v; };
    QVector<Sample> m_samples;
    IdwParams m_params;
    Bounds m_bounds;
};

#endif

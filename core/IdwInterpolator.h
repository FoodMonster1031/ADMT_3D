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
    void buildIndex();
    int cellOf(int axis, double c) const;

    QVector<Sample> m_samples;
    IdwParams m_params;
    Bounds m_bounds;
    // Bucket index over (x, y, scaled depth): m_items[m_cellStart[c] .. m_cellStart[c + 1])
    // are the samples in cell c, in input order. The search visits cells ring by ring and
    // returns exactly what a search over all samples would (ties go to the earlier sample).
    int m_n[3] = {1, 1, 1};
    double m_lo[3] = {0, 0, 0};
    double m_cell[3] = {1, 1, 1};
    QVector<int> m_cellStart;
    QVector<int> m_items;
};

#endif

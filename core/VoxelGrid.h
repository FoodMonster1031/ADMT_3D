#ifndef ADMT_VOXELGRID_H
#define ADMT_VOXELGRID_H

#include "SurveyArea.h"
#include <QVector>
#include <QVector3D>

// 2D cut through a voxel grid; v[u + w * row].
struct GridSlice
{
    int width = 0;
    int height = 0;
    QVector<float> v;
    float at(int u, int row) const { return v[u + width * row]; }
};

// Regular 3D scalar grid. Axis 0 = x (along line), 1 = y (across lines),
// 2 = depth (positive down). Invalid cells hold NaN.
class VoxelGrid
{
public:
    VoxelGrid() {}
    VoxelGrid(int nx, int ny, int nz, const QVector3D &origin, const QVector3D &spacing);

    bool isEmpty() const { return m_data.isEmpty(); }
    int nx() const { return m_nx; }
    int ny() const { return m_ny; }
    int nz() const { return m_nz; }
    int count() const { return m_data.size(); }
    QVector3D origin() const { return m_origin; }
    QVector3D spacing() const { return m_spacing; }

    int index(int i, int j, int k) const { return i + m_nx * (j + m_ny * k); }
    float value(int i, int j, int k) const { return m_data[index(i, j, k)]; }
    void setValue(int i, int j, int k, float v) { m_data[index(i, j, k)] = v; }
    float valueAt(int linear) const { return m_data[linear]; }
    const QVector<float> &data() const { return m_data; }

    QVector3D position(int i, int j, int k) const;  // (x, y, depth)
    void indexToIjk(int linear, int *i, int *j, int *k) const;

    // Trilinear sample at world (x, y, depth). False if outside or touching NaN.
    bool sample(double x, double y, double depth, float *out) const;

    bool minMax(float *mn, float *mx) const;  // ignores NaN; false if all NaN

    // The part of the grid under `area` (cut to the grid's footprint), resampled so its
    // first and last nodes lie exactly on the area's edges; no coarser than this grid.
    // Depth nodes are unchanged. Empty if the area misses the grid.
    VoxelGrid cropped(const SurveyArea &area) const;

    GridSlice sliceX(int i) const;  // width = ny, height = nz
    GridSlice sliceY(int j) const;  // width = nx, height = nz
    GridSlice sliceZ(int k) const;  // width = nx, height = ny

private:
    int m_nx = 0, m_ny = 0, m_nz = 0;
    QVector3D m_origin;
    QVector3D m_spacing;
    QVector<float> m_data;
};

#endif

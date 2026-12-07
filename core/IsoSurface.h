#ifndef ADMT_ISOSURFACE_H
#define ADMT_ISOSURFACE_H

#include "VoxelGrid.h"
#include <QVector>
#include <QVector3D>

// Non-indexed triangle list; vertices.size() == normals.size() == 3 * triangles.
struct TriangleMesh
{
    QVector<QVector3D> vertices;
    QVector<QVector3D> normals;
    int triangleCount() const { return vertices.size() / 3; }
    bool isEmpty() const { return vertices.isEmpty(); }
    double area() const;
};

// Iso-surface extraction by marching tetrahedra (6 tets per cell sharing the
// 0-6 diagonal, so neighbouring cells are watertight). Output is in grid world
// coordinates (x, y, depth). Cells touching NaN are skipped. Vertex normals come
// from the interpolated value gradient, so shading is smooth across triangles.
class IsoSurface
{
public:
    static TriangleMesh extract(const VoxelGrid &grid, float iso);

    // Closed boundary of the zone lo <= v <= hi (use -inf / +inf for an open end).
    // logSpace: place the boundary by log10(value), matching a logarithmic colour scale.
    static TriangleMesh extractBand(const VoxelGrid &grid, double lo, double hi, bool logSpace);
};

#endif

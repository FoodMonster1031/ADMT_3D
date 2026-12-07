#ifndef ADMT_SCENEBUILDER_H
#define ADMT_SCENEBUILDER_H

#include "ColorMap.h"
#include "Contours.h"
#include "IsoSurface.h"
#include "SurveyArea.h"
#include "TerrainSurface.h"
#include "SurveyDataset.h"
#include "VoxelGrid.h"
#include <QVector>
#include <QVector3D>

// Maps survey coordinates (x, y, depth) into a normalized render space:
// centred on the data, largest extent == 2 units, depth points down (-Y).
// Render axes: X = x (along line), Y = elevation * exaggeration, Z = y (across),
// where elevation = surface(x, y) - depth. Without a terrain the surface is flat (0).
class WorldTransform
{
public:
    WorldTransform() {}
    WorldTransform(const Bounds &b, float depthExaggeration = 1.0f,
                   const TerrainSurface &terrain = TerrainSurface());

    bool hasTerrain() const { return m_terrain.isValid(); }
    const TerrainSurface &terrain() const { return m_terrain; }
    double surfaceElevation(double x, double y) const;  // 0 without terrain
    float renderYForElevation(double elevation) const;
    // A normal given in survey axes (x, y, depth) at (x, y) -> unit render-space normal.
    QVector3D normalToRender(const QVector3D &surveyNormal, double x, double y) const;

    QVector3D toRender(double x, double y, double depth) const;
    QVector3D toRender(const QVector3D &xyDepth) const { return toRender(xyDepth.x(), xyDepth.y(), xyDepth.z()); }
    QVector3D toSurvey(const QVector3D &render) const;  // inverse: -> (x, y, depth)
    float scale() const { return m_scale; }
    float depthExaggeration() const { return m_exag; }

private:
    QVector3D m_center;          // x, y; z unused
    double m_centerElevation = 0;
    float m_scale = 1.0f;
    float m_exag = 1.0f;
    TerrainSurface m_terrain;
};

// Interleaved vertex buffer: position(3) + colour(3) [+ normal(3)].
struct VertexBuffer
{
    QVector<float> data;
    int stride = 6;  // floats per vertex
    // true: colour.r holds the colour-map position 0..1 and the GPU looks the
    // colour up per pixel (smooth gradients); false: colour is plain RGB.
    bool scalarColor = false;
    int vertexCount() const { return stride ? data.size() / stride : 0; }
};

// Cut-away for the solid block: removes the cells with i >= this->i,
// j >= this->j and k < this->k (k = depth index), i.e. the top corner at
// maximum x / y, exposing the interior at those node planes.
struct BlockCut
{
    bool enabled = false;
    int i = 0, j = 0, k = 0;
};

class SceneBuilder
{
public:
    enum Axis { AxisX = 0, AxisY = 1, AxisZ = 2 };

    // Points (subset given by indices; empty indices + useAll -> everything).
    static VertexBuffer pointCloud(const SurveyDataset &data, const QVector<int> &indices,
                                   const ColorMap &cmap, const WorldTransform &xf);
    static VertexBuffer voxelCloud(const VoxelGrid &grid, const QVector<int> &indices,
                                   const ColorMap &cmap, const WorldTransform &xf);
    // Triangles for an axis-aligned slice (NaN cells skipped).
    static VertexBuffer slice(const VoxelGrid &grid, Axis axis, int index,
                              const ColorMap &cmap, const WorldTransform &xf);
    // Outer surface of the grid as a solid, lit body (stride 9, scalar colours).
    // Only faces between kept and removed/outside cells are emitted.
    static VertexBuffer solidBlock(const VoxelGrid &grid, const BlockCut &cut,
                                   const ColorMap &cmap, const WorldTransform &xf);
    // Lit mesh coloured per vertex from the grid value there (stride 9, scalar colours).
    static VertexBuffer scalarMesh(const TriangleMesh &m, const VoxelGrid &grid, const ColorMap &cmap,
                                   const WorldTransform &xf);
    // Lit mesh: stride 9 (pos, colour, normal).
    static VertexBuffer mesh(const TriangleMesh &m, const QColor &color, const WorldTransform &xf);
    // GL_LINES of the bounding box: stride 6. With a terrain the edges along x / y
    // are subdivided so they follow the surface.
    static VertexBuffer boundingBox(const Bounds &b, const QColor &color, const WorldTransform &xf);
    // The ground surface as a lit triangle mesh (stride 9, plain colour). A valid `hole`
    // cuts the ground open over that area (to look at the volume underneath).
    static VertexBuffer terrainMesh(const TerrainSurface &t, const QColor &color, const WorldTransform &xf,
                                    const SurveyArea &hole = SurveyArea());
    // The ground surface filled with one flat colour per elevation band between contour
    // levels (a topographic-map tint), lit (stride 9, plain colour).
    static VertexBuffer terrainBands(const TerrainSurface &t, const ContourSet &c, const WorldTransform &xf,
                                     const SurveyArea &hole = SurveyArea());
    // Colour of band `band` of `bandCount` (0 = lowest): green lowland, tan, brown, pale high ground.
    static QColor elevationBandColor(int band, int bandCount);
    // GL_LINES of elevation contours on the surface (stride 6); major lines in `major`.
    static VertexBuffer contourLines(const ContourSet &c, const QColor &minor, const QColor &major,
                                     const WorldTransform &xf, const SurveyArea &hole = SurveyArea());
};

#endif

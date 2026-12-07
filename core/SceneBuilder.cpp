#include "SceneBuilder.h"
#include <algorithm>
#include <cmath>

WorldTransform::WorldTransform(const Bounds &b, float depthExaggeration, const TerrainSurface &terrain)
    : m_exag(depthExaggeration), m_terrain(terrain)
{
    if (!b.valid)
        return;
    // vertical extent in elevation: from the deepest point under the lowest ground
    // to the shallowest point under the highest ground
    const double surfLo = hasTerrain() ? m_terrain.minElevation() : 0.0;
    const double surfHi = hasTerrain() ? m_terrain.maxElevation() : 0.0;
    const double top = surfHi - b.minDepth, bottom = surfLo - b.maxDepth;
    // horizontally: the survey and all the ground drawn around it
    double x0 = b.minX, x1 = b.maxX, y0 = b.minY, y1 = b.maxY;
    if (hasTerrain()) {
        x0 = qMin(x0, m_terrain.minX()); x1 = qMax(x1, m_terrain.maxX());
        y0 = qMin(y0, m_terrain.minY()); y1 = qMax(y1, m_terrain.maxY());
    }
    m_center = QVector3D((x0 + x1) * 0.5, (y0 + y1) * 0.5, 0.0f);
    m_centerElevation = (top + bottom) * 0.5;
    const double extent = qMax(x1 - x0, qMax(y1 - y0, top - bottom));
    m_scale = extent > 0 ? float(2.0 / extent) : 1.0f;
}

double WorldTransform::surfaceElevation(double x, double y) const
{
    return hasTerrain() ? m_terrain.elevationAt(x, y) : 0.0;
}

float WorldTransform::renderYForElevation(double elevation) const
{
    return float((elevation - m_centerElevation) * m_scale * m_exag);
}

QVector3D WorldTransform::toRender(double x, double y, double depth) const
{
    return QVector3D(float(x - m_center.x()) * m_scale,
                     renderYForElevation(surfaceElevation(x, y) - depth),
                     float(y - m_center.y()) * m_scale);
}

QVector3D WorldTransform::toSurvey(const QVector3D &r) const
{
    const float s = m_scale != 0.0f ? m_scale : 1.0f;
    const float e = m_exag != 0.0f ? m_exag : 1.0f;
    const double x = r.x() / s + m_center.x(), y = r.z() / s + m_center.y();
    const double elevation = double(r.y()) / (s * e) + m_centerElevation;
    return QVector3D(float(x), float(y), float(surfaceElevation(x, y) - elevation));
}

QVector3D WorldTransform::normalToRender(const QVector3D &n, double x, double y) const
{
    // render = (s (x - cx), s e (surf(x, y) - depth - c), s (y - cy)); normals map with the
    // inverse transpose of its Jacobian.
    double gx = 0, gy = 0;
    if (hasTerrain())
        m_terrain.gradientAt(x, y, &gx, &gy);
    const float s = m_scale != 0.0f ? m_scale : 1.0f;
    const float e = m_exag != 0.0f ? m_exag : 1.0f;
    QVector3D r(float((n.x() + n.z() * gx) / s), -n.z() / (s * e), float((n.y() + n.z() * gy) / s));
    r.normalize();
    return r;
}

namespace {

void push(VertexBuffer &vb, const QVector3D &p, const QColor &c)
{
    vb.data << p.x() << p.y() << p.z() << float(c.redF()) << float(c.greenF()) << float(c.blueF());
}

void pushScalar(VertexBuffer &vb, const QVector3D &p, float t)
{
    vb.data << p.x() << p.y() << p.z() << t << t << t;
}

} // namespace

VertexBuffer SceneBuilder::pointCloud(const SurveyDataset &data, const QVector<int> &indices,
                                      const ColorMap &cmap, const WorldTransform &xf)
{
    VertexBuffer vb;
    vb.data.reserve(indices.size() * 6);
    for (int idx : indices) {
        if (idx < 0 || idx >= data.size())
            continue;
        const SurveyPoint &p = data.at(idx);
        push(vb, xf.toRender(p.x, p.y, p.depth), cmap.map(p.value));
    }
    return vb;
}

VertexBuffer SceneBuilder::voxelCloud(const VoxelGrid &grid, const QVector<int> &indices,
                                      const ColorMap &cmap, const WorldTransform &xf)
{
    VertexBuffer vb;
    vb.data.reserve(indices.size() * 6);
    for (int idx : indices) {
        if (idx < 0 || idx >= grid.count())
            continue;
        int i, j, k;
        grid.indexToIjk(idx, &i, &j, &k);
        push(vb, xf.toRender(grid.position(i, j, k)), cmap.map(grid.valueAt(idx)));
    }
    return vb;
}

VertexBuffer SceneBuilder::slice(const VoxelGrid &grid, Axis axis, int index,
                                 const ColorMap &cmap, const WorldTransform &xf)
{
    VertexBuffer vb;
    vb.scalarColor = true;
    GridSlice s;
    switch (axis) {
    case AxisX: s = grid.sliceX(index); break;
    case AxisY: s = grid.sliceY(index); break;
    case AxisZ: s = grid.sliceZ(index); break;
    }
    if (s.width < 2 || s.height < 2)
        return vb;
    auto node = [&](int u, int r) -> QVector3D {
        switch (axis) {
        case AxisX: return grid.position(index, u, r);
        case AxisY: return grid.position(u, index, r);
        default:    return grid.position(u, r, index);
        }
    };
    for (int r = 0; r < s.height - 1; ++r)
        for (int u = 0; u < s.width - 1; ++u) {
            const float v00 = s.at(u, r), v10 = s.at(u + 1, r), v01 = s.at(u, r + 1), v11 = s.at(u + 1, r + 1);
            if (std::isnan(v00) || std::isnan(v10) || std::isnan(v01) || std::isnan(v11))
                continue;
            const QVector3D p00 = xf.toRender(node(u, r)), p10 = xf.toRender(node(u + 1, r));
            const QVector3D p01 = xf.toRender(node(u, r + 1)), p11 = xf.toRender(node(u + 1, r + 1));
            const float t00 = float(cmap.normalize(v00)), t10 = float(cmap.normalize(v10));
            const float t01 = float(cmap.normalize(v01)), t11 = float(cmap.normalize(v11));
            pushScalar(vb, p00, t00); pushScalar(vb, p10, t10); pushScalar(vb, p11, t11);
            pushScalar(vb, p00, t00); pushScalar(vb, p11, t11); pushScalar(vb, p01, t01);
        }
    return vb;
}

VertexBuffer SceneBuilder::solidBlock(const VoxelGrid &grid, const BlockCut &cut,
                                      const ColorMap &cmap, const WorldTransform &xf)
{
    VertexBuffer vb;
    vb.stride = 9;
    vb.scalarColor = true;
    const int cx = grid.nx() - 1, cy = grid.ny() - 1, cz = grid.nz() - 1;  // cell counts
    if (cx < 1 || cy < 1 || cz < 1)
        return vb;
    auto kept = [&](int i, int j, int k) {
        if (i < 0 || j < 0 || k < 0 || i >= cx || j >= cy || k >= cz)
            return false;
        return !(cut.enabled && i >= cut.i && j >= cut.j && k < cut.k);
    };
    // Render-space normal for a grid axis direction (x, y, depth) -> (x, -depth, y).
    const QVector3D axisNormal[3] = {QVector3D(1, 0, 0), QVector3D(0, 0, 1), QVector3D(0, -1, 0)};
    for (int k = 0; k < cz; ++k)
        for (int j = 0; j < cy; ++j)
            for (int i = 0; i < cx; ++i) {
                if (!kept(i, j, k))
                    continue;
                for (int axis = 0; axis < 3; ++axis)
                    for (int side = 0; side < 2; ++side) {
                        const int d[3] = {axis == 0 ? (side ? 1 : -1) : 0, axis == 1 ? (side ? 1 : -1) : 0,
                                          axis == 2 ? (side ? 1 : -1) : 0};
                        if (kept(i + d[0], j + d[1], k + d[2]))
                            continue;  // interior face
                        // the 4 nodes of this face: fixed coordinate on `axis`, the other two vary
                        const int u = (axis + 1) % 3, w = (axis + 2) % 3;
                        int base[3] = {i, j, k};
                        base[axis] += side;
                        QVector3D pos[4];
                        float t[4];
                        bool ok = true;
                        for (int c = 0; c < 4 && ok; ++c) {
                            int n[3] = {base[0], base[1], base[2]};
                            n[u] += (c == 1 || c == 2) ? 1 : 0;
                            n[w] += (c >= 2) ? 1 : 0;
                            const float v = grid.value(n[0], n[1], n[2]);
                            ok = !std::isnan(v);
                            t[c] = float(cmap.normalize(v));
                            pos[c] = xf.toRender(grid.position(n[0], n[1], n[2]));
                        }
                        if (!ok)
                            continue;
                        QVector3D nrm = axisNormal[axis] * (side ? 1.f : -1.f);
                        if (xf.hasTerrain()) {  // faces tilt with the ground: use the true face normal
                            QVector3D g = QVector3D::crossProduct(pos[2] - pos[0], pos[3] - pos[1]).normalized();
                            if (QVector3D::dotProduct(g, nrm) < 0)
                                g = -g;
                            if (!g.isNull())
                                nrm = g;
                        }
                        for (int c : {0, 1, 2, 0, 2, 3})
                            vb.data << pos[c].x() << pos[c].y() << pos[c].z() << t[c] << t[c] << t[c]
                                    << nrm.x() << nrm.y() << nrm.z();
                    }
            }
    return vb;
}

VertexBuffer SceneBuilder::scalarMesh(const TriangleMesh &m, const VoxelGrid &grid, const ColorMap &cmap,
                                      const WorldTransform &xf)
{
    VertexBuffer vb = mesh(m, Qt::white, xf);  // positions + render-space normals
    vb.scalarColor = true;
    for (int i = 0; i < m.vertices.size(); ++i) {
        const QVector3D &p = m.vertices[i];
        float v = 0.0f;
        const float t = grid.sample(p.x(), p.y(), p.z(), &v) ? float(cmap.normalize(v)) : 0.5f;
        float *d = vb.data.data() + i * vb.stride;
        d[3] = d[4] = d[5] = t;
    }
    return vb;
}

VertexBuffer SceneBuilder::mesh(const TriangleMesh &m, const QColor &color, const WorldTransform &xf)
{
    VertexBuffer vb;
    vb.stride = 9;
    vb.data.reserve(m.vertices.size() * 9);
    for (int i = 0; i < m.vertices.size(); ++i) {
        const QVector3D &v = m.vertices[i];
        const QVector3D p = xf.toRender(v);
        const QVector3D n = xf.normalToRender(m.normals.value(i), v.x(), v.y());
        vb.data << p.x() << p.y() << p.z() << float(color.redF()) << float(color.greenF()) << float(color.blueF())
                << n.x() << n.y() << n.z();
    }
    return vb;
}

VertexBuffer SceneBuilder::boundingBox(const Bounds &b, const QColor &color, const WorldTransform &xf)
{
    VertexBuffer vb;
    if (!b.valid)
        return vb;
    const double xs[2] = {b.minX, b.maxX}, ys[2] = {b.minY, b.maxY}, ds[2] = {b.minDepth, b.maxDepth};
    auto corner = [&](int c) { return QVector3D(xs[c & 1], ys[(c >> 1) & 1], ds[(c >> 2) & 1]); };
    // 12 edges: pairs differing in exactly one bit; horizontal edges follow the terrain
    for (int a = 0; a < 8; ++a)
        for (int bit = 1; bit < 8; bit <<= 1)
            if (!(a & bit)) {
                const QVector3D p0 = corner(a), p1 = corner(a | bit);
                const int pieces = (xf.hasTerrain() && bit != 4) ? 48 : 1;
                for (int n = 0; n < pieces; ++n) {
                    push(vb, xf.toRender(p0 + (p1 - p0) * (float(n) / pieces)), color);
                    push(vb, xf.toRender(p0 + (p1 - p0) * (float(n + 1) / pieces)), color);
                }
            }
    return vb;
}


// ---------------------------------------------------------------- filled elevation bands
QColor SceneBuilder::elevationBandColor(int band, int bandCount)
{
    struct Stop { double t; int r, g, b; };
    static const Stop stops[] = {
        {0.00, 62, 130, 76},    // green lowland
        {0.30, 150, 178, 96},   // yellow-green
        {0.55, 214, 190, 122},  // tan
        {0.80, 168, 112, 66},   // brown
        {1.00, 238, 230, 216},  // pale high ground
    };
    const double t = bandCount > 1 ? qBound(0.0, double(band) / (bandCount - 1), 1.0) : 0.5;
    int i = 0;
    while (i < 3 && t > stops[i + 1].t)
        ++i;
    const Stop &a = stops[i], &b = stops[i + 1];
    const double f = (t - a.t) / (b.t - a.t);
    return QColor(qRound(a.r + (b.r - a.r) * f), qRound(a.g + (b.g - a.g) * f), qRound(a.b + (b.b - a.b) * f));
}

namespace {

struct GroundPoint { double x, y, h; };

double coord(const GroundPoint &p, int axis) { return axis == 0 ? p.x : axis == 1 ? p.y : p.h; }

// Part of a convex polygon on one side of `level` along `axis` (0 x, 1 y, 2 elevation);
// every coordinate is linear along the edges, so cut points interpolate all three.
QVector<GroundPoint> clipPolygon(const QVector<GroundPoint> &poly, int axis, double level, bool keepAbove)
{
    QVector<GroundPoint> out;
    const int n = poly.size();
    for (int k = 0; k < n; ++k) {
        const GroundPoint &a = poly[k], &b = poly[(k + 1) % n];
        const double va = coord(a, axis), vb = coord(b, axis);
        const bool ina = keepAbove ? va >= level : va <= level;
        const bool inb = keepAbove ? vb >= level : vb <= level;
        if (ina)
            out << a;
        if (ina != inb) {
            const double f = (level - va) / (vb - va);
            GroundPoint p{a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, a.h + (b.h - a.h) * f};
            if (axis == 0) p.x = level; else if (axis == 1) p.y = level; else p.h = level;  // exact
            out << p;
        }
    }
    return out;
}

// The convex pieces of a convex polygon outside `hole` (the polygon itself if no hole):
// west of it, east of it, and south / north of it in between.
QVector<QVector<GroundPoint>> outside(const QVector<GroundPoint> &poly, const SurveyArea &hole)
{
    QVector<QVector<GroundPoint>> out;
    if (!hole.isValid()) {
        out << poly;
        return out;
    }
    double x0 = poly[0].x, x1 = x0, y0 = poly[0].y, y1 = y0;
    for (const GroundPoint &p : poly) {
        x0 = qMin(x0, p.x); x1 = qMax(x1, p.x);
        y0 = qMin(y0, p.y); y1 = qMax(y1, p.y);
    }
    if (x1 <= hole.minX || x0 >= hole.maxX || y1 <= hole.minY || y0 >= hole.maxY) {
        out << poly;  // does not touch the hole
        return out;
    }
    auto add = [&out](const QVector<GroundPoint> &piece) {
        if (piece.size() >= 3)
            out << piece;
    };
    add(clipPolygon(poly, 0, hole.minX, false));
    add(clipPolygon(poly, 0, hole.maxX, true));
    QVector<GroundPoint> middle = clipPolygon(clipPolygon(poly, 0, hole.minX, true), 0, hole.maxX, false);
    if (middle.size() >= 3) {
        add(clipPolygon(middle, 1, hole.minY, false));
        add(clipPolygon(middle, 1, hole.maxY, true));
    }
    return out;
}

// Calls f(a, b, c) for the two triangles of every grid cell, as ground points.
template <typename F>
void forEachGroundTriangle(const TerrainSurface &t, F f)
{
    for (int j = 0; j + 1 < t.ny(); ++j)
        for (int i = 0; i + 1 < t.nx(); ++i) {
            const GroundPoint p00{t.nodeX(i), t.nodeY(j), t.height(i, j)};
            const GroundPoint p10{t.nodeX(i + 1), t.nodeY(j), t.height(i + 1, j)};
            const GroundPoint p11{t.nodeX(i + 1), t.nodeY(j + 1), t.height(i + 1, j + 1)};
            const GroundPoint p01{t.nodeX(i), t.nodeY(j + 1), t.height(i, j + 1)};
            f(p00, p10, p11);
            f(p00, p11, p01);
        }
}

QVector3D groundToRender(const WorldTransform &xf, const GroundPoint &p)
{
    const QVector3D flat = xf.toRender(p.x, p.y, 0.0);
    return QVector3D(flat.x(), xf.renderYForElevation(p.h), flat.z());
}

} // namespace

VertexBuffer SceneBuilder::terrainMesh(const TerrainSurface &t, const QColor &color, const WorldTransform &xf,
                                       const SurveyArea &hole)
{
    VertexBuffer vb;
    vb.stride = 9;
    if (!t.isValid())
        return vb;
    vb.data.reserve((t.nx() - 1) * (t.ny() - 1) * 6 * 9);
    const float sc = xf.scale(), ex = xf.depthExaggeration();
    auto vertex = [&](const GroundPoint &g) {
        const QVector3D p = groundToRender(xf, g);
        // "up" through the slope of the surface (inverse transpose of the render scale)
        double gx = 0, gy = 0;
        t.gradientAt(g.x, g.y, &gx, &gy);
        const QVector3D n = QVector3D(float(-gx / sc), 1.0f / (sc * ex), float(-gy / sc)).normalized();
        vb.data << p.x() << p.y() << p.z() << float(color.redF()) << float(color.greenF())
                << float(color.blueF()) << n.x() << n.y() << n.z();
    };
    forEachGroundTriangle(t, [&](const GroundPoint &a, const GroundPoint &b, const GroundPoint &c) {
        for (const QVector<GroundPoint> &piece : outside(QVector<GroundPoint>{a, b, c}, hole))
            for (int k = 1; k + 1 < piece.size(); ++k) {  // fan: every piece is convex
                vertex(piece[0]);
                vertex(piece[k]);
                vertex(piece[k + 1]);
            }
    });
    return vb;
}

VertexBuffer SceneBuilder::terrainBands(const TerrainSurface &t, const ContourSet &c, const WorldTransform &xf,
                                        const SurveyArea &hole)
{
    VertexBuffer vb;
    vb.stride = 9;
    if (!t.isValid())
        return vb;
    const QVector<double> &levels = c.levels;
    const int bands = levels.size() + 1;
    QVector<QColor> colors;
    for (int b = 0; b < bands; ++b)
        colors << elevationBandColor(b, bands);
    auto addPiece = [&](const QVector<GroundPoint> &piece, const QVector3D &n) {
        double lo = piece[0].h, hi = piece[0].h;
        for (const GroundPoint &p : piece) {
            lo = qMin(lo, p.h);
            hi = qMax(hi, p.h);
        }
        // first band the piece can touch: levels below its lowest corner are skipped
        int b = int(std::upper_bound(levels.begin(), levels.end(), lo) - levels.begin());
        if (b > 0 && levels[b - 1] == lo)
            --b;
        for (; b < bands; ++b) {
            const bool hasLo = b > 0, hasHi = b < bands - 1;
            if (hasLo && levels[b - 1] >= hi)
                break;
            QVector<GroundPoint> poly = piece;
            if (hasLo)
                poly = clipPolygon(poly, 2, levels[b - 1], true);
            if (hasHi && poly.size() >= 3)
                poly = clipPolygon(poly, 2, levels[b], false);
            if (poly.size() < 3)
                continue;
            const QColor &col = colors[b];
            for (int k = 1; k + 1 < poly.size(); ++k)  // fan: the piece is convex
                for (int idx : {0, k, k + 1}) {
                    const QVector3D p = groundToRender(xf, poly[idx]);
                    vb.data << p.x() << p.y() << p.z() << float(col.redF()) << float(col.greenF())
                            << float(col.blueF()) << n.x() << n.y() << n.z();
                }
        }
    };
    forEachGroundTriangle(t, [&](const GroundPoint &a, const GroundPoint &b, const GroundPoint &cc) {
        // the triangle's own plane: every piece of it shares one normal, pointing up
        const QVector3D r0 = groundToRender(xf, a), r1 = groundToRender(xf, b), r2 = groundToRender(xf, cc);
        QVector3D n = QVector3D::crossProduct(r1 - r0, r2 - r0).normalized();
        if (n.y() < 0)
            n = -n;
        for (const QVector<GroundPoint> &piece : outside(QVector<GroundPoint>{a, b, cc}, hole))
            addPiece(piece, n);
    });
    return vb;
}

VertexBuffer SceneBuilder::contourLines(const ContourSet &c, const QColor &minor, const QColor &major,
                                        const WorldTransform &xf, const SurveyArea &hole)
{
    VertexBuffer vb;
    vb.data.reserve(c.segments.size() * 12);
    auto add = [&](double x0, double y0, double x1, double y1, double elevation, const QColor &col) {
        if (std::hypot(x1 - x0, y1 - y0) < 1e-9)
            return;
        const float y = xf.renderYForElevation(elevation);
        const QVector3D a = xf.toRender(x0, y0, 0.0), b = xf.toRender(x1, y1, 0.0);
        push(vb, QVector3D(a.x(), y, a.z()), col);
        push(vb, QVector3D(b.x(), y, b.z()), col);
    };
    for (const ContourSegment &s : c.segments) {
        const QColor &col = c.major.value(s.level) ? major : minor;
        if (!hole.isValid()) {
            add(s.x0, s.y0, s.x1, s.y1, s.elevation, col);
            continue;
        }
        // part of the segment inside the hole: t in [t0, t1] (Liang-Barsky)
        const double dx = s.x1 - s.x0, dy = s.y1 - s.y0;
        double t0 = 0.0, t1 = 1.0;
        const double p[4] = {-dx, dx, -dy, dy};
        const double q[4] = {s.x0 - hole.minX, hole.maxX - s.x0, s.y0 - hole.minY, hole.maxY - s.y0};
        bool crosses = true;
        for (int k = 0; k < 4 && crosses; ++k) {
            if (std::fabs(p[k]) < 1e-12) {
                crosses = q[k] > 0;  // parallel: inside only if strictly within this edge
                continue;
            }
            const double r = q[k] / p[k];
            if (p[k] < 0)
                t0 = qMax(t0, r);
            else
                t1 = qMin(t1, r);
            crosses = t0 < t1;
        }
        if (!crosses) {
            add(s.x0, s.y0, s.x1, s.y1, s.elevation, col);
            continue;
        }
        add(s.x0, s.y0, s.x0 + dx * t0, s.y0 + dy * t0, s.elevation, col);
        add(s.x0 + dx * t1, s.y0 + dy * t1, s.x1, s.y1, s.elevation, col);
    }
    return vb;
}

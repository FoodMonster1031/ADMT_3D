#include "SceneBuilder.h"
#include <cmath>

WorldTransform::WorldTransform(const Bounds &b, float depthExaggeration)
    : m_exag(depthExaggeration)
{
    if (!b.valid)
        return;
    m_center = QVector3D((b.minX + b.maxX) * 0.5, (b.minY + b.maxY) * 0.5, (b.minDepth + b.maxDepth) * 0.5);
    const double extent = qMax(b.sizeX(), qMax(b.sizeY(), b.sizeDepth()));
    m_scale = extent > 0 ? float(2.0 / extent) : 1.0f;
}

QVector3D WorldTransform::toRender(double x, double y, double depth) const
{
    return QVector3D(float(x - m_center.x()) * m_scale,
                     -float(depth - m_center.z()) * m_scale * m_exag,
                     float(y - m_center.y()) * m_scale);
}

QVector3D WorldTransform::toSurvey(const QVector3D &r) const
{
    const float s = m_scale != 0.0f ? m_scale : 1.0f;
    const float e = m_exag != 0.0f ? m_exag : 1.0f;
    return QVector3D(r.x() / s + m_center.x(), r.z() / s + m_center.y(), -r.y() / (s * e) + m_center.z());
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
                        const QVector3D nrm = axisNormal[axis] * (side ? 1.f : -1.f);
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
    // Normals transform with the inverse-transpose of the (diagonal) scale.
    const float sx = xf.scale(), sy = -xf.scale() * xf.depthExaggeration(), sz = xf.scale();
    for (int i = 0; i < m.vertices.size(); ++i) {
        const QVector3D p = xf.toRender(m.vertices[i]);
        const QVector3D n0 = m.normals.value(i);
        // source normal axes: (x, y, depth) -> render (x, depth, y)
        QVector3D n(n0.x() / sx, n0.z() / sy, n0.y() / sz);
        n.normalize();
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
    auto corner = [&](int c) { return xf.toRender(xs[c & 1], ys[(c >> 1) & 1], ds[(c >> 2) & 1]); };
    // 12 edges: pairs differing in exactly one bit
    for (int a = 0; a < 8; ++a)
        for (int bit = 1; bit < 8; bit <<= 1)
            if (!(a & bit)) {
                push(vb, corner(a), color);
                push(vb, corner(a | bit), color);
            }
    return vb;
}

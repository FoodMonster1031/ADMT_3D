#include "IsoSurface.h"
#include <algorithm>
#include <cmath>
#include <limits>

double TriangleMesh::area() const
{
    double a = 0.0;
    for (int t = 0; t + 2 < vertices.size(); t += 3)
        a += 0.5 * QVector3D::crossProduct(vertices[t + 1] - vertices[t], vertices[t + 2] - vertices[t]).length();
    return a;
}

namespace {

// Cube corner offsets (i, j, k)
const int kCorner[8][3] = {
    {0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
    {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1},
};

// Six tetrahedra sharing the 0-6 main diagonal (consistent across cells).
const int kTets[6][4] = {
    {0, 5, 1, 6}, {0, 1, 2, 6}, {0, 2, 3, 6},
    {0, 3, 7, 6}, {0, 7, 4, 6}, {0, 4, 5, 6},
};

struct IsoVertex { QVector3D p, g; };  // position + value gradient

IsoVertex lerpIso(const QVector3D &pa, float va, const QVector3D &ga,
                  const QVector3D &pb, float vb, const QVector3D &gb, float iso)
{
    const float d = vb - va;
    const float t = std::fabs(d) < 1e-12f ? 0.5f : (iso - va) / d;
    return {pa + (pb - pa) * t, ga + (gb - ga) * t};
}

void emitTri(TriangleMesh &m, const IsoVertex &a, const IsoVertex &b, const IsoVertex &c)
{
    QVector3D f = QVector3D::crossProduct(b.p - a.p, c.p - a.p);
    const float len = f.length();
    if (len < 1e-12f)
        return;  // degenerate
    f /= len;
    m.vertices << a.p << b.p << c.p;
    for (const IsoVertex *v : {&a, &b, &c}) {
        const float gl = v->g.length();
        m.normals << (gl > 1e-12f ? v->g / gl : f);  // flat normal only where the gradient vanishes
    }
}

// Central-difference gradient in world units; one-sided at borders / next to NaN.
QVector3D gradientAt(const VoxelGrid &g, int i, int j, int k)
{
    const int n[3] = {g.nx(), g.ny(), g.nz()};
    const int idx[3] = {i, j, k};
    const QVector3D sp = g.spacing();
    const float h[3] = {sp.x(), sp.y(), sp.z()};
    float out[3] = {0, 0, 0};
    const float c = g.value(i, j, k);
    for (int a = 0; a < 3; ++a) {
        int lo[3] = {i, j, k}, hi[3] = {i, j, k};
        lo[a] = qMax(0, idx[a] - 1);
        hi[a] = qMin(n[a] - 1, idx[a] + 1);
        float vlo = g.value(lo[0], lo[1], lo[2]), vhi = g.value(hi[0], hi[1], hi[2]);
        if (std::isnan(vlo)) { vlo = c; lo[a] = idx[a]; }
        if (std::isnan(vhi)) { vhi = c; hi[a] = idx[a]; }
        const int steps = hi[a] - lo[a];
        if (steps > 0 && h[a] > 0)
            out[a] = (vhi - vlo) / (steps * h[a]);
    }
    return QVector3D(out[0], out[1], out[2]);
}

void polygoniseTet(TriangleMesh &m, const QVector3D p[4], const float v[4], const QVector3D g[4], float iso)
{
    int inside[4], outside[4], ni = 0, no = 0;
    for (int n = 0; n < 4; ++n) {
        if (v[n] >= iso) inside[ni++] = n;
        else outside[no++] = n;
    }
    if (ni == 0 || ni == 4)
        return;
    auto e = [&](int a, int b) { return lerpIso(p[a], v[a], g[a], p[b], v[b], g[b], iso); };
    if (ni == 1) {
        const int a = inside[0];
        emitTri(m, e(a, outside[0]), e(a, outside[1]), e(a, outside[2]));
    } else if (ni == 3) {
        const int a = outside[0];
        emitTri(m, e(a, inside[0]), e(a, inside[1]), e(a, inside[2]));
    } else {  // 2 in, 2 out -> quad
        const int a = inside[0], b = inside[1], c = outside[0], d = outside[1];
        const IsoVertex ac = e(a, c), ad = e(a, d), bd = e(b, d), bc = e(b, c);
        emitTri(m, ac, ad, bd);
        emitTri(m, ac, bd, bc);
    }
}

} // namespace

TriangleMesh IsoSurface::extract(const VoxelGrid &grid, float iso)
{
    TriangleMesh mesh;
    if (grid.nx() < 2 || grid.ny() < 2 || grid.nz() < 2)
        return mesh;
    for (int k = 0; k < grid.nz() - 1; ++k)
        for (int j = 0; j < grid.ny() - 1; ++j)
            for (int i = 0; i < grid.nx() - 1; ++i) {
                QVector3D cp[8];
                float cv[8];
                bool valid = true, above = false, below = false;
                for (int c = 0; c < 8 && valid; ++c) {
                    const int ii = i + kCorner[c][0], jj = j + kCorner[c][1], kk = k + kCorner[c][2];
                    cv[c] = grid.value(ii, jj, kk);
                    if (std::isnan(cv[c])) valid = false;
                    cp[c] = grid.position(ii, jj, kk);
                    if (cv[c] >= iso) above = true; else below = true;
                }
                if (!valid || !above || !below)
                    continue;
                QVector3D cg[8];
                for (int c = 0; c < 8; ++c)
                    cg[c] = gradientAt(grid, i + kCorner[c][0], j + kCorner[c][1], k + kCorner[c][2]);
                for (const auto &t : kTets) {
                    const QVector3D tp[4] = {cp[t[0]], cp[t[1]], cp[t[2]], cp[t[3]]};
                    const float tv[4] = {cv[t[0]], cv[t[1]], cv[t[2]], cv[t[3]]};
                    const QVector3D tg[4] = {cg[t[0]], cg[t[1]], cg[t[2]], cg[t[3]]};
                    polygoniseTet(mesh, tp, tv, tg, iso);
                }
            }
    return mesh;
}

TriangleMesh IsoSurface::extractBand(const VoxelGrid &grid, double lo, double hi, bool logSpace)
{
    if (grid.isEmpty())
        return TriangleMesh();
    if (lo > hi)
        std::swap(lo, hi);
    const bool openLo = std::isinf(lo) && lo < 0, openHi = std::isinf(hi) && hi > 0;
    if (openLo && openHi)
        return TriangleMesh();  // everything passes: no boundary
    auto space = [logSpace](double v) { return logSpace ? std::log10(std::max(v, 1e-300)) : v; };
    const double inf = std::numeric_limits<double>::infinity();
    const double sLo = openLo ? -inf : space(lo);
    const double sHi = openHi ? inf : space(hi);

    // Signed distance-like field: > 0 inside the band, < 0 outside; zero on its boundary.
    VoxelGrid field(grid.nx(), grid.ny(), grid.nz(), grid.origin(), grid.spacing());
    for (int n = 0; n < grid.count(); ++n) {
        int i, j, k;
        grid.indexToIjk(n, &i, &j, &k);
        const float v = grid.valueAt(n);
        if (std::isnan(v)) {
            field.setValue(i, j, k, v);
            continue;
        }
        const double s = space(v);
        field.setValue(i, j, k, float(std::min(s - sLo, sHi - s)));  // finite: one end is closed
    }
    return extract(field, 0.0f);
}

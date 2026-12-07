#include "Picking.h"
#include <cmath>
#include <algorithm>
#include <limits>

PickResult Picking::pickVolume(const VoxelGrid &grid, const BlockCut &cut, const WorldTransform &xf,
                               const QVector3D &origin, const QVector3D &dirIn, double bandLo, double bandHi)
{
    PickResult res;
    if (grid.isEmpty() || dirIn.lengthSquared() <= 0.0f)
        return res;
    const QVector3D dir = dirIn.normalized();

    // grid bounding box in render space (depth flips the Y axis, so sort each component)
    const QVector3D a = xf.toRender(grid.position(0, 0, 0));
    const QVector3D b = xf.toRender(grid.position(grid.nx() - 1, grid.ny() - 1, grid.nz() - 1));
    float lo[3] = {qMin(a.x(), b.x()), qMin(a.y(), b.y()), qMin(a.z(), b.z())};
    float hi[3] = {qMax(a.x(), b.x()), qMax(a.y(), b.y()), qMax(a.z(), b.z())};
    if (xf.hasTerrain()) {  // the block's top and bottom follow the ground: cover its whole relief
        const double d0 = grid.position(0, 0, 0).z(), d1 = grid.position(0, 0, grid.nz() - 1).z();
        lo[1] = xf.renderYForElevation(xf.terrain().minElevation() - qMax(d0, d1));
        hi[1] = xf.renderYForElevation(xf.terrain().maxElevation() - qMin(d0, d1));
        if (lo[1] > hi[1])
            std::swap(lo[1], hi[1]);
    }
    const float o[3] = {origin.x(), origin.y(), origin.z()};
    const float d[3] = {dir.x(), dir.y(), dir.z()};

    // slab test
    float tmin = -std::numeric_limits<float>::max(), tmax = std::numeric_limits<float>::max();
    for (int ax = 0; ax < 3; ++ax) {
        if (std::fabs(d[ax]) < 1e-12f) {
            if (o[ax] < lo[ax] || o[ax] > hi[ax])
                return res;
            continue;
        }
        float t1 = (lo[ax] - o[ax]) / d[ax], t2 = (hi[ax] - o[ax]) / d[ax];
        if (t1 > t2)
            std::swap(t1, t2);
        tmin = qMax(tmin, t1);
        tmax = qMin(tmax, t2);
    }
    if (tmax < qMax(tmin, 0.0f))
        return res;

    // cut-away region in survey coordinates (cells i >= cut.i, j >= cut.j, k < cut.k)
    const QVector3D sp = grid.spacing();
    const float eps = 1e-4f * qMax(sp.x(), qMax(sp.y(), sp.z()));
    const int ci = qBound(0, cut.i, grid.nx() - 1), cj = qBound(0, cut.j, grid.ny() - 1),
              ck = qBound(0, cut.k, grid.nz() - 1);
    const float cutX = grid.position(ci, 0, 0).x(), cutY = grid.position(0, cj, 0).y(),
                cutD = grid.position(0, 0, ck).z();

    const float diag = QVector3D(hi[0] - lo[0], hi[1] - lo[1], hi[2] - lo[2]).length();
    const float step = qMax(diag / 800.0f, 1e-6f);
    for (float t = qMax(tmin, 0.0f); t <= tmax + 0.5f * step; t += step) {
        const QVector3D s = xf.toSurvey(origin + dir * t);
        if (cut.enabled && s.x() > cutX + eps && s.y() > cutY + eps && s.z() < cutD - eps)
            continue;  // inside the removed corner
        float v = 0.0f;
        if (grid.sample(s.x(), s.y(), s.z(), &v) && v >= bandLo && v <= bandHi) {
            res.hit = true;
            res.survey = s;
            res.value = v;
            return res;
        }
    }
    return res;
}

bool Picking::pickGround(const QVector3D &origin, const QVector3D &dir, const WorldTransform &xf, double elevation,
                         double *x, double *y)
{
    if (std::fabs(dir.y()) < 1e-9f)
        return false;
    const float t = (xf.renderYForElevation(elevation) - origin.y()) / dir.y();
    if (t < 0.0f)
        return false;
    const QVector3D s = xf.toSurvey(origin + dir * t);  // x / y do not depend on the height
    *x = s.x();
    *y = s.y();
    return true;
}

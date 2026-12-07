#include "VoxelGrid.h"
#include <cmath>
#include <limits>

VoxelGrid::VoxelGrid(int nx, int ny, int nz, const QVector3D &origin, const QVector3D &spacing)
    : m_nx(nx), m_ny(ny), m_nz(nz), m_origin(origin), m_spacing(spacing)
{
    if (nx > 0 && ny > 0 && nz > 0)
        m_data.fill(std::numeric_limits<float>::quiet_NaN(), nx * ny * nz);
    else
        m_nx = m_ny = m_nz = 0;
}

QVector3D VoxelGrid::position(int i, int j, int k) const
{
    return m_origin + QVector3D(i * m_spacing.x(), j * m_spacing.y(), k * m_spacing.z());
}

void VoxelGrid::indexToIjk(int linear, int *i, int *j, int *k) const
{
    *i = linear % m_nx;
    *j = (linear / m_nx) % m_ny;
    *k = linear / (m_nx * m_ny);
}

namespace {
// Map world coordinate to cell index + fraction along one axis.
bool locate(double w, float origin, float spacing, int n, int *i0, double *frac)
{
    if (n == 1 || spacing <= 0.f) {
        if (std::fabs(w - origin) > 1e-6)
            return false;
        *i0 = 0;
        *frac = 0.0;
        return true;
    }
    const double u = (w - origin) / spacing;
    if (u < -1e-6 || u > (n - 1) + 1e-6)
        return false;
    int i = int(std::floor(u));
    if (i >= n - 1) i = n - 2;
    if (i < 0) i = 0;
    *i0 = i;
    *frac = qBound(0.0, u - i, 1.0);
    return true;
}
} // namespace

bool VoxelGrid::sample(double x, double y, double depth, float *out) const
{
    if (m_data.isEmpty())
        return false;
    int i, j, k;
    double fx, fy, fz;
    if (!locate(x, m_origin.x(), m_spacing.x(), m_nx, &i, &fx) ||
        !locate(y, m_origin.y(), m_spacing.y(), m_ny, &j, &fy) ||
        !locate(depth, m_origin.z(), m_spacing.z(), m_nz, &k, &fz))
        return false;
    const int i1 = qMin(i + 1, m_nx - 1), j1 = qMin(j + 1, m_ny - 1), k1 = qMin(k + 1, m_nz - 1);
    double acc = 0.0;
    for (int c = 0; c < 8; ++c) {
        const int ii = (c & 1) ? i1 : i, jj = (c & 2) ? j1 : j, kk = (c & 4) ? k1 : k;
        const double w = ((c & 1) ? fx : 1 - fx) * ((c & 2) ? fy : 1 - fy) * ((c & 4) ? fz : 1 - fz);
        const float v = value(ii, jj, kk);
        if (std::isnan(v))
            return false;
        acc += w * v;
    }
    *out = float(acc);
    return true;
}

bool VoxelGrid::minMax(float *mn, float *mx) const
{
    bool any = false;
    for (float v : m_data) {
        if (std::isnan(v))
            continue;
        if (!any) {
            *mn = *mx = v;
            any = true;
        } else {
            *mn = qMin(*mn, v);
            *mx = qMax(*mx, v);
        }
    }
    return any;
}

GridSlice VoxelGrid::sliceX(int i) const
{
    GridSlice s;
    if (i < 0 || i >= m_nx) return s;
    s.width = m_ny; s.height = m_nz;
    s.v.resize(m_ny * m_nz);
    for (int k = 0; k < m_nz; ++k)
        for (int j = 0; j < m_ny; ++j)
            s.v[j + m_ny * k] = value(i, j, k);
    return s;
}

GridSlice VoxelGrid::sliceY(int j) const
{
    GridSlice s;
    if (j < 0 || j >= m_ny) return s;
    s.width = m_nx; s.height = m_nz;
    s.v.resize(m_nx * m_nz);
    for (int k = 0; k < m_nz; ++k)
        for (int i = 0; i < m_nx; ++i)
            s.v[i + m_nx * k] = value(i, j, k);
    return s;
}

GridSlice VoxelGrid::sliceZ(int k) const
{
    GridSlice s;
    if (k < 0 || k >= m_nz) return s;
    s.width = m_nx; s.height = m_ny;
    s.v.resize(m_nx * m_ny);
    for (int j = 0; j < m_ny; ++j)
        for (int i = 0; i < m_nx; ++i)
            s.v[i + m_nx * j] = value(i, j, k);
    return s;
}

VoxelGrid VoxelGrid::cropped(const SurveyArea &area) const
{
    if (isEmpty() || !area.isValid())
        return VoxelGrid();
    Bounds footprint;
    footprint.minX = m_origin.x();
    footprint.maxX = m_origin.x() + m_spacing.x() * (m_nx - 1);
    footprint.minY = m_origin.y();
    footprint.maxY = m_origin.y() + m_spacing.y() * (m_ny - 1);
    footprint.valid = true;
    const SurveyArea a = area.clampedTo(footprint);
    if (!a.isValid())
        return VoxelGrid();
    // node count along an axis: at least the source's density, at least 2 nodes
    auto nodes = [](double size, float spacing, int sourceNodes) {
        if (sourceNodes < 2 || spacing <= 0.0f)
            return 1;  // a single line / level stays single
        return qMax(2, int(std::ceil(size / spacing - 1e-6)) + 1);
    };
    const int nx = nodes(a.sizeX(), m_spacing.x(), m_nx);
    const int ny = nodes(a.sizeY(), m_spacing.y(), m_ny);
    const double y0 = ny > 1 ? a.minY : m_origin.y();
    const QVector3D spacing(nx > 1 ? float(a.sizeX() / (nx - 1)) : m_spacing.x(),
                            ny > 1 ? float(a.sizeY() / (ny - 1)) : m_spacing.y(), m_spacing.z());
    VoxelGrid out(nx, ny, m_nz, QVector3D(float(a.minX), float(y0), m_origin.z()), spacing);
    for (int k = 0; k < m_nz; ++k)
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const QVector3D p = out.position(i, j, k);
                // float rounding must not push an edge node just outside the source grid
                const double sx = qBound(footprint.minX, double(p.x()), footprint.maxX);
                const double sy = qBound(footprint.minY, double(p.y()), footprint.maxY);
                float v;
                if (sample(sx, sy, position(0, 0, k).z(), &v))
                    out.setValue(i, j, k, v);
            }
    return out;
}

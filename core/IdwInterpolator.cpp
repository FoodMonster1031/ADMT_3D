#include "IdwInterpolator.h"
#include <algorithm>
#include <cmath>
#include <limits>

IdwInterpolator::IdwInterpolator(const SurveyDataset &data, const IdwParams &params)
    : m_params(params), m_bounds(data.bounds())
{
    m_samples.reserve(data.size());
    for (const SurveyPoint &p : data.points())
        m_samples.append(Sample{p.x, p.y, p.depth * m_params.depthScale, p.value});
    buildIndex();
}

void IdwInterpolator::buildIndex()
{
    const int count = m_samples.size();
    if (count == 0)
        return;
    double hi[3];
    for (int a = 0; a < 3; ++a) {
        m_lo[a] = std::numeric_limits<double>::infinity();
        hi[a] = -std::numeric_limits<double>::infinity();
    }
    for (const Sample &s : m_samples) {
        const double c[3] = {s.x, s.y, s.z};
        for (int a = 0; a < 3; ++a) {
            m_lo[a] = std::min(m_lo[a], c[a]);
            hi[a] = std::max(hi[a], c[a]);
        }
    }
    // about four samples per cell, cells as cubic as the extents allow
    double volume = 1.0;
    int axes = 0;
    for (int a = 0; a < 3; ++a)
        if (hi[a] - m_lo[a] > 1e-9) {
            volume *= hi[a] - m_lo[a];
            ++axes;
        }
    const double cells = std::max(1.0, count / 4.0);
    const double edge = axes > 0 ? std::pow(volume / cells, 1.0 / axes) : 1.0;
    for (int a = 0; a < 3; ++a) {
        const double size = hi[a] - m_lo[a];
        m_n[a] = (count <= 32 || size <= 1e-9 || edge <= 0) ? 1
                                                            : std::max(1, std::min(128, int(std::ceil(size / edge))));
        m_cell[a] = (m_n[a] > 1) ? size / m_n[a] : 1.0;
    }
    const int total = m_n[0] * m_n[1] * m_n[2];
    QVector<int> cellOfSample(count);
    m_cellStart.fill(0, total + 1);
    for (int i = 0; i < count; ++i) {
        const Sample &s = m_samples[i];
        const int c = cellOf(0, s.x) + m_n[0] * (cellOf(1, s.y) + m_n[1] * cellOf(2, s.z));
        cellOfSample[i] = c;
        ++m_cellStart[c + 1];
    }
    for (int c = 0; c < total; ++c)
        m_cellStart[c + 1] += m_cellStart[c];
    m_items.resize(count);
    QVector<int> fill = m_cellStart;
    for (int i = 0; i < count; ++i)  // input order within each cell
        m_items[fill[cellOfSample[i]]++] = i;
}

int IdwInterpolator::cellOf(int axis, double c) const
{
    if (m_n[axis] <= 1)
        return 0;
    const double u = std::floor((c - m_lo[axis]) / m_cell[axis]);
    if (!(u > 0))  // also NaN
        return 0;
    return u >= m_n[axis] - 1 ? m_n[axis] - 1 : int(u);
}

bool IdwInterpolator::interpolate(double x, double y, double depth, double *out) const
{
    if (m_samples.isEmpty())
        return false;
    const double z = depth * m_params.depthScale;
    const double r2max = m_params.radius > 0 ? m_params.radius * m_params.radius
                                             : std::numeric_limits<double>::infinity();
    const int k = m_params.maxNeighbors > 0 ? std::min(m_params.maxNeighbors, m_samples.size())
                                            : m_samples.size();

    // The k nearest, ordered by (squared distance, input index): the same samples, in the
    // same order, as a scan over all samples keeping the earlier one of equal distances.
    struct Hit { double d2; int index; double v; };
    auto before = [](const Hit &a, const Hit &b) { return a.d2 < b.d2 || (a.d2 == b.d2 && a.index < b.index); };
    QVector<Hit> best;
    best.reserve(k + 1);
    int exact = -1;  // earliest sample sitting on the query point

    const double q[3] = {x, y, z};
    const int home[3] = {cellOf(0, x), cellOf(1, y), cellOf(2, z)};
    auto visit = [&](int ci, int cj, int ck) {
        const int c = ci + m_n[0] * (cj + m_n[1] * ck);
        for (int t = m_cellStart[c]; t < m_cellStart[c + 1]; ++t) {
            const int i = m_items[t];
            const Sample &s = m_samples[i];
            const double dx = s.x - x, dy = s.y - y, dz = s.z - z;
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < 1e-18) {
                if (exact < 0 || i < exact)
                    exact = i;
                continue;
            }
            if (d2 > r2max)
                continue;
            const Hit h{d2, i, s.v};
            if (best.size() == k && !before(h, best.last()))
                continue;
            best.insert(std::upper_bound(best.begin(), best.end(), h, before), h);
            if (best.size() > k)
                best.removeLast();
        }
    };

    const int maxRing = std::max(m_n[0], std::max(m_n[1], m_n[2]));
    for (int r = 0; r <= maxRing; ++r) {
        const int i0 = std::max(0, home[0] - r), i1 = std::min(m_n[0] - 1, home[0] + r);
        const int j0 = std::max(0, home[1] - r), j1 = std::min(m_n[1] - 1, home[1] + r);
        const int k0 = home[2] - r, k1 = home[2] + r;
        for (int ci = i0; ci <= i1; ++ci)
            for (int cj = j0; cj <= j1; ++cj) {
                if (std::abs(ci - home[0]) == r || std::abs(cj - home[1]) == r) {
                    for (int ck = std::max(0, k0); ck <= std::min(m_n[2] - 1, k1); ++ck)
                        visit(ci, cj, ck);
                } else {  // inside the ring: only its top and bottom faces are new
                    if (k0 >= 0)
                        visit(ci, cj, k0);
                    if (r > 0 && k1 <= m_n[2] - 1)
                        visit(ci, cj, k1);
                }
            }
        // every sample not visited yet lies beyond one of the faces with cells behind it
        double reach = std::numeric_limits<double>::infinity();
        for (int a = 0; a < 3; ++a) {
            if (home[a] - r - 1 >= 0)
                reach = std::min(reach, std::max(0.0, q[a] - (m_lo[a] + (home[a] - r) * m_cell[a])));
            if (home[a] + r + 1 <= m_n[a] - 1)
                reach = std::min(reach, std::max(0.0, m_lo[a] + (home[a] + r + 1) * m_cell[a] - q[a]));
        }
        if (std::isinf(reach))
            break;  // all cells visited
        const double reach2 = reach * reach * (1.0 - 1e-9);  // leave room for rounding
        if (exact >= 0) {
            if (reach2 > 1e-18)
                break;  // no other sample on the point can be ahead
            continue;
        }
        if (reach2 > r2max)
            break;
        if (best.size() == k && reach2 > best.last().d2)
            break;
    }
    if (exact >= 0) {
        *out = m_samples[exact].v;
        return true;
    }
    if (best.isEmpty())
        return false;

    const double halfPower = m_params.power * 0.5;
    double wsum = 0.0, vsum = 0.0;
    for (const Hit &h : best) {
        const double w = 1.0 / std::pow(h.d2, halfPower);
        wsum += w;
        vsum += w * h.v;
    }
    *out = vsum / wsum;
    return true;
}

VoxelGrid IdwInterpolator::buildGrid(int nx, int ny, int nz) const
{
    if (m_samples.isEmpty() || !m_bounds.valid || nx < 1 || ny < 1 || nz < 1)
        return VoxelGrid();
    auto step = [](double size, int n) { return n > 1 ? size / (n - 1) : 0.0; };
    const QVector3D origin(m_bounds.minX, m_bounds.minY, m_bounds.minDepth);
    const QVector3D spacing(step(m_bounds.sizeX(), nx), step(m_bounds.sizeY(), ny), step(m_bounds.sizeDepth(), nz));
    VoxelGrid g(nx, ny, nz, origin, spacing);
    for (int kk = 0; kk < nz; ++kk)
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const QVector3D p = g.position(i, j, kk);
                double v = 0;
                if (interpolate(p.x(), p.y(), p.z(), &v))
                    g.setValue(i, j, kk, float(v));
            }
    return g;
}

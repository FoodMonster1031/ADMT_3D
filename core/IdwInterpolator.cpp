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

    // Keep the k nearest (squared distance, value) in a small sorted array.
    struct Hit { double d2, v; };
    QVector<Hit> best;
    best.reserve(k + 1);
    for (const Sample &s : m_samples) {
        const double dx = s.x - x, dy = s.y - y, dz = s.z - z;
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < 1e-18) {
            *out = s.v;  // exact hit
            return true;
        }
        if (d2 > r2max)
            continue;
        if (best.size() == k && d2 >= best.last().d2)
            continue;
        auto pos = std::upper_bound(best.begin(), best.end(), d2,
                                    [](double a, const Hit &h) { return a < h.d2; });
        best.insert(pos, Hit{d2, s.v});
        if (best.size() > k)
            best.removeLast();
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

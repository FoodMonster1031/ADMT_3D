#include "Contours.h"
#include <algorithm>
#include <cmath>

double Contours::niceInterval(double range, int targetLines)
{
    if (!(range > 0) || targetLines < 1)
        return 1.0;
    const double raw = range / targetLines;
    const double decade = std::pow(10.0, std::floor(std::log10(raw)));
    double best = decade, bestDist = 1e300;
    for (double m : {1.0, 2.0, 5.0, 10.0}) {
        const double d = std::fabs(std::log(m * decade / raw));  // nearest in log space
        if (d < bestDist) {
            bestDist = d;
            best = m * decade;
        }
    }
    return best;
}

QVector<double> Contours::levels(double minElevation, double maxElevation, double interval)
{
    QVector<double> out;
    if (!(interval > 0) || !(maxElevation > minElevation))
        return out;
    const double eps = interval * 1e-9;
    const long long first = (long long)std::floor(minElevation / interval) + 1;
    for (long long k = first;; ++k) {
        const double level = k * interval;
        if (level <= minElevation + eps)
            continue;
        if (level >= maxElevation - eps || out.size() > 100000)
            break;
        out << level;
    }
    return out;
}

bool Contours::isMajor(double level, double interval, int every)
{
    if (!(interval > 0) || every < 1)
        return false;
    const double ratio = level / interval;
    const double k = std::round(ratio);
    if (std::fabs(ratio - k) > 1e-6)
        return false;
    return std::fmod(std::fabs(k), double(every)) == 0.0;
}

ContourSet Contours::trace(const TerrainSurface &t, double interval, int majorEvery)
{
    ContourSet c;
    if (!t.isValid())
        return c;
    c.interval = interval > 0 ? interval : niceInterval(t.maxElevation() - t.minElevation());
    c.levels = levels(t.minElevation(), t.maxElevation(), c.interval);
    for (double l : c.levels)
        c.major << isMajor(l, c.interval, majorEvery);

    for (int li = 0; li < c.levels.size(); ++li) {
        const double L = c.levels[li];
        for (int j = 0; j + 1 < t.ny(); ++j)
            for (int i = 0; i + 1 < t.nx(); ++i) {
                // corners counter-clockwise: 0 (i,j) 1 (i+1,j) 2 (i+1,j+1) 3 (i,j+1)
                const double h[4] = {t.height(i, j), t.height(i + 1, j), t.height(i + 1, j + 1),
                                     t.height(i, j + 1)};
                const double px[4] = {t.nodeX(i), t.nodeX(i + 1), t.nodeX(i + 1), t.nodeX(i)};
                const double py[4] = {t.nodeY(j), t.nodeY(j), t.nodeY(j + 1), t.nodeY(j + 1)};
                int mask = 0;
                for (int k = 0; k < 4; ++k)
                    if (h[k] >= L)
                        mask |= 1 << k;
                if (mask == 0 || mask == 15)
                    continue;
                // crossing point on edge e (corner e -> corner e+1)
                double ex[4], ey[4];
                bool cross[4];
                for (int e = 0; e < 4; ++e) {
                    const int a = e, b = (e + 1) % 4;
                    cross[e] = (h[a] >= L) != (h[b] >= L);
                    if (cross[e]) {
                        const double f = (L - h[a]) / (h[b] - h[a]);
                        ex[e] = px[a] + (px[b] - px[a]) * f;
                        ey[e] = py[a] + (py[b] - py[a]) * f;
                    }
                }
                auto addSeg = [&](int e0, int e1) {
                    // a node exactly on the level gives two crossings at that node: no line
                    if (std::hypot(ex[e1] - ex[e0], ey[e1] - ey[e0]) <= 1e-9 * (std::fabs(px[1] - px[0]) + 1.0))
                        return;
                    c.segments.append(ContourSegment{ex[e0], ey[e0], ex[e1], ey[e1], L, li});
                };
                if (mask == 5 || mask == 10) {
                    // saddle: the centre value decides which corners are connected
                    const double centre = (h[0] + h[1] + h[2] + h[3]) * 0.25;
                    const bool centreAbove = centre >= L;
                    // corners 0 and 2 above (mask 5): centre above joins them, so cut off 1 and 3
                    if ((mask == 5) == centreAbove) {
                        addSeg(0, 1);  // around corner 1
                        addSeg(2, 3);  // around corner 3
                    } else {
                        addSeg(3, 0);  // around corner 0
                        addSeg(1, 2);  // around corner 2
                    }
                    continue;
                }
                int found[2], n = 0;
                for (int e = 0; e < 4 && n < 2; ++e)
                    if (cross[e])
                        found[n++] = e;
                if (n == 2)
                    addSeg(found[0], found[1]);
            }
    }

    // one label per major level: at the middle segment of that level (in x, then y)
    for (int li = 0; li < c.levels.size(); ++li) {
        if (!c.major[li])
            continue;
        QVector<const ContourSegment *> segs;
        for (const ContourSegment &s : c.segments)
            if (s.level == li)
                segs << &s;
        if (segs.isEmpty())
            continue;
        std::sort(segs.begin(), segs.end(), [](const ContourSegment *a, const ContourSegment *b) {
            const double ax = a->x0 + a->x1, bx = b->x0 + b->x1;
            return ax != bx ? ax < bx : (a->y0 + a->y1) < (b->y0 + b->y1);
        });
        const ContourSegment *s = segs[segs.size() / 2];
        c.labels.append(ContourLabel{s->x0, s->y0, s->elevation});  // an endpoint lies exactly on the surface
    }
    return c;
}

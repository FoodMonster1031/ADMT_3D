#include <QtTest>
#include <cmath>
#include <limits>
#include <random>
#include <QElapsedTimer>
#include "IdwInterpolator.h"

static SurveyDataset makeData()
{
    SurveyDataset d;
    const double xs[] = {0, 10};
    const double ys[] = {0, 10};
    const double ds[] = {10, 20};
    for (double x : xs)
        for (double y : ys)
            for (double z : ds) {
                SurveyPoint p;
                p.x = x; p.y = y; p.depth = z;
                p.value = x + 2 * y + 3 * z;  // simple field
                d.add(p);
            }
    return d;
}

// Reference: the plain search over every sample, nearest first, ties kept in input order.
static bool bruteForce(const SurveyDataset &d, const IdwParams &p, double x, double y, double depth, double *out)
{
    struct Hit { double d2, v; };
    QVector<Hit> best;
    const int k = p.maxNeighbors > 0 ? qMin(p.maxNeighbors, d.size()) : d.size();
    const double r2max = p.radius > 0 ? p.radius * p.radius : std::numeric_limits<double>::infinity();
    for (const SurveyPoint &s : d.points()) {
        const double dx = s.x - x, dy = s.y - y, dz = s.depth * p.depthScale - depth * p.depthScale;
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < 1e-18) { *out = s.value; return true; }
        if (d2 > r2max) continue;
        int pos = best.size();
        while (pos > 0 && best[pos - 1].d2 > d2) --pos;
        best.insert(pos, Hit{d2, s.value});
        if (best.size() > k) best.removeLast();
    }
    if (best.isEmpty()) return false;
    double ws = 0, vs = 0;
    for (const Hit &h : best) { const double w = 1.0 / std::pow(h.d2, p.power * 0.5); ws += w; vs += w * h.v; }
    *out = vs / ws;
    return true;
}

// A survey-like layout: nl lines x ns stations x nd depths, values varying smoothly.
static SurveyDataset survey(int nl, int ns, int nd, double stationStep = 5, double lineStep = 20)
{
    SurveyDataset d;
    for (int l = 0; l < nl; ++l)
        for (int s = 0; s < ns; ++s)
            for (int k = 1; k <= nd; ++k) {
                SurveyPoint p;
                p.x = s * stationStep; p.y = l * lineStep; p.depth = 10.0 * k;
                p.value = std::sin(p.x * 0.05) + std::cos(p.y * 0.03) + 0.01 * p.depth;
                d.add(p);
            }
    return d;
}

class TstIdw : public QObject
{
    Q_OBJECT
private slots:
    void exactAtSamplePoints()
    {
        SurveyDataset d = makeData();
        IdwInterpolator idw(d);
        for (const SurveyPoint &p : d.points()) {
            double v = 0;
            QVERIFY(idw.interpolate(p.x, p.y, p.depth, &v));
            QCOMPARE(v, p.value);
        }
    }

    void boundedBySampleRange()
    {
        SurveyDataset d = makeData();
        IdwInterpolator idw(d);
        for (double x = -5; x <= 15; x += 2.5)
            for (double z = 5; z <= 25; z += 2.5) {
                double v = 0;
                QVERIFY(idw.interpolate(x, 5, z, &v));
                QVERIFY(v >= d.minValue() - 1e-9 && v <= d.maxValue() + 1e-9);
            }
    }

    void centreOfSymmetricCubeIsMean()
    {
        SurveyDataset d = makeData();
        IdwParams p;
        p.maxNeighbors = 0;
        IdwInterpolator idw(d, p);
        double v = 0;
        QVERIFY(idw.interpolate(5, 5, 15, &v));
        double mean = 0;
        for (const SurveyPoint &s : d.points()) mean += s.value;
        mean /= d.size();
        QVERIFY(qAbs(v - mean) < 1e-9);
    }

    void radiusLimitsSearch()
    {
        SurveyDataset d = makeData();
        IdwParams p;
        p.radius = 1.0;
        IdwInterpolator idw(d, p);
        double v = -1;
        QVERIFY(!idw.interpolate(5, 5, 15, &v));
        QCOMPARE(v, -1.0);
        QVERIFY(idw.interpolate(0.5, 0, 10, &v));
        QCOMPARE(v, 10.0 * 3);  // only sample (0,0,10) in range
    }

    void nearestNeighbourWhenK1()
    {
        SurveyDataset d = makeData();
        IdwParams p;
        p.maxNeighbors = 1;
        IdwInterpolator idw(d, p);
        double v = 0;
        QVERIFY(idw.interpolate(9, 9, 19, &v));
        QCOMPARE(v, 10.0 + 20.0 + 60.0);
    }

    void depthScaleChangesNeighbours()
    {
        // Two samples: one 4 m away horizontally, one 3 m away in depth.
        SurveyDataset d;
        SurveyPoint a; a.x = 4; a.depth = 0; a.value = 1; d.add(a);
        SurveyPoint b; b.x = 0; b.depth = 3; b.value = 2; d.add(b);
        IdwParams p; p.maxNeighbors = 1;
        double v = 0;
        QVERIFY(IdwInterpolator(d, p).interpolate(0, 0, 0, &v));
        QCOMPARE(v, 2.0);
        p.depthScale = 2.0;  // depth 3 -> 6 effective
        QVERIFY(IdwInterpolator(d, p).interpolate(0, 0, 0, &v));
        QCOMPARE(v, 1.0);
    }

    void buildGridSpansBounds()
    {
        SurveyDataset d = makeData();
        IdwInterpolator idw(d);
        VoxelGrid g = idw.buildGrid(3, 3, 3);
        QCOMPARE(g.nx(), 3);
        QCOMPARE(g.count(), 27);
        QCOMPARE(g.origin(), QVector3D(0, 0, 10));
        QCOMPARE(g.spacing(), QVector3D(5, 5, 5));
        QCOMPARE(double(g.value(0, 0, 0)), 30.0);
        QCOMPARE(double(g.value(2, 2, 2)), 10.0 + 20.0 + 60.0);
    }

    void searchMatchesEverySampleSearch()
    {
        // the neighbour search must pick exactly what a search over all samples picks,
        // also for the many ties a regular survey layout has, and outside the data
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> ux(-30, 180), uy(-30, 130), ud(-10, 330);
        const SurveyDataset regular = survey(6, 31, 30);
        SurveyDataset scattered;
        for (int i = 0; i < 3000; ++i) {
            SurveyPoint p;
            p.x = ux(rng); p.y = uy(rng); p.depth = ud(rng); p.value = p.x - p.y + 0.1 * p.depth;
            scattered.add(p);
        }
        const SurveyDataset sets[2] = {regular, scattered};
        IdwParams variants[4];
        variants[1].maxNeighbors = 1;
        variants[2].maxNeighbors = 8; variants[2].radius = 25;
        variants[3].maxNeighbors = 20; variants[3].depthScale = 3; variants[3].power = 3;
        for (const SurveyDataset &d : sets)
            for (const IdwParams &p : variants) {
                IdwInterpolator idw(d, p);
                for (int q = 0; q < 400; ++q) {
                    double x = ux(rng), y = uy(rng), depth = ud(rng);
                    if (q % 4 == 0) {  // on the survey's own lattice: many equal distances
                        x = 2.5 * int(x / 2.5); y = 10.0 * int(y / 10.0); depth = 5.0 * int(depth / 5.0);
                    }
                    double a = -1, b = -1;
                    const bool okA = idw.interpolate(x, y, depth, &a);
                    const bool okB = bruteForce(d, p, x, y, depth, &b);
                    QCOMPARE(okA, okB);
                    if (okA)
                        QVERIFY2(a == b, qPrintable(QString("%1,%2,%3: %4 vs %5").arg(x).arg(y).arg(depth)
                                                    .arg(a, 0, 'g', 17).arg(b, 0, 'g', 17)));
                }
            }
    }

    void largeSurveyGridIsFast()
    {
        // 13 lines x 61 stations x 30 depths onto a 61 x 25 x 30 grid: a search over all
        // samples per voxel takes seconds; the indexed search must not
        const SurveyDataset d = survey(13, 61, 30);
        QElapsedTimer t;
        t.start();
        const VoxelGrid g = IdwInterpolator(d).buildGrid(61, 25, 30);
        QVERIFY(!g.isEmpty());
        QVERIFY2(t.elapsed() < 1500, qPrintable(QString("%1 ms").arg(t.elapsed())));
    }

    void buildGridOnEmptyDataIsEmpty()
    {
        SurveyDataset d;
        QVERIFY(IdwInterpolator(d).buildGrid(4, 4, 4).isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstIdw)
#include "tst_idw.moc"

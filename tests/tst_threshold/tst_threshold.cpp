#include <QtTest>
#include <limits>
#include "ThresholdFilter.h"

class TstThreshold : public QObject
{
    Q_OBJECT
private slots:
    void passes()
    {
        QVERIFY(ThresholdFilter::passes(1.0, 2.0, ThresholdFilter::Below));
        QVERIFY(!ThresholdFilter::passes(3.0, 2.0, ThresholdFilter::Below));
        QVERIFY(ThresholdFilter::passes(2.0, 2.0, ThresholdFilter::Below));  // inclusive
        QVERIFY(ThresholdFilter::passes(3.0, 2.0, ThresholdFilter::Above));
        QVERIFY(ThresholdFilter::passes(2.0, 2.0, ThresholdFilter::Above));
        QVERIFY(ThresholdFilter::passes(-1e9, 2.0, ThresholdFilter::All));
        QVERIFY(!ThresholdFilter::passes(qQNaN(), 2.0, ThresholdFilter::All));
        QVERIFY(!ThresholdFilter::passes(qQNaN(), 2.0, ThresholdFilter::Below));
    }

    void inBandIsInclusiveAndOpenEnded()
    {
        const double inf = std::numeric_limits<double>::infinity();
        QVERIFY(ThresholdFilter::inBand(5.0, 2.0, 8.0));
        QVERIFY(ThresholdFilter::inBand(2.0, 2.0, 8.0));
        QVERIFY(ThresholdFilter::inBand(8.0, 2.0, 8.0));
        QVERIFY(!ThresholdFilter::inBand(1.9, 2.0, 8.0));
        QVERIFY(!ThresholdFilter::inBand(8.1, 2.0, 8.0));
        QVERIFY(ThresholdFilter::inBand(-1e30, -inf, 8.0));   // no lower limit
        QVERIFY(ThresholdFilter::inBand(1e30, 2.0, inf));     // no upper limit
        QVERIFY(!ThresholdFilter::inBand(qQNaN(), -inf, inf));
    }

    void filterPointsInBand()
    {
        SurveyDataset d;
        for (int i = 0; i < 10; ++i) {
            SurveyPoint p;
            p.value = i;
            d.add(p);
        }
        QCOMPARE(ThresholdFilter::filterPoints(d, 3.0, 5.0), QVector<int>() << 3 << 4 << 5);
        VoxelGrid g(3, 1, 1, QVector3D(), QVector3D(1, 1, 1));
        g.setValue(0, 0, 0, 1.f);
        g.setValue(1, 0, 0, qQNaN());
        g.setValue(2, 0, 0, 4.f);
        QCOMPARE(ThresholdFilter::filterVoxels(g, 0.0, 2.0), QVector<int>() << 0);
    }

    void filterPoints()
    {
        SurveyDataset d;
        for (int i = 0; i < 10; ++i) {
            SurveyPoint p;
            p.value = i;
            d.add(p);
        }
        QCOMPARE(ThresholdFilter::filterPoints(d, 3, ThresholdFilter::Below), QVector<int>() << 0 << 1 << 2 << 3);
        QCOMPARE(ThresholdFilter::filterPoints(d, 8, ThresholdFilter::Above), QVector<int>() << 8 << 9);
        QCOMPARE(ThresholdFilter::filterPoints(d, 0, ThresholdFilter::All).size(), 10);
    }

    void filterVoxelsSkipsNaN()
    {
        VoxelGrid g(2, 2, 1, QVector3D(), QVector3D(1, 1, 1));
        g.setValue(0, 0, 0, 1);
        g.setValue(1, 0, 0, 5);
        g.setValue(0, 1, 0, 9);
        // (1,1,0) stays NaN
        QCOMPARE(ThresholdFilter::filterVoxels(g, 5, ThresholdFilter::Above), QVector<int>() << 1 << 2);
        QCOMPARE(ThresholdFilter::filterVoxels(g, 0, ThresholdFilter::All).size(), 3);
    }
};

QTEST_APPLESS_MAIN(TstThreshold)
#include "tst_threshold.moc"

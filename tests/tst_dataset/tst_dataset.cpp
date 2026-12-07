#include <QtTest>
#include "SurveyDataset.h"

static SurveyPoint pt(const char *line, double x, double y, double d, double v)
{
    SurveyPoint p;
    p.lineId = line;
    p.x = x;
    p.y = y;
    p.depth = d;
    p.value = v;
    return p;
}

class TstDataset : public QObject
{
    Q_OBJECT
private slots:
    void emptyDataset()
    {
        SurveyDataset d;
        QVERIFY(d.isEmpty());
        QVERIFY(!d.bounds().valid);
        QVERIFY(d.lineIds().isEmpty());
    }

    void boundsAndRange()
    {
        SurveyDataset d;
        d.add(pt("L02", 10, 20, 50, 3.0));
        d.add(pt("L01", -5, 0, 10, 9.0));
        d.add(pt("L02", 30, 20, 300, -1.0));
        Bounds b = d.bounds();
        QVERIFY(b.valid);
        QCOMPARE(b.minX, -5.0);
        QCOMPARE(b.maxX, 30.0);
        QCOMPARE(b.minY, 0.0);
        QCOMPARE(b.maxY, 20.0);
        QCOMPARE(b.minDepth, 10.0);
        QCOMPARE(b.maxDepth, 300.0);
        QCOMPARE(b.sizeX(), 35.0);
        QCOMPARE(d.minValue(), -1.0);
        QCOMPARE(d.maxValue(), 9.0);
    }

    void lineIdsSortedUnique()
    {
        SurveyDataset d;
        d.add(pt("L03", 0, 0, 0, 0));
        d.add(pt("L01", 0, 0, 0, 0));
        d.add(pt("L03", 0, 0, 0, 0));
        QCOMPARE(d.lineIds(), QStringList() << "L01" << "L03");
        QCOMPARE(d.pointsForLine("L03").size(), 2);
        QCOMPARE(d.pointsForLine("nope").size(), 0);
    }

    void valueLabel()
    {
        SurveyDataset d;
        QCOMPARE(d.valueName(), QString("Value"));
        QCOMPARE(d.valueLabel(), QString("Value"));
        d.setValueInfo("Resistivity", QString::fromUtf8("Ω·m"));
        QCOMPARE(d.valueLabel(), QString::fromUtf8("Resistivity (Ω·m)"));
        SurveyDataset e;
        e.append(d);  // empty dataset adopts the label of appended data
        QCOMPARE(e.valueName(), QString("Resistivity"));
    }

    void percentileInterpolates()
    {
        SurveyDataset d;
        for (int i = 0; i <= 100; ++i)
            d.add(pt("L", i, 0, 10, i));   // values 0..100
        QCOMPARE(d.valuePercentile(0), 0.0);
        QCOMPARE(d.valuePercentile(100), 100.0);
        QCOMPARE(d.valuePercentile(50), 50.0);
        QCOMPARE(d.valuePercentile(2.5), 2.5);
        QCOMPARE(SurveyDataset().valuePercentile(50), 0.0);
    }

    void robustPercentileIgnoresSpikes()
    {
        SurveyDataset d;
        for (int i = 0; i < 100; ++i)
            d.add(pt("L", i, 0, 10, i));
        d.add(pt("L", 0, 0, 20, 1e6));      // one spike
        QCOMPARE(d.maxValue(), 1e6);
        QVERIFY(d.valuePercentile(98) < 100.0);
    }

    void appendAndClear()
    {
        SurveyDataset a, b;
        a.add(pt("L01", 0, 0, 0, 1));
        b.add(pt("L02", 1, 1, 1, 2));
        a.append(b);
        QCOMPARE(a.size(), 2);
        a.clear();
        QVERIFY(a.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TstDataset)
#include "tst_dataset.moc"

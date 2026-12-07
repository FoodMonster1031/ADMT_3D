#include <QtTest>
#include "ColorMap.h"

// 90 readings packed into 10..20, 10 readings spread over 38..200.
static QVector<double> skewed()
{
    QVector<double> v;
    for (int i = 0; i < 90; ++i)
        v << 10.0 + 10.0 * i / 89.0;
    for (int i = 0; i < 10; ++i)
        v << 20.0 + 180.0 * (i + 1) / 10.0;
    return v;
}

// Breaks at 1, 10 and 100 ohm-m -> four classes over 0.001 .. 1000.
static ColorMap classMap(double mn = 0.001, double mx = 1000.0)
{
    ColorMap c(ColorMap::Jet, mn, mx);
    c.setScale(ColorMap::Classes);
    c.setClassBreaks(QVector<double>() << 1.0 << 10.0 << 100.0);
    return c;
}

class TstColorMap : public QObject
{
    Q_OBJECT
private slots:
    void normalizeClamps()
    {
        ColorMap c(ColorMap::Jet, 10.0, 20.0);
        QCOMPARE(c.normalize(10.0), 0.0);
        QCOMPARE(c.normalize(20.0), 1.0);
        QCOMPARE(c.normalize(15.0), 0.5);
        QCOMPARE(c.normalize(-100.0), 0.0);
        QCOMPARE(c.normalize(100.0), 1.0);
    }

    void degenerateRangeIsSafe()
    {
        ColorMap c(ColorMap::Jet, 5.0, 5.0);
        QCOMPARE(c.normalize(5.0), 0.5);
        QVERIFY(c.map(5.0).isValid());
    }

    void reversedRangeIsSwapped()
    {
        ColorMap c(ColorMap::Grayscale, 20.0, 10.0);
        QCOMPARE(c.minValue(), 10.0);
        QCOMPARE(c.maxValue(), 20.0);
    }

    void jetEndpoints()
    {
        ColorMap c(ColorMap::Jet, 0, 1);
        QColor lo = c.map(0.0), hi = c.map(1.0), mid = c.map(0.5);
        QVERIFY(lo.blue() > 100 && lo.red() == 0);   // dark blue
        QVERIFY(hi.red() > 100 && hi.blue() == 0);   // dark red
        QVERIFY(mid.green() > 200);                  // green/yellow centre
    }

    void grayscaleIsLinear()
    {
        ColorMap c(ColorMap::Grayscale, 0, 1);
        QCOMPARE(c.map(0.0), QColor(0, 0, 0));
        QCOMPARE(c.map(1.0), QColor(255, 255, 255));
        QColor m = c.map(0.5);
        QVERIFY(qAbs(m.red() - 128) <= 1);
        QCOMPARE(m.red(), m.green());
    }

    void viridisEndpoints()
    {
        ColorMap c(ColorMap::Viridis, 0, 1);
        QColor lo = c.map(0.0), hi = c.map(1.0);
        QVERIFY(lo.red() > 60 && lo.green() < 10 && lo.blue() > 70);  // #440154
        QVERIFY(hi.red() > 240 && hi.green() > 220 && hi.blue() < 50); // #fde725
    }

    void nanMapsToValidColor()
    {
        ColorMap c(ColorMap::Viridis, 0, 1);
        QVERIFY(c.map(qQNaN()).isValid());
    }

    void logScaleNormalizesByDecade()
    {
        ColorMap c(ColorMap::Jet, 0.001, 1000.0);
        c.setScale(ColorMap::Log);
        QCOMPARE(c.scale(), ColorMap::Log);
        QVERIFY(qAbs(c.normalize(1.0) - 0.5) < 1e-9);
        QVERIFY(qAbs(c.normalize(0.01) - 1.0 / 6.0) < 1e-9);
        QCOMPARE(c.normalize(0.001), 0.0);
        QCOMPARE(c.normalize(1000.0), 1.0);
    }

    void logScaleHandlesNonPositiveValues()
    {
        ColorMap c(ColorMap::Jet, 0.0, 200.0);
        c.setScale(ColorMap::Log);
        QCOMPARE(c.normalize(0.0), 0.0);
        QCOMPARE(c.normalize(-5.0), 0.0);
        QCOMPARE(c.normalize(200.0), 1.0);
        const double t = c.normalize(0.5);
        QVERIFY(t > 0.0 && t < 1.0);
    }

    void valueAtInvertsNormalize_data()
    {
        QTest::addColumn<int>("scale");
        QTest::newRow("linear") << int(ColorMap::Linear);
        QTest::newRow("log") << int(ColorMap::Log);
    }

    void valueAtInvertsNormalize()
    {
        QFETCH(int, scale);
        ColorMap c(ColorMap::Jet, 0.00025, 200.0);
        c.setScale(ColorMap::Scale(scale));
        QVERIFY(qAbs(c.valueAt(0.0) - 0.00025) < 1e-12);
        QVERIFY(qAbs(c.valueAt(1.0) - 200.0) < 1e-9);
        for (double t : {0.1, 0.33, 0.5, 0.9})
            QVERIFY2(qAbs(c.normalize(c.valueAt(t)) - t) < 1e-9, qPrintable(QString::number(t)));
    }

    void logTicksAreDecades()
    {
        ColorMap c(ColorMap::Jet, 0.00025, 200.0);
        c.setScale(ColorMap::Log);
        const QVector<double> t = c.ticks();
        QCOMPARE(t.size(), 6);  // 0.001 .. 100
        QVERIFY(qAbs(t.first() - 0.001) < 1e-12);
        QVERIFY(qAbs(t.last() - 100.0) < 1e-9);
    }

    void narrowLogRangeStillHasTicks()
    {
        ColorMap c(ColorMap::Jet, 20.0, 90.0);  // no decade inside
        c.setScale(ColorMap::Log);
        const QVector<double> t = c.ticks();
        QVERIFY(t.size() >= 2);
        QVERIFY(qAbs(t.first() - 20.0) < 1e-9);
        QVERIFY(qAbs(t.last() - 90.0) < 1e-9);
    }

    void linearTicksSpanRange()
    {
        ColorMap c(ColorMap::Jet, 0.0, 200.0);
        const QVector<double> t = c.ticks();
        QCOMPARE(t.size(), 6);
        QCOMPARE(t.first(), 0.0);
        QCOMPARE(t.last(), 200.0);
    }

    void formatValueKeepsSmallNumbersReadable()
    {
        QCOMPARE(ColorMap::formatValue(0.0), QString("0"));
        QCOMPARE(ColorMap::formatValue(0.00045), QString("0.00045"));
        QCOMPARE(ColorMap::formatValue(0.000123456), QString("0.000123"));
        QCOMPARE(ColorMap::formatValue(197.53), QString("198"));
        QCOMPARE(ColorMap::formatValue(12.345), QString("12.3"));
    }

    void suggestsLogForWideRanges()
    {
        QCOMPARE(ColorMap::suggestScale(0.0003, 200.0), ColorMap::Log);
        QCOMPARE(ColorMap::suggestScale(80.0, 180.0), ColorMap::Linear);
        QCOMPARE(ColorMap::suggestScale(0.0, 200.0), ColorMap::Linear);  // log undefined at 0
    }

    void namesMatchEnum()
    {
        QCOMPARE(ColorMap::names().size(), 4);
        QCOMPARE(ColorMap::names().at(ColorMap::Viridis), QString("Viridis"));
    }

    void scaleNamesMatchEnum()
    {
        QCOMPARE(ColorMap::scaleNames().size(), 4);
        QCOMPARE(ColorMap::scaleNames().at(ColorMap::Log), QString("Logarithmic"));
        QCOMPARE(ColorMap::scaleNames().at(ColorMap::EqualCount), QString("Equal-count"));
        QCOMPARE(ColorMap::scaleNames().at(ColorMap::Classes), QString("Classes"));
    }

    // ------------------------------------------------------------ equal-count
    void equalCountGivesColoursByNumberOfReadings()
    {
        ColorMap c(ColorMap::Jet, 10.0, 200.0);
        c.setScale(ColorMap::EqualCount);
        c.setDistribution(skewed());
        QVERIFY(c.hasDistribution());
        // 90 % of the readings are <= 20, so 20 sits at 90 % of the colours (linear would give 5 %).
        QVERIFY2(qAbs(c.normalize(20.0) - 89.0 / 99.0) < 1e-9, qPrintable(QString::number(c.normalize(20.0))));
        QCOMPARE(c.normalize(10.0), 0.0);
        QCOMPARE(c.normalize(200.0), 1.0);
        QCOMPARE(c.normalize(5.0), 0.0);
        QCOMPARE(c.normalize(500.0), 1.0);
    }

    void equalCountIsMonotonicAndInvertible()
    {
        ColorMap c(ColorMap::Jet, 10.0, 200.0);
        c.setScale(ColorMap::EqualCount);
        c.setDistribution(skewed());
        QCOMPARE(c.valueAt(0.0), 10.0);
        QCOMPARE(c.valueAt(1.0), 200.0);
        double prev = -1.0;
        for (double v : {11.0, 15.0, 19.5, 50.0, 150.0, 199.0}) {
            const double t = c.normalize(v);
            QVERIFY(t > prev);
            prev = t;
            QVERIFY2(qAbs(c.valueAt(t) - v) < 1e-6, qPrintable(QString::number(v)));
        }
    }

    void equalCountFollowsTheColourRange()
    {
        ColorMap c(ColorMap::Jet, 10.0, 20.0);  // narrower than the data
        c.setScale(ColorMap::EqualCount);
        c.setDistribution(skewed());
        QCOMPARE(c.normalize(10.0), 0.0);
        QCOMPARE(c.normalize(20.0), 1.0);
        QVERIFY(qAbs(c.normalize(15.0) - 0.5) < 0.02);  // evenly spread readings inside the range
    }

    void equalCountWithoutDataFallsBackToSuggestedScale()
    {
        ColorMap c(ColorMap::Jet, 0.001, 1000.0);
        c.setScale(ColorMap::EqualCount);
        QVERIFY(!c.hasDistribution());
        QVERIFY(qAbs(c.normalize(1.0) - 0.5) < 1e-9);  // logarithmic midpoint
        c.setDistribution(QVector<double>() << 5.0 << 5.0 << qQNaN());  // no spread -> still fallback
        QVERIFY(!c.hasDistribution());
        QVERIFY(qAbs(c.normalize(1.0) - 0.5) < 1e-9);
    }

    void equalCountIgnoresNaN()
    {
        ColorMap c(ColorMap::Jet, 10.0, 200.0);
        c.setScale(ColorMap::EqualCount);
        QVector<double> v = skewed();
        v << qQNaN() << qQNaN();
        c.setDistribution(v);
        QVERIFY(qAbs(c.normalize(20.0) - 89.0 / 99.0) < 1e-9);
    }

    void equalCountTicksSpanRange()
    {
        ColorMap c(ColorMap::Jet, 10.0, 200.0);
        c.setScale(ColorMap::EqualCount);
        c.setDistribution(skewed());
        const QVector<double> t = c.ticks();
        QCOMPARE(t.size(), 6);
        QCOMPARE(t.first(), 10.0);
        QCOMPARE(t.last(), 200.0);
        for (int i = 1; i < t.size(); ++i)
            QVERIFY(t[i] > t[i - 1]);
        QVERIFY(t[4] < 21.0);  // 80 % of the readings are below ~19
    }

    // ------------------------------------------------------------ classes
    void classesSplitRangeAtBreaks()
    {
        const ColorMap c = classMap();
        QCOMPARE(c.classCount(), 4);
        QCOMPARE(c.classIndex(0.5), 0);
        QCOMPARE(c.classIndex(1.0), 1);   // a break belongs to the class above it
        QCOMPARE(c.classIndex(5.0), 1);
        QCOMPARE(c.classIndex(50.0), 2);
        QCOMPARE(c.classIndex(500.0), 3);
        QCOMPARE(c.classIndex(1e6), 3);   // clamped
        QCOMPARE(c.classIndex(-1.0), 0);
    }

    void classesUseOneColourPerClass()
    {
        const ColorMap c = classMap();
        QCOMPARE(c.map(2.0), c.map(9.0));
        QCOMPARE(c.map(20.0), c.map(90.0));
        QVERIFY(c.map(0.5) != c.map(5.0));
        QVERIFY(c.map(5.0) != c.map(50.0));
        // classes use the full palette: lowest class = palette start, highest = palette end
        const ColorMap ref(ColorMap::Jet, 0.0, 1.0);
        QCOMPARE(c.map(0.002), ref.mapNormalized(0.0));
        QCOMPARE(c.map(999.0), ref.mapNormalized(1.0));
        // the lookup table (sampled by mapNormalized) is stepped
        QCOMPARE(c.mapNormalized(0.05), c.mapNormalized(0.20));
        QVERIFY(c.mapNormalized(0.20) != c.mapNormalized(0.30));
    }

    void classesNormalizeIsMonotonicAndInvertible()
    {
        const ColorMap c = classMap();
        double prev = -1.0;
        for (double v : {0.002, 0.5, 3.0, 30.0, 300.0, 999.0}) {
            const double t = c.normalize(v);
            QVERIFY(t > prev);
            prev = t;
            QVERIFY2(qAbs(c.valueAt(t) - v) / v < 1e-9, qPrintable(QString::number(v)));
        }
        QVERIFY(qAbs(c.normalize(10.0) - 0.5) < 1e-9);  // break 2 of 3 -> half way
    }

    void classesIgnoreBreaksOutsideRange()
    {
        const ColorMap c = classMap(5.0, 50.0);
        QCOMPARE(c.classCount(), 2);
        QCOMPARE(c.ticks(), QVector<double>() << 5.0 << 10.0 << 50.0);
    }

    void classesTicksAreEdges()
    {
        QCOMPARE(classMap().ticks(), QVector<double>() << 0.001 << 1.0 << 10.0 << 100.0 << 1000.0);
    }

    void classesWithoutBreaksIsOneClass()
    {
        ColorMap c(ColorMap::Jet, 0.0, 10.0);
        c.setScale(ColorMap::Classes);
        c.setClassBreaks(QVector<double>());
        QCOMPARE(c.classCount(), 1);
        QCOMPARE(c.map(1.0), c.map(9.0));
    }

    void classBreaksAreSortedAndUnique()
    {
        ColorMap c;
        c.setClassBreaks(QVector<double>() << 100.0 << 1.0 << 10.0 << 10.0 << qQNaN());
        QCOMPARE(c.classBreaks(), QVector<double>() << 1.0 << 10.0 << 100.0);
    }

    void defaultClassBreaksAreDecades()
    {
        QCOMPARE(ColorMap::defaultClassBreaks(), QVector<double>() << 1.0 << 10.0 << 100.0);
        QCOMPARE(ColorMap().classBreaks(), ColorMap::defaultClassBreaks());
    }

    void parseBreaks_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("ok");
        QTest::addColumn<QVector<double> >("breaks");
        QTest::newRow("commas") << "1, 10, 100" << true << (QVector<double>() << 1 << 10 << 100);
        QTest::newRow("mixed separators, unsorted") << "100;1 10" << true << (QVector<double>() << 1 << 10 << 100);
        QTest::newRow("small numbers") << "1e-3, 0.5" << true << (QVector<double>() << 0.001 << 0.5);
        QTest::newRow("duplicates") << "10, 10, 1" << true << (QVector<double>() << 1 << 10);
        QTest::newRow("empty") << "" << false << QVector<double>();
        QTest::newRow("text") << "1, abc" << false << QVector<double>();
    }

    void parseBreaks()
    {
        QFETCH(QString, text);
        QFETCH(bool, ok);
        QFETCH(QVector<double>, breaks);
        QVector<double> out;
        QCOMPARE(ColorMap::parseBreaks(text, &out), ok);
        if (ok)
            QCOMPARE(out, breaks);
    }

    void formatBreaksRoundTrips()
    {
        const QVector<double> b = QVector<double>() << 0.001 << 1.0 << 10.0 << 100.0;
        QCOMPARE(ColorMap::formatBreaks(b), QString("0.001, 1, 10, 100"));
        QVector<double> back;
        QVERIFY(ColorMap::parseBreaks(ColorMap::formatBreaks(b), &back));
        QCOMPARE(back, b);
    }
};

QTEST_APPLESS_MAIN(TstColorMap)
#include "tst_colormap.moc"

#include <QtTest>
#include <cmath>
#include "CsvLoader.h"

static QString fixture(const char *name) { return QStringLiteral(ADMT_TEST_DATA "/") + QLatin1String(name); }

class TstCsvLoader : public QObject
{
    Q_OBJECT
private slots:
    void detectFormat_data()
    {
        QTest::addColumn<QString>("header");
        QTest::addColumn<int>("format");
        QTest::newRow("long") << "line_id,station,x_m,y_m,depth_m,frequency_hz,potential_mv" << int(CsvLoader::Long);
        QTest::newRow("long-min") << "x_m,y_m,depth_m,potential_mv" << int(CsvLoader::Long);
        QTest::newRow("long-upper") << "X_M,Y_M,DEPTH_M,POTENTIAL_MV" << int(CsvLoader::Long);
        QTest::newRow("xyz-resistivity") << "x,y,z,resistivity" << int(CsvLoader::Long);
        QTest::newRow("xyz-resistivity-upper") << "X, Y, Z, Resistivity" << int(CsvLoader::Long);
        QTest::newRow("xyz-no-value") << "x,y,z" << int(CsvLoader::Unknown);
        QTest::newRow("wide") << "Point,10m,20m" << int(CsvLoader::Wide);
        QTest::newRow("depth-layer") << "x,y,resistivity" << int(CsvLoader::Layer);
        QTest::newRow("depth-layer-semicolon") << "X;Y;Rho" << int(CsvLoader::Layer);
        QTest::newRow("unknown") << "foo,bar" << int(CsvLoader::Unknown);
        QTest::newRow("empty") << "" << int(CsvLoader::Unknown);
    }
    void detectFormat()
    {
        QFETCH(QString, header);
        QFETCH(int, format);
        QCOMPARE(int(CsvLoader::detectFormat(header)), format);
    }

    void loadsValidLongFile()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("valid_long.csv"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.size(), 4);
        const SurveyPoint &p = r.dataset.at(1);
        QCOMPARE(p.lineId, QString("L01"));
        QCOMPARE(p.station, 1);
        QCOMPARE(p.depth, 20.0);
        QCOMPARE(p.frequency, 2828.0);
        QCOMPARE(p.value, 10.0);
        QCOMPARE(r.dataset.at(3).y, 20.0);
    }

    void handlesBomSemicolonCommentsBlankLinesAndColumnOrder()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("reordered_semicolon_bom.csv"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.size(), 2);
        QCOMPARE(r.dataset.at(0).lineId, QString("L03"));
        QCOMPARE(r.dataset.at(0).x, 10.0);
        QCOMPARE(r.dataset.at(0).y, 40.0);
        QCOMPARE(r.dataset.at(0).depth, 30.0);
        QCOMPARE(r.dataset.at(0).value, 7.25);
        QCOMPARE(r.dataset.at(0).station, 0);  // optional column absent
    }

    void reportsMissingColumn()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("missing_column.csv"));
        QVERIFY(!r.ok);
        QVERIFY2(r.error.contains("y_m"), qPrintable(r.error));
        QCOMPARE(r.errorLine, 1);
    }

    void reportsBadNumberWithLine()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("bad_number.csv"));
        QVERIFY(!r.ok);
        QCOMPARE(r.errorLine, 3);
        QVERIFY2(r.error.contains("potential_mv"), qPrintable(r.error));
    }

    void reportsTooFewFields()
    {
        CsvLoadResult r = CsvLoader::loadString("x_m,y_m,depth_m,potential_mv\n1,2,3\n");
        QVERIFY(!r.ok);
        QCOMPARE(r.errorLine, 2);
    }

    void emptyFileIsError()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("empty.csv"));
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
    }

    void missingFileIsError()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("does_not_exist.csv"));
        QVERIFY(!r.ok);
        QVERIFY(!r.error.isEmpty());
    }

    void headerOnlyIsError()
    {
        CsvLoadResult r = CsvLoader::loadString("x_m,y_m,depth_m,potential_mv\n");
        QVERIFY(!r.ok);
    }

    void loadsWideFormatWithOptions()
    {
        WideFormatOptions o;
        o.lineId = "L07";
        o.pointSpacing = 2.0;
        o.lineY = 60.0;
        CsvLoadResult r = CsvLoader::loadFile(fixture("wide.csv"), o);
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.size(), 8);  // one blank cell skipped
        const SurveyPoint &p = r.dataset.at(r.dataset.size() - 1);  // point 3, 30m
        QCOMPARE(p.lineId, QString("L07"));
        QCOMPARE(p.station, 3);
        QCOMPARE(p.x, 4.0);
        QCOMPARE(p.y, 60.0);
        QCOMPARE(p.depth, 30.0);
        QCOMPARE(p.value, 12.0);
    }

    void loadsXyzResistivity()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("xyz_resistivity.csv"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.size(), 6);
        const SurveyPoint &p = r.dataset.at(4);  // 5,0,20,95
        QCOMPARE(p.x, 5.0);
        QCOMPARE(p.y, 0.0);
        QCOMPARE(p.depth, 20.0);  // z = depth below surface
        QCOMPARE(p.value, 95.0);
        QCOMPARE(r.dataset.valueName(), QString("Resistivity"));
        QCOMPARE(r.dataset.valueUnit(), QString::fromUtf8("Ω·m"));
        QCOMPARE(r.dataset.minValue(), 80.0);
        QCOMPARE(r.dataset.maxValue(), 180.0);
    }

    void derivesLineIdsFromYWhenAbsent()
    {
        CsvLoadResult r = CsvLoader::loadString("x,y,z,resistivity\n0,0,10,1\n0,20,10,2\n5,20,10,3\n");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.lineIds(), QStringList() << "Y0" << "Y20");
    }

    void potentialColumnKeepsMvUnit()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("valid_long.csv"));
        QVERIFY(r.ok);
        QCOMPARE(r.dataset.valueName(), QString("Potential"));
        QCOMPARE(r.dataset.valueUnit(), QString("mV"));
    }

    void missingValueColumnNamesAlternatives()
    {
        CsvLoadResult r = CsvLoader::loadString("x,y,z\n0,0,10\n");
        QVERIFY(!r.ok);
        QVERIFY2(r.error.contains("resistivity"), qPrintable(r.error));
    }

    // ---- one CSV per depth level (real ADMT export): depth line + x,y,resistivity
    void loadsDepthLayerFile()
    {
        CsvLoadResult r = CsvLoader::loadFile(fixture("layer_depth50.csv"));
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.size(), 4);
        for (const SurveyPoint &p : r.dataset.points())
            QCOMPARE(p.depth, 50.0);
        QCOMPARE(r.dataset.valueName(), QString("Resistivity"));
        QCOMPARE(r.dataset.lineIds(), QStringList() << "Y0" << "Y20");
        QCOMPARE(r.dataset.at(1).x, 5.0);
        QCOMPARE(r.dataset.at(1).value, 0.61);
    }

    void depthLineVariants_data()
    {
        QTest::addColumn<QString>("line");
        QTest::newRow("colon") << QString("Depth: 50m");
        QTest::newRow("equals") << QString("depth=50");
        QTest::newRow("csv-cell") << QString("Depth,50");
        QTest::newRow("semicolon") << QString("DEPTH;50");
        QTest::newRow("comment") << QString("# depth 50 m");
        QTest::newRow("z") << QString("Z: 50");
        QTest::newRow("unit-in-name") << QString("Depth (m): 50");
        QTest::newRow("spaces") << QString("Depth 50 m");
        QTest::newRow("chinese") << QString::fromUtf8("\xE6\xB7\xB1\xE5\xBA\xA6\xEF\xBC\x9A" "50m");  // 深度：50m
    }

    void depthLineVariants()
    {
        QFETCH(QString, line);
        CsvLoadResult r = CsvLoader::loadString(line + "\nx,y,resistivity\n0,0,1.5\n");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.size(), 1);
        QCOMPARE(r.dataset.at(0).depth, 50.0);
        QCOMPARE(r.dataset.at(0).value, 1.5);
    }

    void depthFromFileName_data()
    {
        QTest::addColumn<QString>("name");
        QTest::addColumn<double>("depth");
        QTest::newRow("z010m") << "admt300_z010m.csv" << 10.0;
        QTest::newRow("50m") << "L1_50m.csv" << 50.0;
        QTest::newRow("depth_75") << "C:/data/depth_75.csv" << 75.0;
        QTest::newRow("decimal") << "survey 2.5m.csv" << 2.5;
        QTest::newRow("none") << "notes.csv" << double(qQNaN());
    }

    void depthFromFileName()
    {
        QFETCH(QString, name);
        QFETCH(double, depth);
        const double d = CsvLoader::depthFromFileName(name);
        if (std::isnan(depth))
            QVERIFY(std::isnan(d));
        else
            QCOMPARE(d, depth);
    }

    void depthLayerFallsBackToFileName()
    {
        CsvLoadResult r = CsvLoader::loadString("x,y,resistivity\n0,0,1\n", WideFormatOptions(), "survey_120m.csv");
        QVERIFY2(r.ok, qPrintable(r.error));
        QCOMPARE(r.dataset.at(0).depth, 120.0);
    }

    void depthLineWinsOverFileName()
    {
        CsvLoadResult r = CsvLoader::loadString("Depth: 40m\nx,y,resistivity\n0,0,1\n", WideFormatOptions(), "x_120m.csv");
        QVERIFY(r.ok);
        QCOMPARE(r.dataset.at(0).depth, 40.0);
    }

    void depthLayerWithoutDepthIsError()
    {
        CsvLoadResult r = CsvLoader::loadString("x,y,resistivity\n0,0,1\n");
        QVERIFY(!r.ok);
        QVERIFY2(r.error.contains("Depth"), qPrintable(r.error));
    }

    void zColumnWinsOverDepthLine()
    {
        CsvLoadResult r = CsvLoader::loadString("Depth: 50m\nx,y,z,resistivity\n0,0,10,1\n");
        QVERIFY(r.ok);
        QCOMPARE(r.dataset.at(0).depth, 10.0);
    }

    void loadsGeneratedMockData()
    {
        CsvLoadResult r = CsvLoader::loadFile(QStringLiteral(ADMT_SOURCE_DIR "/data/mock/admt300_survey.csv"));
        if (!r.ok)
            QSKIP("mock data not generated (run scripts/generate_mock_data.py)");
        QCOMPARE(r.dataset.size(), 13 * 61 * 30);
        QCOMPARE(r.dataset.lineIds().size(), 13);
    }
};

QTEST_APPLESS_MAIN(TstCsvLoader)
#include "tst_csvloader.moc"

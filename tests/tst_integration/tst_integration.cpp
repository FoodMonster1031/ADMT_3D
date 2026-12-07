// End-to-end: generated mock CSV -> IDW grid -> threshold / iso-surface must
// recover the anomalies recorded in anomalies.json (x,y,z,resistivity format).
#include <QtTest>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include "CsvLoader.h"
#include "IdwInterpolator.h"
#include "IsoSurface.h"
#include "ThresholdFilter.h"

static const char *kMockDir = ADMT_SOURCE_DIR "/data/mock/";

class TstIntegration : public QObject
{
    Q_OBJECT
    SurveyDataset m_data;
    VoxelGrid m_grid;
    QJsonArray m_anomalies;

private slots:
    void initTestCase()
    {
        CsvLoadResult r = CsvLoader::loadFile(QString(kMockDir) + "admt300_survey.csv");
        QVERIFY2(r.ok, qPrintable("run scripts/generate_mock_data.py first: " + r.error));
        m_data = r.dataset;
        QFile f(QString(kMockDir) + "anomalies.json");
        QVERIFY(f.open(QIODevice::ReadOnly));
        m_anomalies = QJsonDocument::fromJson(f.readAll()).object().value("anomalies").toArray();
        QVERIFY(m_anomalies.size() >= 5);
        IdwParams p;
        p.maxNeighbors = 8;
        p.power = 2.0;
        m_grid = IdwInterpolator(m_data, p).buildGrid(61, 25, 30);
        QVERIFY(!m_grid.isEmpty());
    }

    void anomaliesStandOutFromBackground()
    {
        for (const QJsonValue &v : m_anomalies) {
            QJsonObject a = v.toObject();
            QJsonArray c = a.value("center").toArray();
            const double x = c[0].toDouble(), y = c[1].toDouble(), d = c[2].toDouble();
            float inside = 0;
            QVERIFY(m_grid.sample(x, y, d, &inside));
            // reference: the generator's anomaly-free geology at the same point
            // (layers undulate and are faulted, so another location is not comparable)
            QVERIFY(a.contains("background"));
            const double ref = a.value("background").toDouble();
            const QString name = a.value("name").toString();
            if (a.value("kind").toString() == "low")
                QVERIFY2(inside < 0.8f * ref, qPrintable(QString("%1: %2 vs %3").arg(name).arg(inside).arg(ref)));
            else
                QVERIFY2(inside > 1.2f * ref, qPrintable(QString("%1: %2 vs %3").arg(name).arg(inside).arg(ref)));
        }
    }

    void layerFilesMatchCombinedSurvey()
    {
        // The mock is also written like a real ADMT export: one CSV per depth level.
        QDir dir(QString(kMockDir) + "layers");
        const QStringList names = dir.entryList(QStringList() << "*.csv", QDir::Files, QDir::Name);
        QCOMPARE(names.size(), 30);
        SurveyDataset merged;
        for (const QString &n : names) {
            CsvLoadResult r = CsvLoader::loadFile(dir.filePath(n));
            QVERIFY2(r.ok, qPrintable(n + ": " + r.error));
            merged.append(r.dataset);
        }
        QCOMPARE(merged.size(), m_data.size());
        auto key = [](const SurveyPoint &p) { return QString("%1,%2,%3").arg(p.x).arg(p.y).arg(p.depth); };
        QHash<QString, double> combined;
        for (const SurveyPoint &p : m_data.points())
            combined.insert(key(p), p.value);
        for (const SurveyPoint &p : merged.points()) {
            QVERIFY2(combined.contains(key(p)), qPrintable(key(p)));
            QCOMPARE(p.value, combined.value(key(p)));
        }
    }

    void isoSurfaceProducesMesh()
    {
        float mn, mx;
        QVERIFY(m_grid.minMax(&mn, &mx));
        TriangleMesh m = IsoSurface::extract(m_grid, mn + 0.3f * (mx - mn));
        QVERIFY(m.triangleCount() > 0);
    }

    void thresholdSelectsSubset()
    {
        float mn, mx;
        QVERIFY(m_grid.minMax(&mn, &mx));
        const double mid = 0.5 * (mn + mx);
        int below = ThresholdFilter::filterVoxels(m_grid, mid, ThresholdFilter::Below).size();
        int above = ThresholdFilter::filterVoxels(m_grid, mid, ThresholdFilter::Above).size();
        QVERIFY(below > 0 && above > 0);
        QVERIFY(below + above >= m_grid.count());
    }
};

QTEST_APPLESS_MAIN(TstIntegration)
#include "tst_integration.moc"

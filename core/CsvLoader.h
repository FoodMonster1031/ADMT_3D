#ifndef ADMT_CSVLOADER_H
#define ADMT_CSVLOADER_H

#include "SurveyDataset.h"
#include <QIODevice>
#include <QString>

// Options for ADMT-app style "wide" tables (Point,10m,20m,...), which carry
// no coordinates of their own.
struct WideFormatOptions
{
    QString lineId = QStringLiteral("L01");
    double pointSpacing = 5.0;  // metres between stations
    double lineY = 0.0;         // line offset in metres
};

struct CsvLoadResult
{
    bool ok = false;
    QString error;      // human-readable message when !ok
    int errorLine = 0;  // 1-based line of the error (0 = n/a)
    SurveyDataset dataset;
};

class CsvLoader
{
public:
    // Long:  x,y,z,value per row.
    // Wide:  ADMT app table Point,10m,20m,... for one line.
    // Layer: one file per depth level (the ADMT export): a depth line such as
    //        "Depth: 50m" above an x,y,value header; no z column.
    enum Format { Unknown, Long, Wide, Layer };

    static Format detectFormat(const QString &headerLine);
    // Depth (m) in a file name such as "survey_z050m.csv", "L1_50m.csv", "depth_75.csv"; NaN if none.
    static double depthFromFileName(const QString &path);
    // sourceName (file path) is the fallback for the depth of a Layer file without a depth line.
    static CsvLoadResult load(QIODevice &device, const WideFormatOptions &wide = WideFormatOptions(),
                              const QString &sourceName = QString());
    static CsvLoadResult loadFile(const QString &path, const WideFormatOptions &wide = WideFormatOptions());
    static CsvLoadResult loadString(const QString &text, const WideFormatOptions &wide = WideFormatOptions(),
                                    const QString &sourceName = QString());
};

#endif

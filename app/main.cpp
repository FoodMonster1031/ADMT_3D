#include "GLView.h"
#include "MainWindow.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QSurfaceFormat>
#include <QTimer>

int main(int argc, char *argv[])
{
    QSurfaceFormat fmt;
    fmt.setDepthBufferSize(24);
    fmt.setSamples(4);
    QSurfaceFormat::setDefaultFormat(fmt);

    QApplication app(argc, argv);
    QApplication::setOrganizationName("ADMT");
    QApplication::setApplicationName("ADMT3D");
    QApplication::setApplicationDisplayName("ADMT 3D");
    QApplication::setApplicationVersion("1.1.0");

    QCommandLineParser parser;
    parser.setApplicationDescription("ADMT 300 - 3D Geological Visualization");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument("files", "ADMT CSV files to open (long or wide format).");
    QCommandLineOption shot("screenshot", "Render, save the 3D view to <file> and exit (non-interactive).", "file");
    QCommandLineOption winShot("window-screenshot", "Like --screenshot but captures the whole window incl. legend.", "file");
    QCommandLineOption iso("iso", "Show iso-surface at fraction <f> of the value range.", "f");
    QCommandLineOption below("below", "Show only values <= fraction <f> of the value range.", "f");
    QCommandLineOption logScale("log", "Use a logarithmic colour scale.");
    QCommandLineOption linScale("linear", "Use a linear colour scale.");
    QCommandLineOption eqScale("equal-count", "Spread the colours by number of readings (histogram equalisation).");
    QCommandLineOption classes("classes", "Solid colour classes split at <breaks>, e.g. --classes 1,10,100.", "breaks");
    QCommandLineOption range("range", "Fixed colour range, e.g. --range 0.0001,200.", "min,max");
    QCommandLineOption terrain("terrain", "Ground elevation CSV (x,y,elevation): draw the real surface with contour lines.", "file");
    QCommandLineOption contour("contour-interval", "Height between contour lines in metres (default: automatic).", "m");
    QCommandLineOption view("view", "Camera: 3d, top, front or side.", "name");
    parser.addOption(view);
    QCommandLineOption terrainStyle("terrain-style", "Ground surface fill: bands (by elevation, default) or plain.", "style");
    parser.addOption(terrainStyle);
    QCommandLineOption areaOpt("area", "Show the underground only for x0,x1,y0,y1 (metres); surface elsewhere.", "x0,x1,y0,y1");
    parser.addOption(areaOpt);
    QCommandLineOption terrainOpacity("terrain-opacity", "Ground surface opacity in percent (0-100).", "percent");
    parser.addOption(terrainOpacity);
    parser.addOption(terrain);
    parser.addOption(contour);
    parser.addOption(logScale);
    parser.addOption(linScale);
    parser.addOption(eqScale);
    parser.addOption(classes);
    parser.addOption(range);
    parser.addOption(shot);
    parser.addOption(winShot);
    parser.addOption(iso);
    parser.addOption(below);
    parser.process(app);

    const bool batch = parser.isSet(shot) || parser.isSet(winShot);
    MainWindow w;
    w.show();
    if (parser.isSet(terrain) && !w.loadTerrain(parser.value(terrain), !batch) && batch) {
        qCritical("%s", qPrintable(w.lastError()));
        return 2;
    }
    if (parser.isSet(terrainStyle)) {
        const QString st = parser.value(terrainStyle).toLower();
        if (st != "bands" && st != "plain") {
            qCritical("--terrain-style expects bands or plain");
            return 1;
        }
        w.setTerrainStyle(st == "plain" ? MainWindow::TerrainPlain : MainWindow::TerrainBands);
    }
    if (parser.isSet(terrainOpacity))
        w.setTerrainOpacity(parser.value(terrainOpacity).toInt());
    if (parser.isSet(contour))
        w.setContourInterval(parser.value(contour).toDouble());
    if (!parser.positionalArguments().isEmpty() && !w.loadFiles(parser.positionalArguments(), !batch)) {
        if (batch) {
            qCritical("%s", qPrintable(w.lastError()));
            return 2;
        }
    }
    if (parser.isSet(logScale))
        w.setColorScale(ColorMap::Log);
    if (parser.isSet(linScale))
        w.setColorScale(ColorMap::Linear);
    if (parser.isSet(eqScale))
        w.setColorScale(ColorMap::EqualCount);
    if (parser.isSet(classes)) {
        QVector<double> breaks;
        if (!ColorMap::parseBreaks(parser.value(classes), &breaks)) {
            qCritical("--classes expects numbers, e.g. 1,10,100");
            return 2;
        }
        w.setClassBreaks(breaks);
        w.setColorScale(ColorMap::Classes);
    }
    if (parser.isSet(range)) {
        const QStringList mm = parser.value(range).split(',');
        bool ok1 = false, ok2 = false;
        const double mn = mm.value(0).toDouble(&ok1), mx = mm.value(1).toDouble(&ok2);
        if (mm.size() != 2 || !ok1 || !ok2) {
            qCritical("--range expects min,max");
            return 1;
        }
        w.setColorRange(mn, mx);
    }
    if (parser.isSet(areaOpt)) {
        const QStringList v = parser.value(areaOpt).split(',');
        bool ok = v.size() == 4;
        double n[4] = {0, 0, 0, 0};
        for (int k = 0; k < 4 && ok; ++k)
            n[k] = v[k].toDouble(&ok);
        if (!ok || !w.setArea(SurveyArea::fromCorners(n[0], n[2], n[1], n[3]))) {
            qCritical("--area expects x0,x1,y0,y1 inside the survey");
            return 1;
        }
    }
    if (parser.isSet(view)) {
        const int v = QStringList({"3d", "top", "front", "side"}).indexOf(parser.value(view).toLower());
        if (v < 0) {
            qCritical("--view expects 3d, top, front or side");
            return 1;
        }
        w.view()->setViewPreset(OrbitCamera::ViewPreset(v));
    }
    if (parser.isSet(iso))
        w.showIsoSurface(parser.value(iso).toDouble());
    if (parser.isSet(below))
        w.setThreshold(ThresholdFilter::Below, parser.value(below).toDouble());
    if (batch) {
        const bool whole = parser.isSet(winShot);
        const QString path = whole ? parser.value(winShot) : parser.value(shot);
        QTimer::singleShot(1500, [&w, &app, whole, path]() {
            const bool ok = whole ? w.saveWindowScreenshot(path) : w.saveScreenshot(path);
            qInfo("%s %s", ok ? "saved" : "FAILED to save", qPrintable(path));
            app.exit(ok ? 0 : 3);
        });
    }
    return app.exec();
}

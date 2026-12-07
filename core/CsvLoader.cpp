#include "CsvLoader.h"
#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QTextStream>
#include <cmath>
#include <limits>

namespace {

QChar detectDelimiter(const QString &header)
{
    if (header.count(QLatin1Char(';')) > header.count(QLatin1Char(',')))
        return QLatin1Char(';');
    if (header.count(QLatin1Char('\t')) > header.count(QLatin1Char(',')))
        return QLatin1Char('\t');
    return QLatin1Char(',');
}

QStringList splitFields(const QString &line, QChar delim)
{
    QStringList parts = line.split(delim);
    for (QString &p : parts) {
        p = p.trimmed();
        if (p.size() >= 2 && p.startsWith(QLatin1Char('"')) && p.endsWith(QLatin1Char('"')))
            p = p.mid(1, p.size() - 2).trimmed();
    }
    return parts;
}

QString cleanHeader(QString s)
{
    if (s.startsWith(QChar(0xFEFF)))
        s.remove(0, 1);
    return s.trimmed();
}

const QRegularExpression &depthColumnRe()
{
    static const QRegularExpression re(QStringLiteral("^(\\d+(?:\\.\\d+)?)\\s*m$"),
                                       QRegularExpression::CaseInsensitiveOption);
    return re;
}

// Depth metadata line above the header of a per-depth export, e.g. "Depth: 50m",
// "depth=50", "Depth,50", "# depth 50 m", "Z: 50", "Depth (m): 50", or Chinese depth label.
// Keep in sync with scripts/fetch_mock_data.py (DEPTH_LINE_RE).
bool parseDepthLine(const QString &line, double *depth)
{
    static const QRegularExpression re(
        QStringLiteral("^\\s*#?\\s*(?:depth|z|\\x{6DF1}\\x{5EA6})\\s*(?:\\(m\\))?\\s*[:=,;\\t \\x{FF1A}]\\s*"
                       "(-?\\d+(?:\\.\\d+)?)\\s*(?:m|meters|metres)?\\s*$"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch m = re.match(line);
    if (!m.hasMatch())
        return false;
    *depth = m.captured(1).toDouble();
    return true;
}

// Accepted header names per role (lower case). First entry is the preferred name.
// Keep in sync with scripts/fetch_mock_data.py.
enum Role { RoleX = 0, RoleY, RoleDepth, RoleValue, RoleCount };
const char *const kAliases[RoleCount][7] = {
    {"x", "x_m", nullptr},
    {"y", "y_m", nullptr},
    {"z", "depth", "z_m", "depth_m", nullptr},
    {"resistivity", "resistivity_ohmm", "rho", "potential_mv", "potential", "value", nullptr},
};

int findRole(const QStringList &lowerCols, Role role)
{
    for (int a = 0; kAliases[role][a]; ++a) {
        const int i = lowerCols.indexOf(QLatin1String(kAliases[role][a]));
        if (i >= 0)
            return i;
    }
    return -1;
}

QString roleNames(Role role)
{
    QStringList names;
    for (int a = 0; kAliases[role][a]; ++a)
        names << QLatin1String(kAliases[role][a]);
    return names.join(QStringLiteral(" / "));
}

QStringList lowered(const QStringList &cols)
{
    QStringList out;
    for (const QString &c : cols)
        out << c.toLower();
    return out;
}

// (name, unit) for a value column header.
QPair<QString, QString> valueInfoFor(const QString &lowerHeader)
{
    if (lowerHeader.startsWith(QLatin1String("resistivity")) || lowerHeader == QLatin1String("rho"))
        return qMakePair(QStringLiteral("Resistivity"), QString::fromUtf8("\xCE\xA9\xC2\xB7m"));  // Ω·m
    if (lowerHeader.startsWith(QLatin1String("potential")))
        return qMakePair(QStringLiteral("Potential"), QStringLiteral("mV"));
    return qMakePair(QStringLiteral("Value"), QString());
}

CsvLoadResult fail(const QString &msg, int line)
{
    CsvLoadResult r;
    r.ok = false;
    r.error = msg;
    r.errorLine = line;
    return r;
}

} // namespace

CsvLoader::Format CsvLoader::detectFormat(const QString &headerLine)
{
    const QString h = cleanHeader(headerLine);
    if (h.isEmpty())
        return Unknown;
    const QStringList cols = splitFields(h, detectDelimiter(h));
    const QStringList lower = lowered(cols);
    bool isLong = true;
    for (int r = 0; r < RoleCount; ++r)
        isLong = isLong && findRole(lower, Role(r)) >= 0;
    if (isLong)
        return Long;
    if (findRole(lower, RoleX) >= 0 && findRole(lower, RoleY) >= 0 && findRole(lower, RoleValue) >= 0)
        return Layer;  // depth comes from a line above the header (or the file name)
    if (lower.size() > 1 && lower.first() == QLatin1String("point")) {
        for (int i = 1; i < cols.size(); ++i)
            if (!depthColumnRe().match(cols[i]).hasMatch())
                return Unknown;
        return Wide;
    }
    return Unknown;
}

double CsvLoader::depthFromFileName(const QString &path)
{
    const QString base = QFileInfo(path).completeBaseName();
    static const QRegularExpression tagged(QStringLiteral("(?:^|[^a-z])(?:depth|z)[ _-]*(\\d+(?:\\.\\d+)?)"),
                                           QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch m = tagged.match(base);
    if (m.hasMatch())
        return m.captured(1).toDouble();
    static const QRegularExpression metres(QStringLiteral("(\\d+(?:\\.\\d+)?)\\s*m(?![a-z])"),
                                           QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatchIterator it = metres.globalMatch(base);
    double last = std::numeric_limits<double>::quiet_NaN();
    while (it.hasNext())
        last = it.next().captured(1).toDouble();
    return last;
}

CsvLoadResult CsvLoader::load(QIODevice &device, const WideFormatOptions &wide, const QString &sourceName)
{
    QTextStream in(&device);
    in.setCodec("UTF-8");

    // Read header: skip leading blank / comment lines, remember a depth line ("Depth: 50m").
    QString header;
    int lineNo = 0;
    double metaDepth = std::numeric_limits<double>::quiet_NaN();
    while (!in.atEnd()) {
        const QString line = cleanHeader(in.readLine());
        ++lineNo;
        if (line.isEmpty())
            continue;
        double d = 0.0;
        if (parseDepthLine(line, &d)) {
            metaDepth = d;
            continue;
        }
        if (line.startsWith(QLatin1Char('#')))
            continue;
        header = line;
        break;
    }
    if (header.isEmpty())
        return fail(QStringLiteral("File is empty"), 0);

    const QChar delim = detectDelimiter(header);
    const QStringList cols = splitFields(header, delim);
    const Format fmt = detectFormat(header);
    const int headerLine = lineNo;

    CsvLoadResult result;
    const QStringList lower = lowered(cols);
    if (fmt == Unknown) {
        QStringList missing;
        for (Role r : {RoleX, RoleY, RoleValue})  // depth may come from a "Depth: 50m" line instead
            if (findRole(lower, r) < 0)
                missing << roleNames(r);
        return fail(QStringLiteral("Unrecognised header; missing column(s): %1").arg(missing.join(", ")), headerLine);
    }

    QHash<QString, int> idx;
    for (int i = 0; i < cols.size(); ++i)
        idx.insert(lower[i], i);
    int roleCol[RoleCount];
    for (int r = 0; r < RoleCount; ++r)
        roleCol[r] = findRole(lower, Role(r));
    const int freqCol = idx.value(QStringLiteral("frequency_hz"), -1);
    const int stationCol = idx.value(QStringLiteral("station"), -1);
    const int lineCol = idx.value(QStringLiteral("line_id"), -1);
    double layerDepth = std::numeric_limits<double>::quiet_NaN();
    if (fmt == Layer) {
        layerDepth = !std::isnan(metaDepth) ? metaDepth : depthFromFileName(sourceName);
        if (std::isnan(layerDepth))
            return fail(QStringLiteral("No depth found for this depth-level file. Add a line such as "
                                       "'Depth: 50m' above the x,y,resistivity header, or put the depth "
                                       "in the file name (e.g. survey_50m.csv)."),
                        headerLine);
    }
    if (fmt != Wide) {
        const auto info = valueInfoFor(lower[roleCol[RoleValue]]);
        result.dataset.setValueInfo(info.first, info.second);
    } else {
        result.dataset.setValueInfo(QStringLiteral("Potential"), QStringLiteral("mV"));  // ADMT app tables
    }

    QVector<double> wideDepths;
    if (fmt == Wide) {
        for (int i = 1; i < cols.size(); ++i)
            wideDepths << depthColumnRe().match(cols[i]).captured(1).toDouble();
    }

    while (!in.atEnd()) {
        const QString raw = in.readLine();
        ++lineNo;
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QStringList f = splitFields(line, delim);

        if (fmt == Long || fmt == Layer) {
            if (f.size() < cols.size())
                return fail(QStringLiteral("Expected %1 fields, got %2").arg(cols.size()).arg(f.size()), lineNo);
            SurveyPoint p;
            p.depth = layerDepth;  // Layer files; Long files overwrite it from the z column
            const int numericCol[] = {roleCol[RoleX], roleCol[RoleY], roleCol[RoleDepth], roleCol[RoleValue], freqCol};
            double *targets[] = {&p.x, &p.y, &p.depth, &p.value, &p.frequency};
            for (int n = 0; n < 5; ++n) {
                if (numericCol[n] < 0)
                    continue;  // optional column absent
                bool ok = false;
                *targets[n] = f[numericCol[n]].toDouble(&ok);
                if (!ok)
                    return fail(QStringLiteral("Invalid number in column '%1'").arg(lower[numericCol[n]]), lineNo);
            }
            if (stationCol >= 0) {
                bool ok = false;
                p.station = f[stationCol].toInt(&ok);
                if (!ok)
                    return fail(QStringLiteral("Invalid number in column 'station'"), lineNo);
            }
            // Without a line_id column, group survey lines by their y offset.
            p.lineId = lineCol >= 0 ? f[lineCol] : QStringLiteral("Y") + QString::number(p.y);
            result.dataset.add(p);
        } else {
            bool ok = false;
            const int point = f.value(0).toInt(&ok);
            if (!ok)
                return fail(QStringLiteral("Invalid point number"), lineNo);
            for (int c = 1; c < cols.size(); ++c) {
                const QString cell = f.value(c);
                if (cell.isEmpty())
                    continue;  // missing reading
                SurveyPoint p;
                p.value = cell.toDouble(&ok);
                if (!ok)
                    return fail(QStringLiteral("Invalid number in column '%1'").arg(cols[c]), lineNo);
                p.lineId = wide.lineId;
                p.station = point;
                p.x = (point - 1) * wide.pointSpacing;
                p.y = wide.lineY;
                p.depth = wideDepths[c - 1];
                result.dataset.add(p);
            }
        }
    }

    if (result.dataset.isEmpty())
        return fail(QStringLiteral("No data rows found"), headerLine);
    result.ok = true;
    return result;
}

CsvLoadResult CsvLoader::loadFile(const QString &path, const WideFormatOptions &wide)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return fail(QStringLiteral("Cannot open %1: %2").arg(path, f.errorString()), 0);
    return load(f, wide, path);
}

CsvLoadResult CsvLoader::loadString(const QString &text, const WideFormatOptions &wide, const QString &sourceName)
{
    QByteArray bytes = text.toUtf8();
    QBuffer buf(&bytes);
    buf.open(QIODevice::ReadOnly | QIODevice::Text);
    return load(buf, wide, sourceName);
}

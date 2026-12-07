#include "TerrainSurface.h"
#include <QBuffer>
#include <QFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <limits>

namespace {

const int kNeighbours = 12;      // IDW neighbours per grid node
const double kPower = 2.0;       // IDW power
const int kMaxNodesPerSide = 257;
const int kNodesLongSide = 129;  // automatic resolution along the longer side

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
        p = p.toLower();
    }
    return parts;
}

enum Role { RoleX = 0, RoleY, RoleElev, RoleCount };
const char *const kAliases[RoleCount][12] = {
    {"x", "x_m", "easting", "east", "e", nullptr},
    {"y", "y_m", "northing", "north", "n", nullptr},
    {"elevation", "elevation_m", "elev", "elev_m", "altitude", "alt", "height", "height_m", "surface", "topo", "z",
     nullptr},
};
// Columns that mark a survey file (a measured value) rather than a terrain file.
const char *const kValueColumns[] = {"resistivity", "resistivity_ohmm", "rho", "potential_mv", "potential",
                                     "value", "depth", "depth_m", nullptr};

int findRole(const QStringList &cols, Role role)
{
    for (int a = 0; kAliases[role][a]; ++a) {
        const int i = cols.indexOf(QLatin1String(kAliases[role][a]));
        if (i >= 0)
            return i;
    }
    return -1;
}

bool hasValueColumn(const QStringList &cols)
{
    for (int a = 0; kValueColumns[a]; ++a)
        if (cols.contains(QLatin1String(kValueColumns[a])))
            return true;
    return false;
}

QString stripBom(QString s)
{
    if (s.startsWith(QChar(0xFEFF)))
        s.remove(0, 1);
    return s.trimmed();
}

TerrainLoadResult fail(const QString &msg, int line = 0)
{
    TerrainLoadResult r;
    r.error = msg;
    r.errorLine = line;
    return r;
}

// Exact k-nearest-neighbour IDW over scattered points with a uniform bucket index.
class IdwField
{
public:
    explicit IdwField(const QVector<ElevationPoint> &pts) : m_pts(pts)
    {
        double x0 = std::numeric_limits<double>::max(), y0 = x0;
        double x1 = -x0, y1 = -x0;
        for (const ElevationPoint &p : pts) {
            x0 = qMin(x0, p.x); x1 = qMax(x1, p.x);
            y0 = qMin(y0, p.y); y1 = qMax(y1, p.y);
        }
        const double area = qMax(x1 - x0, 1e-9) * qMax(y1 - y0, 1e-9);
        m_cell = qMax(std::sqrt(area * 4.0 / qMax(1, pts.size())), 1e-6);  // ~4 points per bucket
        m_cell = qMax(m_cell, qMax(qMax(x1 - x0, y1 - y0) / 1024.0, 0.5));  // >= 0.5 m: bounded ring count
        if (pts.size() <= 64)  // a handful of points: one bucket, plain scan
            m_cell = qMax(qMax(x1 - x0, y1 - y0), 1.0) * 2.0;
        m_x0 = x0;
        m_y0 = y0;
        m_bx = qMax(1, int((x1 - x0) / m_cell) + 1);
        m_by = qMax(1, int((y1 - y0) / m_cell) + 1);
        m_start.fill(0, m_bx * m_by + 1);
        QVector<int> bucketOf(pts.size());
        for (int n = 0; n < pts.size(); ++n) {
            bucketOf[n] = bucket(binX(pts[n].x), binY(pts[n].y));
            ++m_start[bucketOf[n] + 1];
        }
        for (int b = 0; b < m_bx * m_by; ++b)
            m_start[b + 1] += m_start[b];
        m_index.resize(pts.size());
        QVector<int> fill = m_start;
        for (int n = 0; n < pts.size(); ++n)
            m_index[fill[bucketOf[n]]++] = n;
    }

    double value(double x, double y) const
    {
        struct Hit { double d2, v; };
        Hit best[kNeighbours];
        int count = 0;
        const int k = qMin(kNeighbours, m_pts.size());
        const int qi = int(std::floor((x - m_x0) / m_cell)), qj = int(std::floor((y - m_y0) / m_cell));
        // rings of buckets around the query's (possibly outside) bucket
        const int maxRing = qMax(qMax(std::abs(qi), std::abs(qi - (m_bx - 1))),
                                 qMax(std::abs(qj), std::abs(qj - (m_by - 1))));
        for (int r = 0; r <= maxRing; ++r) {
            const int i0 = qMax(0, qi - r), i1 = qMin(m_bx - 1, qi + r);
            const int j0 = qMax(0, qj - r), j1 = qMin(m_by - 1, qj + r);
            for (int j = j0; j <= j1; ++j) {
                // only the ring's perimeter: full rows at |j - qj| == r, else its two side cells
                const bool edgeRow = std::abs(j - qj) == r;
                const int step = edgeRow || r == 0 ? 1 : 2 * r;
                for (int i = edgeRow ? i0 : qi - r; i <= (edgeRow ? i1 : qi + r); i += step) {
                    if (i < i0 || i > i1)
                        continue;
                    const int b = bucket(i, j);
                    for (int s = m_start[b]; s < m_start[b + 1]; ++s) {
                        const ElevationPoint &p = m_pts[m_index[s]];
                        const double dx = p.x - x, dy = p.y - y, d2 = dx * dx + dy * dy;
                        if (d2 < 1e-18)
                            return p.elevation;
                        if (count == k && d2 >= best[k - 1].d2)
                            continue;
                        int pos = count < k ? count++ : k - 1;
                        while (pos > 0 && best[pos - 1].d2 > d2) {
                            best[pos] = best[pos - 1];
                            --pos;
                        }
                        best[pos] = Hit{d2, p.elevation};
                    }
                }
            }
            // anything in ring r+1 is at least r buckets away
            const double reach = r * m_cell;
            if (count == k && best[k - 1].d2 <= reach * reach)
                break;
        }
        double ws = 0, vs = 0;
        for (int n = 0; n < count; ++n) {
            const double w = 1.0 / std::pow(best[n].d2, kPower * 0.5);
            ws += w;
            vs += w * best[n].v;
        }
        return ws > 0 ? vs / ws : 0.0;
    }

private:
    int binX(double x) const { return qBound(0, int((x - m_x0) / m_cell), m_bx - 1); }
    int binY(double y) const { return qBound(0, int((y - m_y0) / m_cell), m_by - 1); }
    int bucket(int i, int j) const { return i + m_bx * j; }

    const QVector<ElevationPoint> &m_pts;
    double m_x0 = 0, m_y0 = 0, m_cell = 1;
    int m_bx = 1, m_by = 1;
    QVector<int> m_start, m_index;
};

} // namespace

TerrainSurface::TerrainSurface(int nx, int ny, double x0, double y0, double dx, double dy,
                               const QVector<double> &heights)
    : m_nx(nx), m_ny(ny), m_x0(x0), m_y0(y0), m_dx(dx > 0 ? dx : 1), m_dy(dy > 0 ? dy : 1), m_h(heights)
{
    if (m_h.isEmpty())
        return;
    m_min = m_max = m_h.first();
    for (double h : m_h) {
        m_min = qMin(m_min, h);
        m_max = qMax(m_max, h);
    }
}

// ---------------------------------------------------------------- loading
bool TerrainSurface::looksLikeElevationHeader(const QString &headerLine)
{
    const QString h = stripBom(headerLine);
    if (h.isEmpty())
        return false;
    const QStringList cols = splitFields(h, detectDelimiter(h));
    return findRole(cols, RoleX) >= 0 && findRole(cols, RoleY) >= 0 && findRole(cols, RoleElev) >= 0 &&
           !hasValueColumn(cols);
}

TerrainLoadResult TerrainSurface::load(QIODevice &device)
{
    QTextStream in(&device);
    in.setCodec("UTF-8");
    QString header;
    int lineNo = 0;
    while (!in.atEnd()) {
        ++lineNo;
        const QString line = stripBom(in.readLine());
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        header = line;
        break;
    }
    if (header.isEmpty())
        return fail(QStringLiteral("The elevation file is empty."));
    const QChar delim = detectDelimiter(header);
    const QStringList cols = splitFields(header, delim);
    const int col[RoleCount] = {findRole(cols, RoleX), findRole(cols, RoleY), findRole(cols, RoleElev)};
    if (col[RoleX] < 0 || col[RoleY] < 0 || col[RoleElev] < 0 || hasValueColumn(cols))
        return fail(QStringLiteral("Not an elevation file: expected columns x, y and elevation "
                                   "(also easting / northing, elev, altitude, height). Header: %1")
                        .arg(header),
                    lineNo);

    TerrainLoadResult r;
    while (!in.atEnd()) {
        ++lineNo;
        const QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        const QStringList f = splitFields(line, delim);
        double v[RoleCount];
        for (int role = 0; role < RoleCount; ++role) {
            bool ok = false;
            v[role] = f.value(col[role]).toDouble(&ok);
            if (!ok || !std::isfinite(v[role]))
                return fail(QStringLiteral("Invalid number '%1' in column '%2'.")
                                .arg(f.value(col[role]), cols.value(col[role])),
                            lineNo);
        }
        r.points.append(ElevationPoint{v[RoleX], v[RoleY], v[RoleElev]});
    }
    if (r.points.isEmpty())
        return fail(QStringLiteral("The elevation file has a header but no rows."));
    r.ok = true;
    return r;
}

TerrainLoadResult TerrainSurface::loadFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return fail(QStringLiteral("Cannot open %1: %2").arg(path, f.errorString()));
    return load(f);
}

TerrainLoadResult TerrainSurface::loadString(const QString &text)
{
    QByteArray bytes = text.toUtf8();
    QBuffer buf(&bytes);
    buf.open(QIODevice::ReadOnly | QIODevice::Text);
    return load(buf);
}

// ---------------------------------------------------------------- building
TerrainSurface TerrainSurface::fromPoints(const QVector<ElevationPoint> &points, double minX, double maxX,
                                          double minY, double maxY, int nx, int ny)
{
    if (points.isEmpty() || nx < 2 || ny < 2 || !(maxX > minX) || !(maxY > minY))
        return TerrainSurface();
    const double dx = (maxX - minX) / (nx - 1), dy = (maxY - minY) / (ny - 1);
    IdwField field(points);
    QVector<double> h(nx * ny);
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i)
            h[i + nx * j] = field.value(minX + dx * i, minY + dy * j);
    return TerrainSurface(nx, ny, minX, minY, dx, dy, h);
}

TerrainSurface TerrainSurface::fromPoints(const QVector<ElevationPoint> &points, const Bounds &survey)
{
    if (points.isEmpty() || !survey.valid)
        return TerrainSurface();
    const Bounds c = coverage(points, survey);
    double x0 = c.minX, x1 = c.maxX, y0 = c.minY, y1 = c.maxY;
    // a single line (or station) has no width: pad it so the surface is 2D
    const double pad = qMax(5.0, 0.05 * qMax(x1 - x0, y1 - y0));
    if (x1 - x0 < 1e-9) { x0 -= pad; x1 += pad; }
    if (y1 - y0 < 1e-9) { y0 -= pad; y1 += pad; }
    const double longSide = qMax(x1 - x0, y1 - y0);
    auto nodes = [&](double size) {
        return qBound(2, int(std::round(size / longSide * (kNodesLongSide - 1))) + 1, kMaxNodesPerSide);
    };
    return fromPoints(points, x0, x1, y0, y1, nodes(x1 - x0), nodes(y1 - y0));
}

Bounds TerrainSurface::coverage(const QVector<ElevationPoint> &points, const Bounds &survey)
{
    if (!survey.valid)
        return Bounds();
    Bounds c = survey;
    const double margin = qMax(survey.sizeX(), survey.sizeY());
    for (const ElevationPoint &p : points) {
        c.minX = qMin(c.minX, qMax(p.x, survey.minX - margin));
        c.maxX = qMax(c.maxX, qMin(p.x, survey.maxX + margin));
        c.minY = qMin(c.minY, qMax(p.y, survey.minY - margin));
        c.maxY = qMax(c.maxY, qMin(p.y, survey.maxY + margin));
    }
    return c;
}

// ---------------------------------------------------------------- sampling
void TerrainSurface::locate(double x, double y, int *i, int *j, double *fx, double *fy) const
{
    const double u = qBound(0.0, (x - m_x0) / m_dx, double(m_nx - 1));
    const double v = qBound(0.0, (y - m_y0) / m_dy, double(m_ny - 1));
    *i = qMin(int(u), m_nx - 2);
    *j = qMin(int(v), m_ny - 2);
    *fx = u - *i;
    *fy = v - *j;
}

double TerrainSurface::elevationAt(double x, double y) const
{
    if (!isValid())
        return 0.0;
    int i, j;
    double fx, fy;
    locate(x, y, &i, &j, &fx, &fy);
    const double h00 = height(i, j), h10 = height(i + 1, j), h01 = height(i, j + 1), h11 = height(i + 1, j + 1);
    return (h00 * (1 - fx) + h10 * fx) * (1 - fy) + (h01 * (1 - fx) + h11 * fx) * fy;
}

void TerrainSurface::gradientAt(double x, double y, double *gx, double *gy) const
{
    *gx = *gy = 0.0;
    if (!isValid())
        return;
    int i, j;
    double fx, fy;
    locate(x, y, &i, &j, &fx, &fy);
    const double h00 = height(i, j), h10 = height(i + 1, j), h01 = height(i, j + 1), h11 = height(i + 1, j + 1);
    *gx = ((h10 - h00) * (1 - fy) + (h11 - h01) * fy) / m_dx;
    *gy = ((h01 - h00) * (1 - fx) + (h11 - h10) * fx) / m_dy;
}

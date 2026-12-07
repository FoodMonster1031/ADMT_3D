#include "GLView.h"
#include "Theme.h"
#include <QFontMetrics>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QOpenGLTexture>
#include <QPainter>
#include <QStringList>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#ifndef GL_PROGRAM_POINT_SIZE
#define GL_PROGRAM_POINT_SIZE 0x8642
#endif

static const char *kVertexShader = R"(
attribute highp vec3 aPos;
attribute mediump vec3 aColor;
attribute mediump vec3 aNormal;
uniform highp mat4 uMvp;
uniform mediump float uPointSize;
varying mediump vec3 vColor;
varying mediump vec3 vNormal;
void main() {
    gl_Position = uMvp * vec4(aPos, 1.0);
    gl_PointSize = uPointSize;
    vColor = aColor;
    vNormal = aNormal;
}
)";

static const char *kFragmentShader = R"(
varying mediump vec3 vColor;
varying mediump vec3 vNormal;
uniform lowp float uLit;
uniform lowp float uScalar;
uniform lowp float uBand;          // 0 off, 1 hide outside the band, 2 dim outside
uniform mediump float uBandLo;
uniform mediump float uBandHi;
uniform sampler2D uLut;
uniform mediump vec3 uLightDir;
uniform lowp float uAlpha;
void main() {
    mediump vec3 c = vColor;
    bool dim = false;
    if (uScalar > 0.5) {
        // vColor.r is the colour-map position, interpolated per pixel -> smooth gradients
        mediump float s = vColor.r;
        if (uBand > 0.5 && (s < uBandLo - 0.002 || s > uBandHi + 0.002)) {
            if (uBand < 1.5)
                discard;
            dim = true;
        }
        mediump float t = clamp(s, 0.0, 1.0) * (255.0 / 256.0) + 0.5 / 256.0;
        c = texture2D(uLut, vec2(t, 0.5)).rgb;
    }
    if (uLit > 0.5) {
        mediump float d = abs(dot(normalize(vNormal), uLightDir));
        c = c * (0.35 + 0.65 * d);
    }
    if (dim) {
        mediump float g = dot(c, vec3(0.299, 0.587, 0.114));
        c = mix(vec3(g), c, 0.12) * 0.55;
    }
    gl_FragColor = vec4(c, uAlpha);
}
)";

namespace {

// Overlay colours for the current theme.
struct OverlayColors
{
    QColor fg, muted, card, border, accent;
};

OverlayColors overlayColors(bool dark)
{
    OverlayColors c;
    c.fg = dark ? QColor(225, 229, 236) : QColor(35, 40, 50);
    c.muted = dark ? QColor(140, 147, 160) : QColor(100, 108, 120);
    c.card = dark ? QColor(30, 33, 40, 215) : QColor(255, 255, 255, 225);
    c.border = dark ? QColor(60, 66, 76) : QColor(205, 210, 218);
    c.accent = Theme::accent(dark ? Theme::Dark : Theme::Light);
    return c;
}

} // namespace

GLView::GLView(QWidget *parent) : QOpenGLWidget(parent)
{
    setMinimumSize(400, 300);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);  // hover probe
}

GLView::~GLView()
{
    if (!m_glReady)
        return;
    makeCurrent();
    delete m_lut;
    for (LayerData &l : m_layers)
        if (l.gpu.isCreated())
            l.gpu.destroy();
    doneCurrent();
}

void GLView::setLayer(Layer layer, const VertexBuffer &vb)
{
    m_layers[layer].cpu = vb;
    m_layers[layer].dirty = true;
    update();
}

void GLView::setLayerVisible(Layer layer, bool visible)
{
    m_layers[layer].visible = visible;
    update();
}

void GLView::setColorMap(const ColorMap &cmap)
{
    m_cmap = cmap;
    QImage img(256, 1, QImage::Format_RGBA8888);
    for (int x = 0; x < 256; ++x)
        img.setPixelColor(x, 0, cmap.mapNormalized(x / 255.0));
    m_lutImage = img;
    m_lutDirty = true;
    update();
}

void GLView::setLegendTitle(const QString &title)
{
    m_legendTitle = title;
    update();
}

void GLView::setDarkTheme(bool dark)
{
    m_dark = dark;
    update();
}

void GLView::setHasData(bool hasData)
{
    m_hasData = hasData;
    update();
}

void GLView::setDropHighlight(bool on)
{
    m_dropHighlight = on;
    update();
}

void GLView::setProbe(bool visible, const QPoint &pos, const QString &text)
{
    m_probeVisible = visible && !text.isEmpty();
    m_probePos = pos;
    m_probeText = text;
    update();
}

void GLView::setBand(bool on, float tLo, float tHi, bool hideOutside)
{
    m_bandOn = on;
    m_bandLo = tLo;
    m_bandHi = tHi;
    m_bandHide = hideOutside;
    update();
}

void GLView::setViewPreset(OrbitCamera::ViewPreset preset)
{
    m_camera.setView(preset);
    emit cameraChanged();
    update();
}

QPointF GLView::toNdc(const QPoint &px) const
{
    return QPointF(2.0 * px.x() / qMax(1, width()) - 1.0, 1.0 - 2.0 * px.y() / qMax(1, height()));
}

void GLView::uploadLut()
{
    if (m_lutImage.isNull())
        setColorMap(ColorMap());
    delete m_lut;
    m_lut = new QOpenGLTexture(m_lutImage, QOpenGLTexture::DontGenerateMipMaps);
    m_lut->setMinMagFilters(QOpenGLTexture::Linear, QOpenGLTexture::Linear);
    m_lut->setWrapMode(QOpenGLTexture::ClampToEdge);
    m_lutDirty = false;
}

void GLView::setPointSize(float px)
{
    m_pointSize = px;
    update();
}

void GLView::setContourLabels(const QVector<ContourLabel> &labels)
{
    m_contourLabels = labels;
    update();
}

void GLView::setElevationLegend(const QVector<double> &levels, const QVector<QColor> &colors)
{
    m_elevLevels = levels;
    m_elevColors = colors.size() == levels.size() + 1 ? colors : QVector<QColor>();
    update();
}

void GLView::setTerrainOpacity(float alpha)
{
    m_terrainAlpha = qBound(0.0f, alpha, 1.0f);
    update();
}

void GLView::setTransform(const WorldTransform &xf, const Bounds &b)
{
    m_xf = xf;
    m_bounds = b;
    update();
}

void GLView::resetCamera()
{
    m_camera.reset();
    emit cameraChanged();
    update();
}

void GLView::initializeGL()
{
    initializeOpenGLFunctions();
    m_program.addShaderFromSourceCode(QOpenGLShader::Vertex, kVertexShader);
    m_program.addShaderFromSourceCode(QOpenGLShader::Fragment, kFragmentShader);
    m_program.bindAttributeLocation("aPos", 0);
    m_program.bindAttributeLocation("aColor", 1);
    m_program.bindAttributeLocation("aNormal", 2);
    if (!m_program.link())
        qWarning("Shader link failed: %s", qPrintable(m_program.log()));
    for (LayerData &l : m_layers) {
        l.gpu.create();
        l.dirty = true;
    }
    m_glReady = true;
}

void GLView::resizeGL(int, int) {}

void GLView::upload(LayerData &l)
{
    l.gpu.bind();
    l.gpu.allocate(l.cpu.data.constData(), l.cpu.data.size() * int(sizeof(float)));
    l.gpu.release();
    l.dirty = false;
}

void GLView::drawLayer(LayerData &l, GLenum mode, bool lit, const QMatrix4x4 &mvp, bool band, float alpha)
{
    if (!l.visible || l.cpu.vertexCount() == 0)
        return;
    if (l.dirty)
        upload(l);
    l.gpu.bind();
    const int stride = l.cpu.stride * int(sizeof(float));
    m_program.setUniformValue("uMvp", mvp);
    m_program.setUniformValue("uLit", lit ? 1.0f : 0.0f);
    m_program.setUniformValue("uAlpha", alpha);
    m_program.setUniformValue("uScalar", l.cpu.scalarColor ? 1.0f : 0.0f);
    m_program.setUniformValue("uBand", (band && m_bandOn) ? (m_bandHide ? 1.0f : 2.0f) : 0.0f);
    m_program.enableAttributeArray(0);
    m_program.enableAttributeArray(1);
    m_program.setAttributeBuffer(0, GL_FLOAT, 0, 3, stride);
    m_program.setAttributeBuffer(1, GL_FLOAT, 3 * sizeof(float), 3, stride);
    if (lit && l.cpu.stride >= 9) {
        m_program.enableAttributeArray(2);
        m_program.setAttributeBuffer(2, GL_FLOAT, 6 * sizeof(float), 3, stride);
    } else {
        m_program.disableAttributeArray(2);
        m_program.setAttributeValue(2, QVector3D(0, 1, 0));
    }
    glDrawArrays(mode, 0, l.cpu.vertexCount());
    m_program.disableAttributeArray(0);
    m_program.disableAttributeArray(1);
    m_program.disableAttributeArray(2);
    l.gpu.release();
}

void GLView::paintGL()
{
    const QColor bg = Theme::viewBackground(m_dark ? Theme::Dark : Theme::Light);
    glClearColor(float(bg.redF()), float(bg.greenF()), float(bg.blueF()), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    if (!context()->isOpenGLES())
        glEnable(GL_PROGRAM_POINT_SIZE);

    const QMatrix4x4 mvp = m_camera.projectionMatrix(aspect()) * m_camera.viewMatrix();

    if (m_lutDirty || !m_lut)
        uploadLut();
    m_lut->bind(0);
    m_program.bind();
    m_program.setUniformValue("uLut", 0);
    m_program.setUniformValue("uPointSize", m_pointSize * float(devicePixelRatioF()));
    m_program.setUniformValue("uLightDir", -m_camera.forward());
    m_program.setUniformValue("uBandLo", m_bandLo);
    m_program.setUniformValue("uBandHi", m_bandHi);

    drawLayer(m_layers[Box], GL_LINES, false, mvp);
    // Push filled surfaces back slightly so points/lines on them stay visible.
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);
    drawLayer(m_layers[Solid], GL_TRIANGLES, true, mvp, true);
    drawLayer(m_layers[Slices], GL_TRIANGLES, false, mvp, true);
    glDisable(GL_POLYGON_OFFSET_FILL);
    drawLayer(m_layers[Band], GL_TRIANGLES, true, mvp);   // 3D bodies of the selected value band
    drawLayer(m_layers[Iso], GL_TRIANGLES, true, mvp);
    drawLayer(m_layers[Points], GL_POINTS, false, mvp);
    drawLayer(m_layers[Voxels], GL_POINTS, false, mvp);
    drawLayer(m_layers[Contours], GL_LINES, false, mvp);
    // Ground surface last: see-through, does not hide what lies under it, and pushed back
    // slightly so the contour lines drawn on it stay crisp.
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.0f, 1.0f);
    drawLayer(m_layers[Terrain], GL_TRIANGLES, true, mvp, false, m_terrainAlpha);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    m_program.release();
    m_lut->release();

    glDisable(GL_DEPTH_TEST);
    drawOverlay();
}

// ---------------------------------------------------------------- overlays
void GLView::drawOverlay()
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const OverlayColors c = overlayColors(m_dark);

    if (!m_hasData) {
        drawEmptyState(p);
    } else {
        const QMatrix4x4 mvp = m_camera.projectionMatrix(aspect()) * m_camera.viewMatrix();
        if (m_layers[Box].visible)
            drawAxisLabels(p, mvp);
        if (m_layers[Contours].visible && m_layers[Contours].cpu.vertexCount() > 0)
            drawContourLabels(p, mvp);
        drawColorBar(p);
        if (!m_elevColors.isEmpty())
            drawElevationLegend(p);
        drawGizmo(p);
        p.setPen(c.muted);
        p.drawText(rect().adjusted(0, 0, 0, -8), Qt::AlignHCenter | Qt::AlignBottom,
                   tr("Left-drag orbit  ·  Right-drag pan  ·  Wheel zoom  ·  "
                      "1-4 views  ·  Double-click reset"));
        if (m_probeVisible)
            drawProbe(p);
        if (m_selectMode)
            drawSelection(p);
    }

    if (m_dropHighlight) {
        QColor fill = c.accent;
        fill.setAlpha(40);
        p.setPen(QPen(c.accent, 3, Qt::DashLine));
        p.setBrush(fill);
        p.drawRoundedRect(QRectF(rect()).adjusted(8, 8, -8, -8), 14, 14);
        QFont f = p.font();
        f.setBold(true);
        if (f.pointSizeF() > 0)
            f.setPointSizeF(f.pointSizeF() * 1.4);
        p.setFont(f);
        p.setPen(c.fg);
        p.drawText(rect(), Qt::AlignCenter, tr("Drop to open"));
    }
}

void GLView::drawAxisLabels(QPainter &p, const QMatrix4x4 &mvp)
{
    if (!m_bounds.valid)
        return;
    auto toScreen = [&](double x, double y, double d, QPointF *out) {
        const QVector4D cl = mvp * QVector4D(m_xf.toRender(x, y, d), 1.0f);
        if (cl.w() <= 0.0f)
            return false;
        *out = QPointF((cl.x() / cl.w() * 0.5 + 0.5) * width(), (0.5 - cl.y() / cl.w() * 0.5) * height());
        return true;
    };
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    p.setPen(c.fg);
    QFont f = p.font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    QPointF s;
    const int ticks = 5;
    for (int t = 0; t <= ticks; ++t) {
        const double d = m_bounds.minDepth + m_bounds.sizeDepth() * t / ticks;
        if (toScreen(m_bounds.minX, m_bounds.minY, d, &s))
            p.drawText(s + QPointF(-48, 4), QString("%1 m").arg(d, 0, 'f', 0));
    }
    if (toScreen(m_bounds.maxX, m_bounds.minY, m_bounds.minDepth, &s))
        p.drawText(s + QPointF(6, -6), QString("X %1 m").arg(m_bounds.maxX, 0, 'f', 0));
    if (m_bounds.sizeY() > 0 && toScreen(m_bounds.minX, m_bounds.maxY, m_bounds.minDepth, &s))
        p.drawText(s + QPointF(6, -6), QString("Y %1 m").arg(m_bounds.maxY, 0, 'f', 0));
    if (toScreen(m_bounds.minX, m_bounds.minY, m_bounds.minDepth, &s))
        p.drawText(s + QPointF(6, -6), (m_bounds.minX == 0 && m_bounds.minY == 0)
                                           ? tr("Origin")
                                           : QStringLiteral("x %1, y %2 m").arg(m_bounds.minX, 0, 'f', 0)
                                                 .arg(m_bounds.minY, 0, 'f', 0));
    p.restore();
}

void GLView::drawContourLabels(QPainter &p, const QMatrix4x4 &mvp)
{
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    QFont f = p.font();
    f.setPointSizeF(8.0);
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    QVector<QRectF> used;
    for (const ContourLabel &l : m_contourLabels) {
        const QVector3D flat = m_xf.toRender(l.x, l.y, 0.0);
        const QVector3D r(flat.x(), m_xf.renderYForElevation(l.elevation), flat.z());
        const QVector4D cl = mvp * QVector4D(r, 1.0f);
        if (cl.w() <= 0.0f)
            continue;
        const QPointF s((cl.x() / cl.w() * 0.5 + 0.5) * width(), (0.5 - cl.y() / cl.w() * 0.5) * height());
        const QString text = QStringLiteral("%1 m").arg(l.elevation, 0, 'f', l.elevation == std::floor(l.elevation) ? 0 : 1);
        QRectF box(0, 0, fm.width(text) + 8, fm.height() + 2);
        box.moveCenter(s);
        bool overlaps = false;
        for (const QRectF &u : used)
            overlaps = overlaps || u.intersects(box);
        if (overlaps || !rect().contains(box.toRect()))
            continue;
        used << box;
        p.setPen(Qt::NoPen);
        p.setBrush(c.card);
        p.drawRoundedRect(box, 4, 4);
        p.setPen(m_dark ? QColor(240, 214, 160) : QColor(110, 70, 30));
        p.drawText(box, Qt::AlignCenter, text);
    }
    p.restore();
}

void GLView::drawElevationLegend(QPainter &p)
{
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    QFont f = p.font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    const QFontMetrics fm(f);
    const QString title = tr("Elevation (m)");
    const int bands = m_elevColors.size();
    const int swatchH = qBound(4, 180 / qMax(1, bands), 16);
    // label every k-th level so the text never overlaps
    const int every = qMax(1, int(std::ceil(double(fm.height()) / swatchH)));
    int widest = 0;
    for (double v : m_elevLevels)
        widest = qMax(widest, fm.width(ColorMap::formatValue(v, 5)));
    const int cardW = qMax(fm.width(title), 16 + 8 + widest) + 24;
    const int cardH = bands * swatchH + fm.height() + 30;
    const QRect card(14, 14, cardW, cardH);
    p.setPen(c.border);
    p.setBrush(c.card);
    p.drawRoundedRect(card, 8, 8);
    p.setPen(c.fg);
    p.drawText(QRect(card.left() + 12, card.top() + 8, cardW - 16, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
               title);
    const int x = card.left() + 12, top = card.top() + 14 + fm.height();
    for (int b = 0; b < bands; ++b) {  // highest band on top, like the colour bar
        const QRect sw(x, top + (bands - 1 - b) * swatchH, 16, swatchH);
        p.fillRect(sw, m_elevColors[b]);
    }
    p.setPen(c.fg);
    for (int l = 0; l < m_elevLevels.size(); ++l) {
        if ((m_elevLevels.size() - 1 - l) % every)
            continue;
        const int y = top + (bands - 1 - l) * swatchH;  // boundary between band l and l+1
        p.drawLine(x + 16, y, x + 20, y);
        p.drawText(QRect(x + 24, y - fm.height() / 2, widest + 4, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                   ColorMap::formatValue(m_elevLevels[l], 5));
    }
    p.restore();
}

void GLView::drawSelection(QPainter &p)
{
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    if (m_dragging) {
        QColor fill = c.accent;
        fill.setAlpha(45);
        p.setPen(QPen(c.accent, 2, Qt::DashLine));
        p.setBrush(fill);
        p.drawRect(QRect(m_dragStart, m_dragEnd).normalized());
    }
    // what to do, above the mouse hints
    const QString hint = tr("Drag a box on the map to open the ground there  ·  A or Esc to cancel");
    QFont f = p.font();
    f.setBold(true);
    p.setFont(f);
    const QFontMetrics fm(f);
    QRect box(0, 0, fm.width(hint) + 24, fm.height() + 12);
    box.moveCenter(QPoint(width() / 2, height() - 52));
    p.setPen(c.accent);
    p.setBrush(c.card);
    p.drawRoundedRect(box, 6, 6);
    p.setPen(c.fg);
    p.drawText(box, Qt::AlignCenter, hint);
    p.restore();
}

void GLView::drawColorBar(QPainter &p)
{
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    QFont f = p.font();
    f.setPointSizeF(8.5);
    p.setFont(f);
    const QFontMetrics fm(f);
    const QVector<double> ticks = m_cmap.ticks();
    int widest = 0;
    for (double v : ticks)
        widest = qMax(widest, fm.width(ColorMap::formatValue(v)));
    const int barW = 14;
    const int barH = qBound(110, height() / 3, 260);
    const int cardW = qMax(barW + 12 + widest, fm.width(m_legendTitle)) + 24;
    const int cardH = barH + fm.height() + 30;
    const QRect card(width() - cardW - 14, 14, cardW, cardH);

    p.setPen(c.border);
    p.setBrush(c.card);
    p.drawRoundedRect(card, 8, 8);
    p.setPen(c.fg);
    p.drawText(QRect(card.left() + 12, card.top() + 8, cardW - 16, fm.height()), Qt::AlignLeft | Qt::AlignVCenter,
               m_legendTitle);

    const QRect bar(card.left() + 12, card.top() + 14 + fm.height(), barW, barH);
    QLinearGradient g(bar.bottomLeft(), bar.topLeft());
    for (int i = 0; i <= 256; ++i)  // fine steps keep the Classes scale's edges sharp
        g.setColorAt(i / 256.0, m_cmap.mapNormalized(i / 256.0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRect(bar);
    if (m_bandOn) {  // shade the part of the bar outside the selected band
        const int yLo = bar.bottom() - int(qBound(0.0f, m_bandLo, 1.0f) * bar.height());
        const int yHi = bar.bottom() - int(qBound(0.0f, m_bandHi, 1.0f) * bar.height());
        const QColor shade = m_dark ? QColor(10, 12, 15, 170) : QColor(255, 255, 255, 190);
        p.setPen(Qt::NoPen);
        p.setBrush(shade);
        if (yLo < bar.bottom())
            p.drawRect(QRect(QPoint(bar.left(), yLo), bar.bottomRight()));
        if (yHi > bar.top())
            p.drawRect(QRect(bar.topLeft(), QPoint(bar.right(), yHi)));
        p.setPen(QPen(c.accent, 2));
        if (m_bandLo >= 0.0f)
            p.drawLine(bar.left() - 4, yLo, bar.right() + 4, yLo);
        if (m_bandHi <= 1.0f)
            p.drawLine(bar.left() - 4, yHi, bar.right() + 4, yHi);
    }
    p.setPen(c.border);
    p.setBrush(Qt::NoBrush);
    p.drawRect(bar);
    p.setPen(c.fg);
    for (double v : ticks) {
        const int y = bar.bottom() - int(m_cmap.normalize(v) * bar.height());
        p.drawLine(bar.right(), y, bar.right() + 4, y);
        p.drawText(QRect(bar.right() + 8, y - fm.height() / 2, widest + 4, fm.height()),
                   Qt::AlignLeft | Qt::AlignVCenter, ColorMap::formatValue(v));
    }
    p.restore();
}

void GLView::drawGizmo(QPainter &p)
{
    struct Axis { QVector3D dir; QColor color; QString label; float depth; QPointF end; };
    const OverlayColors c = overlayColors(m_dark);
    const QMatrix4x4 view = m_camera.viewMatrix();
    const QPointF centre(52, height() - 58);
    const float r = 30.0f;
    // render axes: X = along line, Z = across lines (survey y), -Y = depth
    Axis axes[3] = {
        {QVector3D(1, 0, 0), QColor(235, 95, 95), QStringLiteral("X"), 0, QPointF()},
        {QVector3D(0, 0, 1), QColor(95, 200, 115), QStringLiteral("Y"), 0, QPointF()},
        {QVector3D(0, -1, 0), QColor(80, 150, 255), QStringLiteral("Z"), 0, QPointF()},
    };
    for (Axis &a : axes) {
        const QVector3D v = view.mapVector(a.dir);
        a.depth = v.z();
        a.end = centre + QPointF(v.x() * r, -v.y() * r);
    }
    std::sort(axes, axes + 3, [](const Axis &a, const Axis &b) { return a.depth < b.depth; });  // far first

    p.save();
    p.setPen(QPen(c.border, 1));
    p.setBrush(c.card);
    p.drawEllipse(centre, r + 15, r + 15);
    QFont f = p.font();
    f.setPointSizeF(7.5);
    f.setBold(true);
    p.setFont(f);
    for (const Axis &a : axes) {
        p.setPen(QPen(a.color, 2.2, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(centre, a.end);
        p.setPen(Qt::NoPen);
        p.setBrush(a.color);
        p.drawEllipse(a.end, 7.5, 7.5);
        p.setPen(Qt::white);
        p.drawText(QRectF(a.end.x() - 7.5, a.end.y() - 7.5, 15, 15), Qt::AlignCenter, a.label);
    }
    f.setBold(false);
    p.setFont(f);
    p.setPen(c.muted);
    p.drawText(QRectF(centre.x() - 45, centre.y() + r + 16, 90, 14), Qt::AlignCenter, tr("Z = depth"));
    p.restore();
}

void GLView::drawProbe(QPainter &p)
{
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    p.setPen(QPen(c.fg, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(m_probePos, 5, 5);

    const QStringList lines = m_probeText.split('\n');
    QFont bold = p.font();
    bold.setBold(true);
    const QFontMetrics fmBold(bold), fm(p.font());
    int w = 0;
    for (int i = 0; i < lines.size(); ++i)
        w = qMax(w, (i == 0 ? fmBold : fm).width(lines[i]));
    const int lineH = fm.height() + 2;
    QRect box(m_probePos.x() + 16, m_probePos.y() + 16, w + 18, lines.size() * lineH + 10);
    if (box.right() > width() - 4)
        box.moveRight(m_probePos.x() - 16);
    if (box.bottom() > height() - 4)
        box.moveBottom(m_probePos.y() - 16);
    p.setPen(c.border);
    p.setBrush(c.card);
    p.drawRoundedRect(box, 6, 6);
    const QFont normal = p.font();
    for (int i = 0; i < lines.size(); ++i) {
        p.setFont(i == 0 ? bold : normal);
        p.setPen(i == 0 ? c.fg : c.muted);
        p.drawText(QRect(box.left() + 9, box.top() + 5 + i * lineH, w + 4, lineH), Qt::AlignLeft | Qt::AlignVCenter,
                   lines[i]);
    }
    p.restore();
}

void GLView::drawEmptyState(QPainter &p)
{
    const OverlayColors c = overlayColors(m_dark);
    p.save();
    const QRect r = rect().adjusted(40, 40, -40, -40);
    p.setPen(QPen(c.border, 2, Qt::DashLine));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(r, 16, 16);

    QFont f = p.font();
    const qreal base = f.pointSizeF() > 0 ? f.pointSizeF() : 9.0;
    f.setPointSizeF(base * 1.7);
    f.setBold(true);
    p.setFont(f);
    p.setPen(c.fg);
    const int cy = r.center().y();
    p.drawText(QRect(r.left(), cy - 70, r.width(), 44), Qt::AlignCenter, tr("No survey loaded"));

    f.setBold(false);
    f.setPointSizeF(base * 1.1);
    p.setFont(f);
    p.setPen(c.muted);
    p.drawText(QRect(r.left(), cy - 18, r.width(), 50), Qt::AlignHCenter | Qt::AlignTop,
               tr("Drag & drop a CSV file here\nCtrl+O to open a file   ·   Ctrl+M for the demo survey"));
    f.setPointSizeF(base);
    p.setFont(f);
    p.drawText(QRect(r.left(), cy + 44, r.width(), 24), Qt::AlignCenter,
               tr("Expected columns: x, y, z (depth in m, positive down), resistivity"));
    p.restore();
}

// ---------------------------------------------------------------- input
void GLView::setSelectMode(bool on)
{
    m_selectMode = on;
    m_probeVisible = false;
    m_dragging = false;
    setCursor(on ? Qt::CrossCursor : Qt::ArrowCursor);
    update();
}

void GLView::mouseReleaseEvent(QMouseEvent *e)
{
    if (m_dragging && e->button() == Qt::LeftButton) {
        m_dragging = false;
        m_dragEnd = e->pos();
        update();
        emit areaDragged(toNdc(m_dragStart), toNdc(m_dragEnd));
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(e);
}

void GLView::mousePressEvent(QMouseEvent *e)
{
    if (m_selectMode && e->button() == Qt::LeftButton) {
        m_dragging = true;
        m_dragStart = m_dragEnd = e->pos();
        update();
        return;
    }
    m_lastPos = e->pos();
    if (m_probeVisible) {
        m_probeVisible = false;
        update();
    }
}

void GLView::mouseMoveEvent(QMouseEvent *e)
{
    if (m_dragging) {
        m_dragEnd = e->pos();
        update();
        return;
    }
    const QPoint d = e->pos() - m_lastPos;
    m_lastPos = e->pos();
    if (e->buttons() & Qt::LeftButton) {
        m_camera.orbit(-d.x() * 0.4f, d.y() * 0.4f);
        if (!d.isNull())
            emit orbited();
    } else if (e->buttons() & (Qt::RightButton | Qt::MiddleButton)) {
        m_camera.pan(d.x() / float(qMax(1, height())), d.y() / float(qMax(1, height())));
    } else {
        if (!m_selectMode)  // no value read-out while picking an area
            emit hoverMoved(e->pos());
        return;
    }
    emit cameraChanged();
    update();
}

void GLView::mouseDoubleClickEvent(QMouseEvent *) { resetCamera(); }

void GLView::wheelEvent(QWheelEvent *e)
{
    m_camera.zoom(e->angleDelta().y() > 0 ? 0.9f : 1.0f / 0.9f);
    emit cameraChanged();
    update();
}

void GLView::leaveEvent(QEvent *e)
{
    emit hoverLeft();
    QOpenGLWidget::leaveEvent(e);
}

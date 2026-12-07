#ifndef ADMT_GLVIEW_H
#define ADMT_GLVIEW_H

#include "ColorMap.h"
#include "OrbitCamera.h"
#include "SceneBuilder.h"
#include <QColor>
#include <QImage>
#include <QOpenGLBuffer>
#include <QOpenGLFunctions>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QPoint>

class QOpenGLTexture;
class QPainter;

// OpenGL 2.1 / ES 2.0 compatible 3D view. All geometry is prepared on the CPU
// by SceneBuilder; this widget only uploads and draws it, plus QPainter
// overlays (axis labels, colour bar, axis gizmo, probe read-out, hints).
class GLView : public QOpenGLWidget, protected QOpenGLFunctions
{
    Q_OBJECT
public:
    // Terrain: translucent ground surface; Contours: elevation contour lines on it.
    enum Layer { Points = 0, Voxels, Slices, Iso, Box, Solid, Band, Terrain, Contours, LayerCount };

    explicit GLView(QWidget *parent = nullptr);
    ~GLView() override;

    void setLayer(Layer layer, const VertexBuffer &vb);
    void setLayerVisible(Layer layer, bool visible);
    bool isLayerVisible(Layer layer) const { return m_layers[layer].visible; }
    int layerVertexCount(Layer layer) const { return m_layers[layer].cpu.vertexCount(); }

    void setPointSize(float px);
    void setTransform(const WorldTransform &xf, const Bounds &b);
    // Colour lookup table for buffers with scalarColor + the on-screen colour bar.
    void setColorMap(const ColorMap &cmap);
    void setLegendTitle(const QString &title);
    // Elevation labels written next to the (major) contour lines.
    void setContourLabels(const QVector<ContourLabel> &labels);
    // Colour key for the filled elevation bands: band b spans levels[b-1] .. levels[b]
    // (colors.size() == levels.size() + 1). Empty colors hide the key.
    void setElevationLegend(const QVector<double> &levels, const QVector<QColor> &colors);
    int elevationLegendBands() const { return m_elevColors.size(); }
    // Opacity of the ground surface (0..1).
    void setTerrainOpacity(float alpha);
    void setDarkTheme(bool dark);
    void setHasData(bool hasData);
    void setDropHighlight(bool on);
    void setProbe(bool visible, const QPoint &pos = QPoint(), const QString &text = QString());
    void setViewPreset(OrbitCamera::ViewPreset preset);
    // Value band in colour-map position (0..1; < 0 / > 1 for open ends). Outside it,
    // scalar-coloured surfaces (solid volume, sections) are hidden or dimmed per pixel.
    void setBand(bool on, float tLo, float tHi, bool hideOutside);
    bool bandOn() const { return m_bandOn; }
    bool bandHidesOutside() const { return m_bandHide; }

    // Area selection: left-drag draws a box (instead of orbiting) and emits areaDragged.
    void setSelectMode(bool on);
    bool selectMode() const { return m_selectMode; }
    bool hasSelectionRect() const { return m_dragging; }

    OrbitCamera &camera() { return m_camera; }
    const OrbitCamera &camera() const { return m_camera; }
    float aspect() const { return height() > 0 ? float(width()) / height() : 1.0f; }
    QPointF toNdc(const QPoint &px) const;  // widget pixel -> -1..1 (y up)

public slots:
    void resetCamera();

signals:
    void hoverMoved(const QPoint &pos);  // mouse moves without buttons
    void hoverLeft();
    void cameraChanged();
    void orbited();  // the user turned the camera by hand
    // The box dragged in select mode, as two opposite corners in normalized device coordinates.
    void areaDragged(const QPointF &ndcA, const QPointF &ndcB);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void leaveEvent(QEvent *e) override;

private:
    struct LayerData {
        VertexBuffer cpu;
        QOpenGLBuffer gpu{QOpenGLBuffer::VertexBuffer};
        bool dirty = false;
        bool visible = true;
    };
    void upload(LayerData &l);
    void drawLayer(LayerData &l, GLenum mode, bool lit, const QMatrix4x4 &mvp, bool band = false,
                   float alpha = 1.0f);
    void uploadLut();
    void drawOverlay();
    void drawAxisLabels(QPainter &p, const QMatrix4x4 &mvp);
    void drawColorBar(QPainter &p);
    void drawGizmo(QPainter &p);
    void drawContourLabels(QPainter &p, const QMatrix4x4 &mvp);
    void drawElevationLegend(QPainter &p);
    void drawSelection(QPainter &p);
    void drawProbe(QPainter &p);
    void drawEmptyState(QPainter &p);

    LayerData m_layers[LayerCount];
    QImage m_lutImage;
    QOpenGLTexture *m_lut = nullptr;
    bool m_lutDirty = false;
    QOpenGLShaderProgram m_program;
    OrbitCamera m_camera;
    WorldTransform m_xf;
    Bounds m_bounds;
    ColorMap m_cmap;
    QString m_legendTitle;
    float m_pointSize = 6.0f;
    QPoint m_lastPos;
    bool m_glReady = false;
    bool m_dark = true;
    bool m_hasData = false;
    bool m_dropHighlight = false;
    bool m_probeVisible = false;
    QPoint m_probePos;
    QString m_probeText;
    bool m_bandOn = false;
    bool m_bandHide = true;
    float m_bandLo = 0.0f, m_bandHi = 1.0f;
    QVector<ContourLabel> m_contourLabels;
    QVector<double> m_elevLevels;
    QVector<QColor> m_elevColors;
    float m_terrainAlpha = 0.35f;
    bool m_selectMode = false;
    bool m_dragging = false;
    QPoint m_dragStart, m_dragEnd;
};

#endif

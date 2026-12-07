#include "Theme.h"
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QProxyStyle>
#include <QStyle>
#include <QStyleFactory>
#include <QAbstractSpinBox>
#include <QStyleOption>

Theme::Mode Theme::s_mode = Theme::Dark;

namespace {

struct Tokens
{
    const char *window, *chrome, *panel, *input, *border, *borderHover, *text, *muted, *hover;
    const char *accent, *accentHover, *accentSoft, *handle;
};

const Tokens kDark = {"#1b1e23", "#15171b", "#23272e", "#2b3038", "#353a43", "#4a515c", "#dfe3ea", "#8b93a1",
                      "#2a2f37", "#4c8dff", "#6aa0ff", "rgba(76,141,255,56)", "#e9edf3"};
const Tokens kLight = {"#f4f5f8", "#ffffff", "#ffffff", "#f7f8fa", "#d9dde4", "#b9c0cb", "#1f2430", "#6b7280",
                       "#eef1f6", "#2f6fec", "#4a83f0", "rgba(47,111,236,36)", "#ffffff"};

const char *kStyleTemplate = R"(
QMainWindow, QDialog { background: ${window}; }
QToolBar#mainToolBar { background: ${chrome}; border: none; border-bottom: 1px solid ${border}; padding: 4px 6px; spacing: 2px; }
QToolBar#mainToolBar QToolButton { color: ${text}; background: transparent; border: 1px solid transparent; border-radius: 6px; padding: 4px 9px; }
QToolBar#mainToolBar QToolButton:hover { background: ${hover}; }
QToolBar#mainToolBar QToolButton:checked { background: ${accentSoft}; border-color: ${accent}; }
QToolBar#mainToolBar QToolButton:pressed { background: ${accentSoft}; }
QToolBar::separator { background: ${border}; width: 1px; margin: 5px 6px; }
QMenuBar { background: ${chrome}; color: ${text}; }
QMenuBar::item { padding: 4px 10px; background: transparent; }
QMenuBar::item:selected { background: ${hover}; border-radius: 4px; }
QMenu { background: ${panel}; color: ${text}; border: 1px solid ${border}; padding: 4px; }
QMenu::item { padding: 5px 26px 5px 22px; border-radius: 4px; }
QMenu::item:selected { background: ${accent}; color: #ffffff; }
QMenu::item:disabled { color: ${muted}; }
QMenu::separator { height: 1px; background: ${border}; margin: 4px 8px; }
QStatusBar { background: ${chrome}; color: ${muted}; border-top: 1px solid ${border}; }
QStatusBar QLabel { color: ${muted}; padding: 0 8px; }
QDockWidget { color: ${muted}; }
QDockWidget::title { background: ${chrome}; padding: 6px 10px; text-align: left; }
QScrollArea { background: ${window}; border: none; }
QWidget#controlPanel { background: ${window}; }
CollapsibleSection { background: ${panel}; border: 1px solid ${border}; border-radius: 8px; }
QToolButton#sectionHeader { color: ${text}; background: transparent; border: none; font-weight: bold; padding: 6px 6px; text-align: left; }
QToolButton#sectionHeader:hover { color: ${accent}; }
QLabel { color: ${text}; background: transparent; }
QLabel#muted { color: ${muted}; }
QLabel#valueChip { color: ${text}; background: ${input}; border: 1px solid ${border}; border-radius: 4px; padding: 1px 6px; }
QLineEdit { background: ${input}; color: ${text}; border: 1px solid ${border}; border-radius: 5px; padding: 3px 6px; min-height: 18px; selection-background-color: ${accent}; }
QLineEdit:hover { border-color: ${borderHover}; }
QLineEdit:focus { border-color: ${accent}; }
QLineEdit:disabled { color: ${muted}; background: ${panel}; }
QAbstractSpinBox QLineEdit, QComboBox QLineEdit { background: transparent; border: none; padding: 0px; min-height: 0px; }
QComboBox QAbstractItemView { background: ${panel}; color: ${text}; border: 1px solid ${border}; selection-background-color: ${accent}; selection-color: #ffffff; }
QSlider::groove:horizontal { height: 4px; background: ${border}; border-radius: 2px; }
QSlider::sub-page:horizontal { background: ${accent}; border-radius: 2px; }
QSlider::handle:horizontal { background: ${handle}; border: 2px solid ${accent}; width: 12px; height: 12px; margin: -6px 0; border-radius: 8px; }
QSlider::handle:horizontal:hover { background: ${accent}; }
QSlider::sub-page:horizontal:disabled { background: ${muted}; }
QPushButton { background: ${input}; color: ${text}; border: 1px solid ${border}; border-radius: 6px; padding: 5px 14px; }
QPushButton:hover { border-color: ${accent}; }
QPushButton#primary { background: ${accent}; color: #ffffff; border: none; }
QPushButton#primary:hover { background: ${accentHover}; }
QCheckBox { color: ${text}; spacing: 7px; background: transparent; }
QCheckBox:disabled { color: ${muted}; }
QToolTip { background: ${panel}; color: ${text}; border: 1px solid ${border}; padding: 4px 6px; }
QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
QScrollBar::handle:vertical { background: ${border}; border-radius: 4px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: ${borderHover}; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0px; }
QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }
)";

QPalette paletteFor(Theme::Mode mode)
{
    const Tokens &t = mode == Theme::Dark ? kDark : kLight;
    QPalette p;
    const QColor window(t.window), base(t.input), text(t.text), muted(t.muted), accent(t.accent);
    p.setColor(QPalette::Window, window);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, base);
    p.setColor(QPalette::AlternateBase, QColor(t.panel));
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::Button, QColor(t.panel));
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, QColor("#ff5c5c"));
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, accent);
    p.setColor(QPalette::ToolTipBase, QColor(t.panel));
    p.setColor(QPalette::ToolTipText, text);
    p.setColor(QPalette::Light, QColor(t.borderHover));
    p.setColor(QPalette::Midlight, QColor(t.border));
    p.setColor(QPalette::Mid, QColor(t.border));
    p.setColor(QPalette::Dark, QColor(t.chrome));
    p.setColor(QPalette::Shadow, mode == Theme::Dark ? QColor(0, 0, 0) : QColor(150, 150, 150));
    for (QPalette::ColorRole r : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, r, muted);
    return p;
}

// Fusion with modern, easy-to-read controls:
//  - check box: 16 px rounded box with a light outline when unchecked, filled with the
//    accent colour and a white tick when checked;
//  - combo / spin box: flat rounded field (border lights up on hover, accent on focus)
//    with chevron arrows instead of Fusion's bevelled white buttons.
class AppStyle : public QProxyStyle
{
public:
    AppStyle() : QProxyStyle(QStyleFactory::create(QStringLiteral("Fusion"))) {}

    int pixelMetric(PixelMetric m, const QStyleOption *opt, const QWidget *w) const override
    {
        if (m == PM_IndicatorWidth || m == PM_IndicatorHeight)
            return 16;
        return QProxyStyle::pixelMetric(m, opt, w);
    }

    // Combo and spin boxes are painted here (not by the style sheet): a flat rounded field
    // in the input colour with chevron arrows, matching the line edits.
    void drawComplexControl(ComplexControl cc, const QStyleOptionComplex *opt, QPainter *p,
                            const QWidget *w) const override
    {
        if (cc == CC_ComboBox) {
            if (const auto *cb = qstyleoption_cast<const QStyleOptionComboBox *>(opt)) {
                const Tokens &t = tokens();
                drawField(p, opt, t);
                if (cb->subControls & SC_ComboBoxArrow) {
                    const QRect ar = subControlRect(CC_ComboBox, opt, SC_ComboBoxArrow, w);
                    drawChevron(p, ar, false, QColor((opt->state & State_Enabled) ? t.text : t.muted));
                }
                return;
            }
        }
        if (cc == CC_SpinBox) {
            if (const auto *sb = qstyleoption_cast<const QStyleOptionSpinBox *>(opt)) {
                const Tokens &t = tokens();
                drawField(p, opt, t);
                if (sb->buttonSymbols != QAbstractSpinBox::NoButtons) {
                    const QRect up = subControlRect(CC_SpinBox, opt, SC_SpinBoxUp, w);
                    const QRect down = subControlRect(CC_SpinBox, opt, SC_SpinBoxDown, w);
                    const bool enabled = opt->state & State_Enabled;
                    const struct { QRect r; SubControl sc; bool canStep; bool isUp; } btn[2] = {
                        {up, SC_SpinBoxUp, bool(sb->stepEnabled & QAbstractSpinBox::StepUpEnabled), true},
                        {down, SC_SpinBoxDown, bool(sb->stepEnabled & QAbstractSpinBox::StepDownEnabled), false},
                    };
                    p->save();
                    p->setPen(QPen(QColor(t.border), 1.0));
                    p->drawLine(QPointF(up.left() + 0.5, opt->rect.top() + 5.0),
                                QPointF(up.left() + 0.5, opt->rect.bottom() - 4.0));  // divider
                    p->restore();
                    for (const auto &b : btn) {
                        if (enabled && b.canStep && (sb->activeSubControls & b.sc) && (opt->state & State_MouseOver))
                            p->fillRect(b.r.adjusted(1, 1, -2, -1), QColor(t.hover));
                        drawChevron(p, b.r, b.isUp, QColor(enabled && b.canStep ? t.text : t.muted), 3.0);
                    }
                }
                return;
            }
        }
        QProxyStyle::drawComplexControl(cc, opt, p, w);
    }

    // Wider up/down buttons (18 px) than Fusion's, so they are easy to hit.
    QRect subControlRect(ComplexControl cc, const QStyleOptionComplex *opt, SubControl sc,
                         const QWidget *w) const override
    {
        if (cc == CC_SpinBox) {
            if (const auto *sb = qstyleoption_cast<const QStyleOptionSpinBox *>(opt)) {
                const QRect r = opt->rect;
                const int bw = sb->buttonSymbols == QAbstractSpinBox::NoButtons ? 0 : 18;
                const int half = r.height() / 2;
                switch (sc) {
                case SC_SpinBoxFrame:
                    return r;
                case SC_SpinBoxUp:
                    return bw ? QRect(r.right() - bw, r.top() + 1, bw, half - 1) : QRect();
                case SC_SpinBoxDown:
                    return bw ? QRect(r.right() - bw, r.top() + half, bw, r.height() - half - 1) : QRect();
                case SC_SpinBoxEditField:
                    return QRect(r.left() + 6, r.top() + 1, r.width() - bw - 9, r.height() - 2);
                default:
                    break;
                }
            }
        }
        return QProxyStyle::subControlRect(cc, opt, sc, w);
    }

    QSize sizeFromContents(ContentsType ct, const QStyleOption *opt, const QSize &size,
                           const QWidget *w) const override
    {
        QSize s = QProxyStyle::sizeFromContents(ct, opt, size, w);
        if (ct == CT_ComboBox || ct == CT_SpinBox)
            s.setHeight(qMax(s.height(), 26));
        return s;
    }

    void drawPrimitive(PrimitiveElement pe, const QStyleOption *opt, QPainter *p, const QWidget *w) const override
    {
        if (pe != PE_IndicatorCheckBox) {
            QProxyStyle::drawPrimitive(pe, opt, p, w);
            return;
        }
        const Tokens &t = Theme::current() == Theme::Dark ? kDark : kLight;
        const bool on = opt->state & State_On;
        const bool partial = opt->state & State_NoChange;
        const bool enabled = opt->state & State_Enabled;
        const bool hover = opt->state & State_MouseOver;

        QColor fill = (on || partial) ? QColor(t.accent) : QColor(t.input);
        QColor outline = (on || partial || hover) ? QColor(t.accent) : QColor(t.muted);
        if (!enabled) {
            fill = (on || partial) ? QColor(t.borderHover) : QColor(t.panel);
            outline = QColor(t.borderHover);
        }
        const QRectF r = QRectF(opt->rect).adjusted(1.0, 1.0, -1.0, -1.0);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(QPen(outline, 1.5));
        p->setBrush(fill);
        p->drawRoundedRect(r, 3.5, 3.5);
        p->setPen(QPen(enabled ? QColor(Qt::white) : QColor(t.panel), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        if (on) {
            QPainterPath tick;
            tick.moveTo(r.left() + r.width() * 0.24, r.top() + r.height() * 0.52);
            tick.lineTo(r.left() + r.width() * 0.43, r.top() + r.height() * 0.71);
            tick.lineTo(r.left() + r.width() * 0.78, r.top() + r.height() * 0.30);
            p->drawPath(tick);
        } else if (partial) {
            const double y = r.center().y();
            p->drawLine(QPointF(r.left() + r.width() * 0.26, y), QPointF(r.right() - r.width() * 0.26, y));
        }
        p->restore();
    }

private:
    static const Tokens &tokens() { return Theme::current() == Theme::Dark ? kDark : kLight; }

    static void drawField(QPainter *p, const QStyleOptionComplex *opt, const Tokens &t)
    {
        const bool enabled = opt->state & State_Enabled;
        QColor border(t.border);
        if (enabled && (opt->state & State_HasFocus))
            border = QColor(t.accent);
        else if (enabled && (opt->state & State_MouseOver))
            border = QColor(t.borderHover);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(QPen(border, 1.0));
        p->setBrush(QColor(enabled ? t.input : t.panel));
        p->drawRoundedRect(QRectF(opt->rect).adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);
        p->restore();
    }

    // A "v" (or "^") centred in r.
    static void drawChevron(QPainter *p, const QRect &r, bool up, const QColor &color, double half = 3.5)
    {
        const QPointF c = QRectF(r).center();
        const double h = half * 0.55, dir = up ? -1.0 : 1.0;
        QPainterPath path;
        path.moveTo(c.x() - half, c.y() - dir * h);
        path.lineTo(c.x(), c.y() + dir * h);
        path.lineTo(c.x() + half, c.y() - dir * h);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPath(path);
        p->restore();
    }
};

} // namespace

QString Theme::styleSheet(Mode mode)
{
    const Tokens &t = mode == Dark ? kDark : kLight;
    QString qss = QString::fromLatin1(kStyleTemplate);
    struct Token { const char *key; const char *value; };
    const Token map[] = {
        {"${window}", t.window}, {"${chrome}", t.chrome}, {"${panel}", t.panel}, {"${input}", t.input},
        {"${borderHover}", t.borderHover}, {"${border}", t.border}, {"${text}", t.text}, {"${muted}", t.muted},
        {"${hover}", t.hover}, {"${accentHover}", t.accentHover}, {"${accentSoft}", t.accentSoft},
        {"${accent}", t.accent}, {"${handle}", t.handle},
    };
    for (const Token &kv : map)
        qss.replace(QLatin1String(kv.key), QLatin1String(kv.value));
    return qss;
}

QColor Theme::viewBackground(Mode mode) { return mode == Dark ? QColor("#121418") : QColor("#e8ebf0"); }

QColor Theme::accent(Mode mode) { return QColor(mode == Dark ? kDark.accent : kLight.accent); }

void Theme::apply(Mode mode)
{
    s_mode = mode;
    QApplication::setStyle(new AppStyle);  // Fusion + visible check boxes
    QApplication::setPalette(paletteFor(mode));
    qApp->setStyleSheet(styleSheet(mode));
}

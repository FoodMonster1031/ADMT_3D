#ifndef ADMT_THEME_H
#define ADMT_THEME_H

#include <QColor>
#include <QString>

// Application-wide look: Fusion style + palette + style sheet (dark or light).
class Theme
{
public:
    enum Mode { Dark = 0, Light };

    static void apply(Mode mode);
    static Mode current() { return s_mode; }
    static QString styleSheet(Mode mode);
    static QColor viewBackground(Mode mode);  // 3D view clear colour
    static QColor accent(Mode mode);

private:
    static Mode s_mode;
};

#endif

# App sources shared by the executable and the GUI smoke test
QT += core gui widgets
INCLUDEPATH += $$PWD
HEADERS += $$PWD/MainWindow.h $$PWD/GLView.h $$PWD/LegendWidget.h $$PWD/WideImportDialog.h \
           $$PWD/Theme.h $$PWD/CollapsibleSection.h
SOURCES += $$PWD/MainWindow.cpp $$PWD/GLView.cpp $$PWD/LegendWidget.cpp $$PWD/WideImportDialog.cpp \
           $$PWD/Theme.cpp $$PWD/CollapsibleSection.cpp
win32: LIBS += -lopengl32

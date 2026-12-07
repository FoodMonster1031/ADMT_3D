include(../common.pri)
TEMPLATE = lib
CONFIG += staticlib
QT += core gui
TARGET = admtcore
DESTDIR = $$ADMT_BUILD_ROOT/lib

HEADERS += SurveyPoint.h SurveyDataset.h CsvLoader.h ColorMap.h IdwInterpolator.h \
           VoxelGrid.h ThresholdFilter.h IsoSurface.h OrbitCamera.h SceneBuilder.h \
           Picking.h RecentFiles.h TerrainSurface.h Contours.h SurveyArea.h
SOURCES += SurveyDataset.cpp CsvLoader.cpp ColorMap.cpp IdwInterpolator.cpp \
           VoxelGrid.cpp ThresholdFilter.cpp IsoSurface.cpp OrbitCamera.cpp SceneBuilder.cpp \
           Picking.cpp RecentFiles.cpp TerrainSurface.cpp Contours.cpp SurveyArea.cpp

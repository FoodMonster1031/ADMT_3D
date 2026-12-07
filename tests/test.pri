include(../common.pri)
include(../core/core.pri)
QT += testlib gui
QT -= widgets
CONFIG += console testcase
CONFIG -= app_bundle
TEMPLATE = app
DESTDIR = $$ADMT_BUILD_ROOT/tests/bin
DEFINES += ADMT_TEST_DATA=\\\"$$ADMT_ROOT/tests/data\\\"

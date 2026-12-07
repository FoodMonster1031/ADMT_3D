# Shared qmake settings for all sub-projects
CONFIG += c++11 warn_on
CONFIG -= debug_and_release debug_and_release_target
ADMT_ROOT = $$PWD
ADMT_BUILD_ROOT = $$shadowed($$PWD)
INCLUDEPATH += $$ADMT_ROOT/core
DEFINES += ADMT_SOURCE_DIR=\\\"$$ADMT_ROOT\\\"

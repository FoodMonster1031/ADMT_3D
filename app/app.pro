include(../common.pri)
include(../core/core.pri)
include(app.pri)
TEMPLATE = app
TARGET = ADMT3D
DESTDIR = $$ADMT_BUILD_ROOT/bin
SOURCES += main.cpp
win32: CONFIG += windows

# ---------------------------------------------------------------------------
# Offline package: every Release build (Qt Creator: choose "Release", then Build)
# also fills <project>/dist/ADMT3D with the exe, Qt + MinGW DLLs (windeployqt),
# the mock data and the README, and zips it to <project>/dist/ADMT3D.zip.
# Copy the zip to the target PC, unzip, run ADMT3D.exe - no Qt install needed.
# ---------------------------------------------------------------------------
win32:CONFIG(release, debug|release) {
    DIST_DIR = $$shell_path($$ADMT_ROOT/dist/ADMT3D)
    DIST_ZIP = $$shell_path($$ADMT_ROOT/dist/ADMT3D.zip)
    DIST_EXE = $$shell_path($$DESTDIR/$${TARGET}.exe)
    DIST_APP = $$shell_path($$ADMT_ROOT/dist/ADMT3D/$${TARGET}.exe)
    DIST_DATA = $$shell_path($$ADMT_ROOT/dist/ADMT3D/data/mock)
    DIST_ALL = $$shell_path($$ADMT_ROOT/dist/ADMT3D/*)
    WINDEPLOYQT = $$shell_path($$[QT_INSTALL_BINS]/windeployqt.exe)
    NL = $$escape_expand(\\n\\t)

    QMAKE_POST_LINK += if not exist $$shell_quote($$DIST_DIR) mkdir $$shell_quote($$DIST_DIR) $$NL
    QMAKE_POST_LINK += copy /y $$shell_quote($$DIST_EXE) $$shell_quote($$DIST_DIR) $$NL
    QMAKE_POST_LINK += $$shell_quote($$WINDEPLOYQT) --release --compiler-runtime --no-translations $$shell_quote($$DIST_APP) $$NL
    QMAKE_POST_LINK += xcopy /e /i /y /q $$shell_quote($$shell_path($$ADMT_ROOT/data/mock)) $$shell_quote($$DIST_DATA) $$NL
    QMAKE_POST_LINK += copy /y $$shell_quote($$shell_path($$ADMT_ROOT/README.md)) $$shell_quote($$DIST_DIR) $$NL
    # zip is a convenience: a failure here (e.g. the zip is open) does not fail the build
    QMAKE_POST_LINK += -powershell -NoProfile -Command \"Compress-Archive -Path '$$DIST_ALL' -DestinationPath '$$DIST_ZIP' -Force\" $$NL
    QMAKE_POST_LINK += @echo Offline package ready: $$DIST_DIR
}

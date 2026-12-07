# Link against the static core library
LIBS += -L$$ADMT_BUILD_ROOT/lib -ladmtcore
PRE_TARGETDEPS += $$ADMT_BUILD_ROOT/lib/libadmtcore.a

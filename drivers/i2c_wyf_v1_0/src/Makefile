COMPILER=
ARCHIVER=
CP=cp
COMPILER_FLAGS=-c
EXTRA_COMPILER_FLAGS=
LIB=libxil.a

RELEASEDIR=../../../lib
INCLUDEDIR=../../../include
INCLUDES=-I./. -I${INCLUDEDIR}

# Windows toolchains may pass a literal wildcard to gcc or ar.
INCLUDEFILES := $(wildcard *.h)
LIBSOURCES := $(wildcard *.c)
OUTS := $(LIBSOURCES:.c=.o)

.PHONY: libs include clean

libs:
	echo "Compiling i2c_wyf..."
	$(COMPILER) $(COMPILER_FLAGS) $(EXTRA_COMPILER_FLAGS) $(INCLUDES) $(LIBSOURCES)
	$(ARCHIVER) -r ${RELEASEDIR}/${LIB} ${OUTS}
	$(MAKE) clean

include:
	${CP} $(INCLUDEFILES) $(INCLUDEDIR)

clean:
	rm -f -- $(OUTS)

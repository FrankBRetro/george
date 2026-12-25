# GEORGE - a Dragon 32 emulator for the Atari ST
#   make            GEORGE.PRG         (SPASM: the folder with spasm and spcc; built there with make tools)
#   make test       compares the compiled code with a plain interpreter (needs D32.ROM in this folder)
SPASM ?= ../spasm
SRC := src/main.c src/full.c src/sound.c src/jit.c src/machine.c src/files.c src/tape.c src/video.c src/m6809rt.s src/video.s src/hw.s
GEORGE.PRG: $(SRC) $(wildcard src/*.h)
	@mkdir -p build
	"$(SPASM)/bin/spcc" -quiet "-L$(SPASM)/lib" -o build/george.s $(SRC)
	"$(SPASM)/bin/spasm" -quiet -align -nosym -DSTACK=16384 -Ftos -tos-flags=23 -o $@ build/george.s
	@ls -l $@
src/ztab.h: tools/mktab.py
	python3 tools/mktab.py $@
test:
	SPASM="$(SPASM)" sh tests/run.sh
check: GEOTEST.TOS
GEOTEST.TOS: tests/check.c src/jit.c src/machine.c src/files.c src/tape.c src/video.c src/m6809rt.s src/video.s
	@mkdir -p build
	"$(SPASM)/bin/spcc" -quiet "-L$(SPASM)/lib" -o build/check.s tests/check.c src/jit.c src/machine.c src/files.c src/tape.c src/video.c src/m6809rt.s src/video.s
	"$(SPASM)/bin/spasm" -quiet -align -nosym -DSTACK=16384 -Ftos -tos-flags=23 -o $@ build/check.s
clean:
	rm -rf build
.PHONY: check test clean

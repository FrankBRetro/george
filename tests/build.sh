#!/bin/sh
# builds the tester and the host program in build/. SPASM: where spasm is
set -e
cd "$(dirname "$0")/.."; SPASM=${SPASM:-../spasm}; mkdir -p build
cc -std=gnu99 -O2 -w -o build/host tests/emu/cpu.c tests/emu/ref.c tests/emu/host.c -lm
"$SPASM/bin/spcc" -quiet "-L$SPASM/lib" -o build/tester.s tests/tmain.c src/jit.c src/machine.c src/files.c src/tape.c src/video.c src/m6809rt.s src/video.s
"$SPASM/bin/spasm" -quiet -align -monst -Ftos -o build/TESTER.TOS build/tester.s

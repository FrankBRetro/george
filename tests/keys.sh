#!/bin/sh
# The keys that leave full screen, on the simulated Atari. No ROM is needed: a made-up one does nothing but wait.
#   sh tests/keys.sh          after make
set -e
cd "$(dirname "$0")/.."; mkdir -p build/keys; cc -std=gnu99 -O2 -w -o build/emu tests/emu/emu68.c tests/emu/gem.c tests/emu/cpu.c -lm
cp GEORGE.PRG build/keys/X.PRG; cd build/keys
python3 -c "open('D32.ROM', 'wb').write(b'\x20\xfe' + bytes(0x3ff0) + b'\x80\x00' * 7)"
try() { printf "$2" > s; rm -f *.INF; k=$3; w=$1; shift 3; if env FULLKEYS="$k" LOWREZ=1 EMU_MULTI=1 "$@" ../emu -gem s X.PRG > out.txt 2>&1; then echo "$w: ok"; else echo "$w: WRONG"; tail -3 out.txt; bad=1; fi; }
bad=0
try "F9 sleeps, and wakes" 'key F10\nidle 30\nexpect asleep\nkey F9\nidle 5\nabsent asleep\nkey F9\nidle 3\nexpect asleep\nkey F10\nidle 30\nabsent asleep\nmessage 50\n' "300:0x43,380:0xc3,900:0x61,960:0xe1"
try "F10 runs on in the background, until the window comes to the front" 'key F10\nidle 30\nmessage 30\nidle 5\nabsent paused\nmessage 21\nidle 5\nmessage 30\nidle 1\nexpect paused\nmessage 50\n' "300:0x44,380:0xc4"
try "Undo" 'key F10\nidle 30\nmessage 30\nidle 1\nexpect paused\nmessage 50\n' "300:0x61,380:0xe1"
try "Control-Alternate-Esc, and Esc alone" 'key F10\n' "200:1,240:0x81,300:0x1d,320:0x38,400:1,450:0x81,460:0x9d,470:0xb8" EMU_SPRINT=1 EMU_MINT=1
exit $bad

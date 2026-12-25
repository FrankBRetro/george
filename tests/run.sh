#!/bin/sh
# Compares the compiled code with the interpreter in tests/emu/ref.c, in four ways: s one instruction a block, e exact flags, n normal, nh normal with short frames.
#   sh tests/run.sh [folder with .PAK, .DSN and .CAS files] [frames]      D32.ROM must be in the main folder
# Keys and joysticks are pressed at random (99). Tapes are compared once they have been loaded, from frame 2500 on.
# Without exact flags, flag bits that nothing uses may differ where an interrupt pushes them away from the stack's top: look, before you worry.
set -e
cd "$(dirname "$0")/.."; SPASM=${SPASM:-../spasm}; export SPASM; sh tests/build.sh
[ -f D32.ROM ] || { echo "D32.ROM is missing"; exit 1; }
cp D32.ROM build/; here=$(pwd); cd build; n=${2:-1000}; bad=0; ok=0
for m in s e n nh; do ./host -c 2 TESTER.TOS - 300 $m | tail -1; done
if [ -n "$1" ]; then
    case "$1" in /*) d=$1;; *) d=$here/$1;; esac
    for f in "$d"/*.[pP][aA][kK] "$d"/*.[dD][sS][nN] "$d"/*.[cC][aA][sS]; do
        [ -f "$f" ] || continue; e=${f##*.}; rm -f g.*; cp -f "$f" "g.$e"; s=0; case $e in [cC]*) s=2500; SYNCAT=$s; export SYNCAT;; *) unset SYNCAT;; esac
        for m in ${MODES:-s n}; do
            ./host -c 2 TESTER.TOS "g.$e" $((s + n)) $m 99 > out.txt 2>&1 || true
            if grep -q "last third" out.txt; then ok=$((ok+1)); else bad=$((bad+1)); echo "$f $m: $(head -1 out.txt)"; fi
        done
    done
    echo "$ok the same, $bad not"
fi

# GEORGE

A Dragon 32 for the Atari ST, STE, TT and Falcon. It compiles the Dragon's 6809 code to 68000 code while it runs (a JIT),
which is what makes it usable on an 8 MHz ST. It runs in a GEM window, or full screen in ST low resolution (320 x 200, with the border).

(C) 2026 Francis C Bullen. Free software: GNU GPL, version 2 or later (see LICENSE).
**The Dragon's ROM is not included**, and must not be added to this repository.

## Starting it

Needs 1 MB. Put the ROM of a Dragon 32 beside `GEORGE.PRG` as `D32.ROM` (16384 bytes; 16 more at the start, as some emulators have, are fine),
or choose it when GEORGE asks. Then *File, Open*, or start GEORGE with a file.

| File | |
|---|---|
| `.CAS` | tape. It is loaded and started by itself, fast if the program uses the ROM's routines |
| `.PAK` | programs and full snapshots of the PC emulators; also cartridges |
| `.DSN` | snapshot of DREaM on the Amiga. GEORGE saves these, too |
| `.ROM` `.CCC` `.DGN` | cartridge |
| `.BIN` | machine code with a DragonDOS or CoCo header |

Not supported: packed snapshots (`.D32`, `.D64`, `.D96`), disks, `.WAV` tapes, the Dragon 64.

## Keys

The keyboard is by position, as on a Dragon: what is over the digits is where the Dragon has it (`"` is Shift 2, `(` is Shift 8).

| ST | Dragon |
|---|---|
| Esc | BREAK |
| Home, Tab, `]` | CLEAR |
| Backspace, arrows | arrows. Backspace is the left one, which deletes |
| `'` or `\` | `:` and with Shift `*` |
| `[` | `@` |
| **F10** | full screen. In full screen: back to the window, and it runs on, even while another window is in front |
| **F9** | sleep: back to the window, and everything stands still. F9 or full screen wakes it |
| Undo | back to the window as it was: *Pause in background* decides |
| Control-Alternate-Esc | in full screen: ends GEORGE |
| **F8** | in full screen: off and on, and load the tape again |
| ^O ^S ^R ^F ^Q | open, save, reset, full screen, quit (in the window) |

A joystick in port 1 is the Dragon's right, left, or both joysticks (*Options*). *Arrows are a joystick* does the same with the arrow keys, and Control or Alternate to fire.
It moves to the ends and the middle only: programs that need an analogue stick are hard to play. In a window the joystick works under SpriNT only.

## Options

- **Not above 100%**: runs at a Dragon's speed at most.
- **Steady 50 Hz**: the 6809 gets as much time as is left, so that programs that wait for the frame run at full speed with a slower processor.
- **Pause in background**: stands still, and uses no processor time, while another window is in front. Off until it is chosen.
- **Dragon's colours**: changes seven of GEM's 16 colours while the window is in front.
- **Exact flags**: compiles every flag. Slower; try it if something goes wrong.

The settings are kept in `GEORGE.INF`.

### SpriNT

Full screen gets a workspace of its own, so other programs go on running, and Control-Alternate-1 to 9 change to another workspace and back.
GEORGE stands still while its full screen is not shown. A window in a workspace that is not shown counts as one in the background.
On other systems full screen takes the whole machine.

## Speed

On a simulated 8 MHz ST, 25 programs ran at 33% to 97% of a Dragon, half of them at 69% or more, without the time that GEM needs to show the window.
Not measured on a real machine.

## Building

    make                (SPASM=../spasm: the folder with spasm and spcc)
    make test           D32.ROM in this folder; sh tests/run.sh FOLDER compares programs, too
    make check          GEOTEST.TOS: the same without a second machine, for emulators; see tests/check.c

| | |
|---|---|
| `src/jit.c`, `m6809rt.s` | the compiler, and what its code calls |
| `src/machine.c` | memory, ports, interrupts, frames |
| `src/tape.c`, `files.c` | tapes, and the other files |
| `src/video.c`, `video.s` | the picture |
| `src/sound.c` | DMA samples, or a tone of the same pitch on the sound chip |
| `src/main.c`, `full.c`, `hw.s` | GEM, full screen, keyboard |
| `tools/mktab.py` | makes the table of 6809 instructions; also a disassembler (`-d`) |
| `tests/` | a plain 6809 interpreter that the compiled code is compared with, and simulators of a 68000 and of GEM (MIT) |

The character set is drawn for GEORGE. The layouts of `.PAK` and `.DSN` were worked out from files.

## Tested

In simulators, and under SpriNT in SpriNTtoMac (headless, 32 bits): window, full screen and `GEOTEST`. 25 programs, with random keys and joysticks, did the same as a plain interpreter, block by block.
**Not yet tried:** Hatari, a real ST, STE, TT or Falcon, MultiTOS and MagiC, the sound, the joystick,
and screens with 2 and 8 planes.

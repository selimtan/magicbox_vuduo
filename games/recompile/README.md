# Magic Box Recompile

The two workers use the statically translated 68000 and Z80 code from the user's own `sf2.zip` (World 910522) and `gigawing.zip` (USA 990222). They share the same Magic Box display, input and ALSA frontend as the native arcade workers. On a missing translated CPU block, the worker exits through the normal Games error and restore path. The existing CPS1 and CPS2 engines have separate executables.

Build in the local Ubuntu 20.04 environment with the Magic Box Games MIPS SDK and `qemu-mipsel`. Use a dedicated, writable checkout of [cps2recomp](https://github.com/tmcleroy/cps2recomp) at `504e19bed6947e63bf13ea407357bd689179c632`. Use private input and output directories for the ROMs, generated source and executables.

```sh
bash games/recompile/build.sh /path/to/cps2recomp /path/to/games-sdk /path/to/private-roms /path/to/private-output
```

The receiver's two launchers and accompanying `.gz` bundles go under `/usr/lib/magicbox/games/`. The launchers expand one executable into anonymous temporary storage for the current process. The menu looks for the corresponding ROM ZIPs in the existing Magic Box game roots. This permits the same ROM to be opened with either worker. The generated binaries and ROMs are private local artifacts.

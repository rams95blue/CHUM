#!/bin/sh
# Cross-build from Linux (mingw-w64) or an MSYS2 MinGW64 shell on Windows.
set -e
CC=${CC:-x86_64-w64-mingw32-gcc}
WINDRES=${WINDRES:-x86_64-w64-mingw32-windres}
CFLAGS="-O2 -Wall -Wextra -Wno-unused-parameter -std=c11 -static -static-libgcc -s"
mkdir -p build
$WINDRES res/chum.rc -O coff -o build/res.o
$WINDRES res/chum_cli.rc -O coff -o build/res_cli.o
$CC $CFLAGS -o build/chum-cli.exe src/cli.c src/app.c src/ry.c src/hidio_win.c build/res_cli.o -lhid -lsetupapi
$CC $CFLAGS -mwindows -o build/CHUM.exe src/gui.c src/music.c src/app.c src/ry.c src/hidio_win.c build/res.o \
    -lhid -lsetupapi -lcomdlg32 -lgdi32 -lmsimg32 -lwinmm
echo "built: build/CHUM.exe build/chum-cli.exe"

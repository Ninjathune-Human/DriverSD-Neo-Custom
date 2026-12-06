#!/bin/sh
# check-mingw.sh - verifie que le code Windows compile sans avertissement (MinGW).
# La reference reste MSVC en CI ; ui.c est exclu (en-tete WebView2 disponible en CI seulement).
set -e
cd "$(dirname "$0")/.."
CC=x86_64-w64-mingw32-gcc
FLAGS="-std=c11 -c -Wall -Wextra -Werror -I. -DUNICODE -D_UNICODE -D_WIN32_WINNT=0x0A00 -DWINVER=0x0A00 -o /dev/null"
for f in config.c render.c actions.c plugins.c neo.c obs.c updater.c claude.c DriverSD-Neo-Custom.c tests/test_win.c; do
    [ -f "$f" ] || continue
    $CC $FLAGS "$f"
    echo "mingw OK : $f"
done

#!/bin/sh
# run.sh - compile et lance les tests purs (sans Windows) avec gcc.
# Chaque ligne : nom du test, puis les .c purs dont il a besoin.
set -e
cd "$(dirname "$0")/.."
mkdir -p tests/bin
CFLAGS="-std=c11 -Wall -Wextra -Werror -I. -D_POSIX_C_SOURCE=200809L"
while read -r nom sources; do
    [ -z "$nom" ] && continue
    gcc $CFLAGS "tests/$nom.c" $sources -o "tests/bin/$nom" -lm
    "./tests/bin/$nom"
done <<'EOF'
test_neoproto
test_json json.c
test_model model.c json.c
test_pluginmf pluginmf.c json.c model.c
test_obsproto obsproto.c json.c model.c
test_uimsg uimsg.c json.c model.c
EOF

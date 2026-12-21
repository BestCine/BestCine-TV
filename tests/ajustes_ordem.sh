#!/bin/bash
# Ordem da barra lateral e da TV ao vivo, e favoritos primeiro em Todos.
#
#   bash tests/ajustes_ordem.sh
set -eu
cd "$(dirname "$0")/.."
sources=()
for source in src/*.c src/dts/*.c; do
  case "$source" in src/main.c|src/ajustes.c) continue;; esac
  sources+=("$source")
done
cc -DAJUSTES_TESTE "${sources[@]}" tests/ajustes_ordem.c -Isrc -o "${TMPDIR:-/tmp}/nuvio-ajustes-ordem" \
  -O1 -g -I/opt/homebrew/include -I/opt/homebrew/include/SDL2 \
  -L/opt/homebrew/lib -lSDL2 -lSDL2_image -lSDL2_ttf -lz -framework OpenGL \
  -Wno-deprecated-declarations -Wno-macro-redefined
"${TMPDIR:-/tmp}/nuvio-ajustes-ordem"

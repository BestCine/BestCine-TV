#!/bin/bash
# PNGs das folhas de ordem da barra lateral e da TV ao vivo (ver o .c).
# Nao entra na suite (tools/testa-tudo.sh pula *_shot.sh).
#
#   bash tests/ajustes_ordem_shot.sh /tmp/nv-ajustes-ordem
set -eu
cd "$(dirname "$0")/.."
NUVIO_DADOS=$(mktemp -d "${TMPDIR:-/tmp}/nuvio-ajustes-ordem-shot.XXXXXX"); export NUVIO_DADOS
trap 'rm -rf "$NUVIO_DADOS"' EXIT
sources=()
for source in src/*.c src/dts/*.c; do
  case "$source" in src/main.c|src/ajustes.c) continue;; esac
  sources+=("$source")
done
cc "${sources[@]}" tests/ajustes_ordem_shot.c -Isrc -o "${TMPDIR:-/tmp}/nuvio-ajustes-ordem-shot" \
  -O1 -g -I/opt/homebrew/include -I/opt/homebrew/include/SDL2 \
  -L/opt/homebrew/lib -lSDL2 -lSDL2_image -lSDL2_ttf -lz -framework OpenGL \
  -Wno-deprecated-declarations -Wno-macro-redefined
"${TMPDIR:-/tmp}/nuvio-ajustes-ordem-shot" "$@"

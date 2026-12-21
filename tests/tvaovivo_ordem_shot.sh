#!/bin/bash
export TMPDIR="${TMPDIR:-/tmp}"
TMPDIR="${TMPDIR%/}"
# TV ao vivo: ordem das categorias e favoritos primeiro em Todos, em PNG. Nao entra na suite
# (tools/testa-tudo.sh pula *_shot.sh): precisa de janela GL e de olho humano.
#
#   bash tests/tvaovivo_ordem_shot.sh /tmp/nv-tvaovivo-ordem
set -eu
cd "$(dirname "$0")/.."

NUVIO_DADOS=$(mktemp -d ${TMPDIR:-/tmp}/nuvio-tvaovivo-ordem-shot.XXXXXX)
export NUVIO_DADOS
trap 'rm -rf "$NUVIO_DADOS"' EXIT

sources=()
for source in src/*.c src/dts/*.c; do
  case "$source" in src/main.c|src/guia.c) continue;; esac
  sources+=("$source")
done
# src/guia.c e INCLUIDO pelo teste: desenharCard e a lista de canais sao
# estaticos, e semear por dentro e o unico jeito de fotografar sem addon no ar.
cc "${sources[@]}" tests/tvaovivo_ordem_shot.c -Isrc -o ${TMPDIR:-/tmp}/nuvio-tvaovivo-ordem-shot \
  -O1 -g \
  -I/opt/homebrew/include -I/opt/homebrew/include/SDL2 \
  -L/opt/homebrew/lib -lSDL2 -lSDL2_image -lSDL2_ttf -lz -framework OpenGL \
  -Wno-deprecated-declarations -Wno-macro-redefined
${TMPDIR:-/tmp}/nuvio-tvaovivo-ordem-shot "$@"

#!/bin/bash
# Ordem de lista curta em codigo de Lehmer (barra lateral, TV ao vivo).
#
#   bash tests/ordemlista.sh
set -eu
cd "$(dirname "$0")/.."
flags=()
if [ "${SANITIZE:-0}" = 1 ]; then flags+=(-fsanitize=address,undefined -fno-omit-frame-pointer); fi
cc ${flags[@]+"${flags[@]}"} tests/ordemlista.c \
  -Isrc -o "${TMPDIR:-/tmp}/nuvio-ordemlista-tests" -O1 -g -Wall -Wextra
"${TMPDIR:-/tmp}/nuvio-ordemlista-tests"

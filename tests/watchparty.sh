#!/bin/bash
# Testes unitarios do motor Watch Party (watchparty.c).
set -eu
cd "$(dirname "$0")/.."
cc src/watchparty.c src/js.c src/jsw.c tests/watchparty.c -Isrc \
  -o "${TMPDIR:-/tmp}/nuvio-watchparty" -lpthread -lm
"${TMPDIR:-/tmp}/nuvio-watchparty"

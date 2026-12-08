# Funcoes para achar o motor P2P ja compilado. Quem usa: tools/android.sh,
# tools/arm.sh, tools/tpk.sh (e, por eles, release-android.sh/release-samsung.sh).
#
#   . tools/p2p-motor/pasta.sh
#   nv_p2p_resolver android     # define NV_P2P_DIR (pasta da plataforma) ou ""
#
# A RAIZ tem uma subpasta por plataforma, cada uma montada pelo seu build-*.sh:
#   <raiz>/android/{lib/<abi>/*.a, include/}      tools/p2p-motor/build-android.sh
#   <raiz>/arm/{build-arm/..., nuvio-engine/include/}   build-arm.sh (LG webOS)
#   <raiz>/tpk/{libnuvio_engine.so, include/}     build-tpk.sh (Tizen 6+)
#   <raiz>/licenses/                              avisos que o motor exige
#
# QUAL RAIZ: $NUVIO_P2P_MOTOR; sem ela, ~/.nuvio-p2p-motor ou
# /Volumes/ExternalSSD/nuvio-p2p-motor, a primeira que existir. NUVIO_P2P_MOTOR=none
# compila SEM motor de proposito (build de desenvolvimento). Nenhuma raiz
# achada = sem motor, como antes do F10.
#
# FALHA ALTO: raiz configurada (ou achada) mas faltando uma biblioteca da
# plataforma = exit 2. Nunca publicar um pacote sem motor por engano.

nv_p2p_raiz() {
  NV_P2P_RAIZ=""
  if [ -n "${NUVIO_P2P_MOTOR:-}" ]; then
    [ "$NUVIO_P2P_MOTOR" = none ] || NV_P2P_RAIZ="$NUVIO_P2P_MOTOR"
    return 0
  fi
  local c
  for c in "$HOME/.nuvio-p2p-motor" /Volumes/ExternalSSD/nuvio-p2p-motor; do
    [ -d "$c" ] && { NV_P2P_RAIZ="$c"; return 0; }
  done
  return 0
}

nv_p2p_resolver() {  # $1 = android | arm | tpk
  nv_p2p_raiz
  NV_P2P_DIR=""
  [ -n "$NV_P2P_RAIZ" ] || { echo "  motor P2P: DESLIGADO (sem pasta; NUVIO_P2P_MOTOR=${NUVIO_P2P_MOTOR:-<vazio>})" >&2; return 0; }
  local d="$NV_P2P_RAIZ/$1" f falta=""
  case "$1" in
    android) for f in arm64-v8a armeabi-v7a; do
               for l in libnuvio_engine.a libtorrent-rasterbar.a libssl.a libcrypto.a; do
                 [ -s "$d/lib/$f/$l" ] || falta="$falta lib/$f/$l"; done; done
             [ -s "$d/include/nuvio_engine/nuvio_engine.h" ] || falta="$falta include/nuvio_engine/nuvio_engine.h" ;;
    arm)     for l in build-arm/libnuvio_engine.a build-arm/_deps/nuvio_libtorrent-build/libtorrent-rasterbar.a \
                      nuvio-engine/include/nuvio_engine/nuvio_engine.h; do
               [ -s "$d/$l" ] || falta="$falta $l"; done ;;
    tpk)     for l in libnuvio_engine.so include/nuvio_engine/nuvio_engine.h; do
               [ -s "$d/$l" ] || falta="$falta $l"; done ;;
  esac
  if [ -n "$falta" ]; then
    echo "motor P2P: $d incompleta, faltando:$falta" >&2
    echo "  rode tools/p2p-motor/build-$1.sh, ou NUVIO_P2P_MOTOR=none para compilar SEM motor de proposito" >&2
    exit 2
  fi
  NV_P2P_DIR="$d"
  echo "  motor P2P: LIGADO ($d)" >&2
}

# Fonte do motor: nuvio-engine 0.1.7 (371c9fa, com piece-files automatico
# quando o sistema de arquivos da TV nao suporta FALLOC_FL_PUNCH_HOLE +
# urgent-hedge + top-priority-first) + patches locais (backpressure no loopback
# HTTP + compatibilidade ARMv7 glibc 2.12 no range_release.cpp).
# Idempotente: patches ja aplicados = nada; outro estado = volta ao commit e aplica.
# So mexe em src/ include/ tests/ cmake/ do clone (o build pode estar dentro dele).
NV_P2P_COMMIT=371c9fa
nv_p2p_fonte() {  # $1 = clone do nuvio-engine
  local dir p1 p2
  dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
  p1="$dir/loopback-backpressure.patch"
  p2="$dir/range-release-armv7.patch"
  git -C "$1" fetch -q origin "$NV_P2P_COMMIT" 2>/dev/null || git -C "$1" fetch -q origin 2>/dev/null || true
  git -C "$1" checkout -q "$NV_P2P_COMMIT"
  if git -C "$1" apply -R --check "$p1" 2>/dev/null &&
     git -C "$1" apply -R --check "$p2" 2>/dev/null; then return 0; fi
  git -C "$1" reset -q --hard "$NV_P2P_COMMIT"
  git -C "$1" clean -fdq -- src include tests cmake
  git -C "$1" apply "$p1"
  git -C "$1" apply "$p2"
  echo "  motor P2P: $NV_P2P_COMMIT (0.1.7) + loopback-backpressure.patch + range-release-armv7.patch" >&2
}

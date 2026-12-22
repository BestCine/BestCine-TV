// Fronteira com o nuvio-engine real (API C, NUVIO_ENGINE_API_VERSION 3: 0.1.7
// oficial com armazenamento por peca quando o FS da TV nao tem PUNCH_HOLE,
// urgent-hedge e top-priority-first). No .tpk (dlopen), aceita tambem a API 4
// legada (0.1.3 + janela-334) para nao quebrar auto-update de .tpk antigo.
// So compila o motor com -DNV_P2P_MOTOR e as bibliotecas ligadas
// (tools/p2p-motor/). Sem isso, p2pmotor_ops_reais() devolve NULL e o resto do
// app ve "sem motor neste pacote".
//
// Android e LG: o motor e ESTATICO dentro do binario. .tpk (Tizen 6+):
// -DNV_P2P_MOTOR_DLOPEN. A libnuvio_engine.so vai no pacote ao lado da
// libnuvio.so e e aberta por dlopen NA PRIMEIRA PERGUNTA (nao no arranque).
// Ligar direto (NEEDED) quebraria a auto-atualizacao do .tpk: uma
// libnuvio.so nova encenada em data/ num pacote antigo, sem a .so do motor,
// nao carregaria e o app nao abriria. Com dlopen, sem a .so = "sem motor".
// dladdr/Dl_info (carregar, abaixo) so existem com _GNU_SOURCE no glibc. No .tpk
// o -include src/tpk.h puxa os headers do sistema antes deste arquivo, entao o
// define aqui chega tarde: tools/tpk.sh passa -D_GNU_SOURCE a ESTE arquivo.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "p2pmotor.h"
#include <stddef.h>

static const char *erroCarga = "";
const char *p2pmotor_motor_erro(void) { return erroCarga; }

#ifndef NV_P2P_MOTOR
#ifdef NV_TPK40
#include <stdint.h>
#include <stdio.h>
#include <string.h>

// Ponte P2P exclusiva do NuvioTpk40 (Samsung Tizen 4.0 / 5.0 / 5.5).
// O host C# (tizen-tpk/NuvioTpk40/P2pMotor40.cs, MonoTorrent 100% gerenciado)
// registra estes callbacks no arranque via nv_tpk40_p2p_registrar; o Tizen 6+
// (que compila com -DNV_P2P_MOTOR e sem -DNV_TPK40) nao passa por este bloco.
typedef void (*Tpk40VersaoFn)(char *out, uint32_t n);
typedef int  (*Tpk40CriarFn)(const char *dados, const char *cache, uint64_t ram,
                             uint64_t disco, uint64_t upload_bps, uint64_t janela, void **motor);
typedef void (*Tpk40DestruirFn)(void *motor);
typedef int  (*Tpk40AddMagnetFn)(void *motor, const char *magnet, uint64_t *rid);
typedef int  (*Tpk40PollFn)(void *motor, int *tipo, uint64_t *rid,
                            char *tid, uint32_t ntid, char *sid, uint32_t nsid,
                            char *url, uint32_t nurl, char *msg, uint32_t nmsg);
typedef int  (*Tpk40QtdArqFn)(void *motor, const char *tid, uint32_t *n);
typedef int  (*Tpk40ArqFn)(void *motor, const char *tid, uint32_t i,
                           char *path, uint32_t np, uint64_t *tam);
typedef int  (*Tpk40PrepararFn)(void *motor, const char *tid, uint32_t idx, uint64_t *rid);
typedef void (*Tpk40PararStreamFn)(void *motor, const char *sid);
typedef void (*Tpk40RemoverFn)(void *motor, const char *tid);
typedef int  (*Tpk40StatsFn)(void *motor, uint64_t *ram_usada, uint64_t *disco_motor,
                             uint64_t *baixando_bps, uint64_t *baixado, uint32_t *pares,
                             uint64_t *janela_apagado, uint64_t *janela_rebaixadas,
                             int *janela_sem_suporte);

static struct {
  int registrado;
  Tpk40VersaoFn versao;
  Tpk40CriarFn criar;
  Tpk40DestruirFn destruir;
  Tpk40AddMagnetFn add_magnet;
  Tpk40PollFn poll;
  Tpk40QtdArqFn qtd_arquivos;
  Tpk40ArqFn arquivo;
  Tpk40PrepararFn preparar;
  Tpk40PararStreamFn parar_stream;
  Tpk40RemoverFn remover;
  Tpk40StatsFn stats;
} T40;

static char t40VersaoBuf[64];

__attribute__((visibility("default")))
void nv_tpk40_p2p_registrar(
    Tpk40VersaoFn versao,
    Tpk40CriarFn criar,
    Tpk40DestruirFn destruir,
    Tpk40AddMagnetFn add_magnet,
    Tpk40PollFn poll,
    Tpk40QtdArqFn qtd_arquivos,
    Tpk40ArqFn arquivo,
    Tpk40PrepararFn preparar,
    Tpk40PararStreamFn parar_stream,
    Tpk40RemoverFn remover,
    Tpk40StatsFn stats) {
  T40.versao = versao;
  T40.criar = criar;
  T40.destruir = destruir;
  T40.add_magnet = add_magnet;
  T40.poll = poll;
  T40.qtd_arquivos = qtd_arquivos;
  T40.arquivo = arquivo;
  T40.preparar = preparar;
  T40.parar_stream = parar_stream;
  T40.remover = remover;
  T40.stats = stats;
  T40.registrado = (criar && destruir && add_magnet && poll && qtd_arquivos && arquivo && preparar) ? 1 : 0;
  if (T40.registrado) {
    t40VersaoBuf[0] = 0;
    if (T40.versao) T40.versao(t40VersaoBuf, (uint32_t)sizeof t40VersaoBuf);
    if (!t40VersaoBuf[0]) snprintf(t40VersaoBuf, sizeof t40VersaoBuf, "MonoTorrent (Tizen 4/5)");
    printf("[p2p-motor] host Tizen 4/5 registrado: %s\n", t40VersaoBuf);
    fflush(stdout);
  }
}

static const char *t40Versao(void) {
  if (!t40VersaoBuf[0] && T40.versao) T40.versao(t40VersaoBuf, (uint32_t)sizeof t40VersaoBuf);
  return t40VersaoBuf[0] ? t40VersaoBuf : "MonoTorrent (Tizen 4/5)";
}
static int t40Criar(const P2pmConfig *c, void **m) {
  if (!T40.criar || !c || !m) return -1;
  return T40.criar(c->dados ? c->dados : "", c->cache ? c->cache : "",
                   c->ram, c->disco, c->upload_bps, c->janela, m);
}
static void t40Destruir(void *m) {
  if (T40.destruir && m) T40.destruir(m);
}
static int t40AddMagnet(void *m, const char *magnet, uint64_t *rid) {
  if (!T40.add_magnet || !m || !magnet || !rid) return -1;
  return T40.add_magnet(m, magnet, rid);
}
static int t40Poll(void *m, P2pmEvento *ev) {
  int tipo = 0;
  uint64_t rid = 0;
  if (!T40.poll || !m || !ev) return 0;
  memset(ev, 0, sizeof *ev);
  if (!T40.poll(m, &tipo, &rid,
                ev->tid, (uint32_t)sizeof ev->tid,
                ev->sid, (uint32_t)sizeof ev->sid,
                ev->url, (uint32_t)sizeof ev->url,
                ev->msg, (uint32_t)sizeof ev->msg)) return 0;
  ev->tipo = tipo;
  ev->rid = rid;
  return 1;
}
static int t40QtdArquivos(void *m, const char *tid, size_t *n) {
  uint32_t q = 0;
  if (!T40.qtd_arquivos || !m || !tid || !n) return -1;
  if (T40.qtd_arquivos(m, tid, &q) != 0) return -1;
  *n = (size_t)q;
  return 0;
}
static int t40Arquivo(void *m, const char *tid, size_t i, char *path, unsigned np, uint64_t *tam) {
  if (!T40.arquivo || !m || !tid || !path || !tam) return -1;
  return T40.arquivo(m, tid, (uint32_t)i, path, (uint32_t)np, tam);
}
static int t40Preparar(void *m, const char *tid, uint32_t idx, uint64_t *rid) {
  if (!T40.preparar || !m || !tid || !rid) return -1;
  return T40.preparar(m, tid, idx, rid);
}
static void t40PararStream(void *m, const char *sid) {
  if (T40.parar_stream && m && sid) T40.parar_stream(m, sid);
}
static void t40Remover(void *m, const char *tid) {
  if (T40.remover && m && tid) T40.remover(m, tid);
}
static int t40Stats(void *m, P2pmStats *s) {
  uint32_t pares = 0;
  if (!T40.stats || !m || !s) return -1;
  memset(s, 0, sizeof *s);
  if (T40.stats(m, &s->ram_usada, &s->disco_motor, &s->baixando_bps, &s->baixado,
                &pares, &s->janela_apagado, &s->janela_rebaixadas, &s->janela_sem_suporte) != 0)
    return -1;
  s->pares = (unsigned)pares;
  return 0;
}

static const P2pmOps REAIS_TPK40 = {
  t40Versao, t40Criar, t40Destruir, t40AddMagnet, t40Poll,
  t40QtdArquivos, t40Arquivo, t40Preparar, t40PararStream, t40Remover, t40Stats
};

const P2pmOps *p2pmotor_ops_reais(void) {
  if (!T40.registrado) {
    erroCarga = "Tizen 4/5 P2P host did not register callbacks";
    return NULL;
  }
  return &REAIS_TPK40;
}
#else
const P2pmOps *p2pmotor_ops_reais(void) { return NULL; }
#endif
#else

#include "nuvio_engine/nuvio_engine.h"
#include <stdio.h>
#include <string.h>

#ifdef NV_P2P_MOTOR_DLOPEN
#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>
static struct {
  __typeof__(nuvio_engine_api_version) *api_version;
  __typeof__(nuvio_engine_version_string) *version_string;
  __typeof__(nuvio_engine_protocol_backend_version) *protocol_backend_version;
  __typeof__(nuvio_engine_status_message) *status_message;
  __typeof__(nuvio_engine_config_init_sized) *config_init_sized;
  __typeof__(nuvio_engine_torrent_request_init_sized) *torrent_request_init_sized;
  __typeof__(nuvio_engine_event_init_sized) *event_init_sized;
  __typeof__(nuvio_engine_file_init_sized) *file_init_sized;
  __typeof__(nuvio_engine_stream_request_init_sized) *stream_request_init_sized;
  __typeof__(nuvio_engine_stats_init_sized) *stats_init_sized;
  __typeof__(nuvio_engine_create) *create;
  __typeof__(nuvio_engine_destroy) *destroy;
  __typeof__(nuvio_engine_add_torrent) *add_torrent;
  __typeof__(nuvio_engine_poll_event) *poll_event;
  __typeof__(nuvio_engine_get_file_count) *get_file_count;
  __typeof__(nuvio_engine_get_file) *get_file;
  __typeof__(nuvio_engine_prepare_stream) *prepare_stream;
  __typeof__(nuvio_engine_remove_torrent) *remove_torrent;
  __typeof__(nuvio_engine_stop_stream) *stop_stream;
  __typeof__(nuvio_engine_get_stats) *get_stats;
} F;
static int carregado;
static pthread_once_t umaVez = PTHREAD_ONCE_INIT;
static void *abrir(const char *pasta) {
  char p[700];
  if (!pasta || !pasta[0]) return NULL;
  snprintf(p, sizeof p, "%s/libnuvio_engine.so", pasta);
  return dlopen(p, RTLD_NOW | RTLD_LOCAL);
}
static void carregar(void) {
  Dl_info di;
  void *h = NULL;
  char pasta[600];
  // 1) ao lado desta libnuvio.so (o caso normal: <pacote>/lib)
  if (dladdr((void *)carregar, &di) && di.dli_fname) {
    char *b;
    snprintf(pasta, sizeof pasta, "%s", di.dli_fname);
    b = strrchr(pasta, '/');
    if (b) { *b = 0; h = abrir(pasta); }
  }
  // 2) libnuvio.so encenada em data/: <pacote>/res/art/../../lib
  if (!h && getenv("NUVIO_TPK_ARTE")) {
    snprintf(pasta, sizeof pasta, "%s/../../lib", getenv("NUVIO_TPK_ARTE"));
    h = abrir(pasta);
  }
  if (!h) { erroCarga = "libnuvio_engine.so missing from the package"; printf("[p2p-motor] %s\n", erroCarga); return; }
#define PEGA(c) if (!(*(void **)&F.c = dlsym(h, "nuvio_engine_" #c))) { erroCarga = "libnuvio_engine.so lacks " #c; printf("[p2p-motor] %s\n", erroCarga); return; }
  PEGA(api_version) PEGA(version_string) PEGA(protocol_backend_version) PEGA(status_message)
  PEGA(config_init_sized) PEGA(torrent_request_init_sized) PEGA(event_init_sized)
  PEGA(file_init_sized) PEGA(stream_request_init_sized) PEGA(stats_init_sized)
  PEGA(create) PEGA(destroy) PEGA(add_torrent) PEGA(poll_event) PEGA(get_file_count)
  PEGA(get_file) PEGA(prepare_stream) PEGA(remove_torrent) PEGA(stop_stream) PEGA(get_stats)
#undef PEGA
  { uint32_t api = F.api_version();
    if (api != NUVIO_ENGINE_API_VERSION && api != 4U) {
      erroCarga = "libnuvio_engine.so has another API version";
      printf("[p2p-motor] %s (%u)\n", erroCarga, api);
      return;
    } }
  carregado = 1;
  printf("[p2p-motor] libnuvio_engine.so carregada de %s\n", pasta);
}
// Daqui para baixo o mesmo codigo do motor estatico, pelos ponteiros.
#define nuvio_engine_api_version (*F.api_version)
#define nuvio_engine_version_string (*F.version_string)
#define nuvio_engine_protocol_backend_version (*F.protocol_backend_version)
#define nuvio_engine_status_message (*F.status_message)
#define nuvio_engine_config_init_sized (*F.config_init_sized)
#define nuvio_engine_torrent_request_init_sized (*F.torrent_request_init_sized)
#define nuvio_engine_event_init_sized (*F.event_init_sized)
#define nuvio_engine_file_init_sized (*F.file_init_sized)
#define nuvio_engine_stream_request_init_sized (*F.stream_request_init_sized)
#define nuvio_engine_stats_init_sized (*F.stats_init_sized)
#define nuvio_engine_create (*F.create)
#define nuvio_engine_destroy (*F.destroy)
#define nuvio_engine_add_torrent (*F.add_torrent)
#define nuvio_engine_poll_event (*F.poll_event)
#define nuvio_engine_get_file_count (*F.get_file_count)
#define nuvio_engine_get_file (*F.get_file)
#define nuvio_engine_prepare_stream (*F.prepare_stream)
#define nuvio_engine_remove_torrent (*F.remove_torrent)
#define nuvio_engine_stop_stream (*F.stop_stream)
#define nuvio_engine_get_stats (*F.get_stats)
#endif

static const char *versao(void) {
  static char v[64];
  if (!v[0]) snprintf(v, sizeof v, "%s / libtorrent %s", nuvio_engine_version_string(),
                      nuvio_engine_protocol_backend_version());
  return v;
}

static int criar(const P2pmConfig *c, void **m) {
  nuvio_engine_config k;
  nuvio_engine *e = NULL;
  nuvio_engine_status st;
  uint32_t api = nuvio_engine_api_version();
  *m = NULL;
  // Biblioteca de outra versao (a .so do .tpk e separada): aceita 3 (0.1.7) e
  // 4 (0.1.3 legada de auto-update sem reinstalar .tpk).
  if (api != NUVIO_ENGINE_API_VERSION && api != 4U) {
    printf("[p2p-motor] API do motor %u, esperada %u\n", api,
           NUVIO_ENGINE_API_VERSION);
    return -1;
  }
  nuvio_engine_config_init(&k);
  k.data_directory = c->dados;
  k.cache_directory = c->cache;
  k.memory_cache_capacity_bytes = c->ram;
  k.disk_cache_capacity_bytes = c->disco;
  k.upload_mode = NUVIO_ENGINE_UPLOAD_LIMITED;
  k.upload_limit_bytes_per_second = c->upload_bps;
  // O ciclo de vida do motor pertence ao player (vigiarMotorP2p em app.c).
  // Desligar a expiracao por inatividade (padrao 30s) e a quiescencia (60s)
  // evita que a rota /stream/<id> vire 404 enquanto a TV toca do buffer
  // interno, esta em pausa longa ou durante uma reconexao do player.
  k.stream_inactivity_timeout_milliseconds = 0;
  k.warm_torrent_timeout_milliseconds = 0;
  k.torrent_profile = NUVIO_ENGINE_TORRENT_PROFILE_BALANCED;
  if (api == NUVIO_ENGINE_API_VERSION) {
    // 0.1.7 escolhe automaticamente posix + PUNCH_HOLE ou piece-files (unlink)
    // conforme supports_range_release(), respeitando disk_cache_capacity_bytes.
    k.storage_mode = NUVIO_ENGINE_STORAGE_DISK;
    k.memory_storage_capacity_bytes = 0;
  } else {
    // Compatibilidade com libnuvio_engine.so legada (API 4 = 0.1.3 + janela-334):
    // storage_mode ocupa o mesmo slot de reserved_3 (0) e memory_storage_capacity_bytes
    // ocupa o mesmo offset de streaming_window_bytes.
    k.storage_mode = (nuvio_engine_storage_mode)0;
    k.memory_storage_capacity_bytes = c->janela;
  }
  st = nuvio_engine_create(&k, &e);
  if (st != NUVIO_ENGINE_STATUS_OK || !e) {
    printf("[p2p-motor] create: %s\n", nuvio_engine_status_message(st));
    return -1;
  }
  *m = e;
  return 0;
}

static void destruir(void *m) { nuvio_engine_destroy((nuvio_engine *)m); }

static int addMagnet(void *m, const char *magnet, uint64_t *rid) {
  nuvio_engine_torrent_request q;
  nuvio_engine_torrent_request_init(&q);
  q.magnet_uri = magnet;
  q.source_type = NUVIO_ENGINE_TORRENT_SOURCE_MAGNET;
  return nuvio_engine_add_torrent((nuvio_engine *)m, &q, rid) == NUVIO_ENGINE_STATUS_OK ? 0 : -1;
}

static int evPoll(void *m, P2pmEvento *ev) {
  nuvio_engine_event e;
  nuvio_engine_event_init(&e);
  if (nuvio_engine_poll_event((nuvio_engine *)m, &e) != NUVIO_ENGINE_STATUS_OK) return 0;
  memset(ev, 0, sizeof *ev);
  switch (e.type) {
    case NUVIO_ENGINE_EVENT_TORRENT_ADDED:          ev->tipo = P2PM_EV_ADDED; break;
    case NUVIO_ENGINE_EVENT_TORRENT_METADATA_READY: ev->tipo = P2PM_EV_META; break;
    case NUVIO_ENGINE_EVENT_TORRENT_ERROR:          ev->tipo = P2PM_EV_ERRO; break;
    case NUVIO_ENGINE_EVENT_STREAM_PREPARED:        ev->tipo = P2PM_EV_PREPARADO; break;
    case NUVIO_ENGINE_EVENT_TORRENT_REMOVED:        ev->tipo = P2PM_EV_REMOVIDO; break;
    case NUVIO_ENGINE_EVENT_STREAM_STOPPED:         ev->tipo = P2PM_EV_PARADO; break;
    default:                                        ev->tipo = P2PM_EV_OUTRO; break;
  }
  if (e.dropped_events) printf("[p2p-motor] fila do motor perdeu %llu eventos\n",
                               (unsigned long long)e.dropped_events);
  ev->rid = e.request_id;
  snprintf(ev->tid, sizeof ev->tid, "%s", e.torrent_id);
  snprintf(ev->sid, sizeof ev->sid, "%s", e.stream_id);
  snprintf(ev->url, sizeof ev->url, "%s", e.stream_url);
  snprintf(ev->msg, sizeof ev->msg, "%s", e.message);
  return 1;
}

static int qtdArquivos(void *m, const char *tid, size_t *n) {
  *n = 0;
  return nuvio_engine_get_file_count((nuvio_engine *)m, tid, n) == NUVIO_ENGINE_STATUS_OK ? 0 : -1;
}

static int arquivo(void *m, const char *tid, size_t i, char *path, unsigned np, uint64_t *tam) {
  nuvio_engine_file f;
  nuvio_engine_file_init(&f);
  if (nuvio_engine_get_file((nuvio_engine *)m, tid, i, &f) != NUVIO_ENGINE_STATUS_OK) return -1;
  f.path[sizeof f.path - 1] = 0;
  snprintf(path, np, "%s", f.path);
  *tam = f.size;
  return 0;
}

static int preparar(void *m, const char *tid, uint32_t idx, uint64_t *rid) {
  nuvio_engine_stream_request s;
  nuvio_engine_stream_request_init(&s);
  s.torrent_id = tid;
  s.file_index = idx;
  return nuvio_engine_prepare_stream((nuvio_engine *)m, &s, rid) == NUVIO_ENGINE_STATUS_OK ? 0 : -1;
}

static void pararStream(void *m, const char *sid) {
  uint64_t rid;
  nuvio_engine_stop_stream((nuvio_engine *)m, sid, &rid);
}

static void remover(void *m, const char *tid) {
  uint64_t rid;
  nuvio_engine_remove_torrent((nuvio_engine *)m, tid, &rid);
}

static int stats(void *m, P2pmStats *s) {
  nuvio_engine_stats st;
  nuvio_engine_stats_init(&st);
  if (nuvio_engine_get_stats((nuvio_engine *)m, &st) != NUVIO_ENGINE_STATUS_OK) return -1;
  s->ram_usada = st.memory_cache_used_bytes;
  s->disco_motor = st.disk_cache_used_bytes;
  s->baixando_bps = st.download_rate_bytes_per_second;
  s->baixado = st.total_payload_download_bytes;
  s->pares = st.connected_peers;
  s->janela_apagado = st.disk_cache_reclaimed_bytes;
  s->janela_rebaixadas = st.disk_cache_evictions;
  s->janela_sem_suporte = 0;
  return 0;
}

static const P2pmOps REAIS = {
  versao, criar, destruir, addMagnet, evPoll, qtdArquivos, arquivo, preparar,
  pararStream, remover, stats
};
const P2pmOps *p2pmotor_ops_reais(void) {
#ifdef NV_P2P_MOTOR_DLOPEN
  pthread_once(&umaVez, carregar);
  if (!carregado) return NULL;
#endif
  return &REAIS;
}
#endif

// Ver proxydoh.h.
#include "proxydoh.h"
#include "rede.h"
#include "mediaurl.h"
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__EMSCRIPTEN__) || defined(NV_ANDROID) || defined(_WIN32)
int  proxydoh_disponivel(void) { return 0; }
int  proxydoh_e_url(const char *url) { (void)url; return 0; }
int  proxydoh_url_origem(const char *fonte, const char *origem, const char *cabecalhos,
                         char *saida, size_t n) {
  (void)fonte; (void)origem; (void)cabecalhos; (void)saida; (void)n;
  return 0;
}
int  proxydoh_url(const char *fonte, const char *cabecalhos, char *saida, size_t n) {
  return proxydoh_url_origem(fonte, NULL, cabecalhos, saida, n);
}
void proxydoh_parar(void) {}
#else

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

#define PD_CAB_MAX      4096
#define PD_STALL_MS     20000L
#define PD_PROBE_BYTES  64
#define PD_HLS_MAX_URLS 4096
#define PD_HLS_MAX_PLAYLIST (2u * 1024u * 1024u)

typedef struct {
  uint32_t id;
  int ehPlaylist;
  char ext[12];
  char *url;
} DohHlsEnt;

typedef struct {
  char token[24];
  char orig[NV_MEDIA_URL_MAX];
  char cab[2048];
  char ext[12];
  char mime[48];
  int ehHls;
  pthread_mutex_t m;
  char up[NV_MEDIA_URL_MAX];
  int upSemCab;
  int sondado;
  int64_t total;
  unsigned char probe[PD_PROBE_BYTES];
  int probeN;
  DohHlsEnt *hlsUrls;
  uint32_t hlsSeq;
  volatile int cancelar;
  atomic_int refs;
  atomic_uint pedidos;
} DohSess;

static pthread_mutex_t srvTrava = PTHREAD_MUTEX_INITIALIZER;
static int srvSock = -1;
static int srvPorta = 0;
static DohSess *sessAtual = NULL;

static uint64_t agoraMs(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}

static void sessSoltar(DohSess *s) {
  if (!s) return;
  if (atomic_fetch_sub(&s->refs, 1) == 1) {
    if (s->hlsUrls) {
      for (int i = 0; i < PD_HLS_MAX_URLS; i++) free(s->hlsUrls[i].url);
      free(s->hlsUrls);
    }
    pthread_mutex_destroy(&s->m);
    free(s);
  }
}

static DohSess *sessPegarAtual(void) {
  DohSess *s;
  pthread_mutex_lock(&srvTrava);
  s = sessAtual;
  if (s) atomic_fetch_add(&s->refs, 1);
  pthread_mutex_unlock(&srvTrava);
  return s;
}

static int ipv4Privado(uint32_t ipHostOrder) {
  unsigned a = (ipHostOrder >> 24) & 0xFFu;
  unsigned b = (ipHostOrder >> 16) & 0xFFu;
  if (a == 0 || a == 10 || a == 127) return 1;
  if (a == 100 && (b >= 64 && b <= 127)) return 1;
  if (a == 169 && b == 254) return 1;
  if (a == 172 && (b >= 16 && b <= 31)) return 1;
  if (a == 192 && b == 168) return 1;
  return 0;
}

static int ehIpPrivado(const char *h) {
  struct in_addr a4;
  struct in6_addr a6;
  char limpo[128];
  size_t len;
  if (!h || !*h) return 1;
  len = strlen(h);
  if (h[0] == '[' && len > 2 && h[len - 1] == ']') {
    if (len - 2 >= sizeof limpo) return 0;
    memcpy(limpo, h + 1, len - 2);
    limpo[len - 2] = 0;
    h = limpo;
  }
  if (inet_pton(AF_INET, h, &a4) == 1) {
    return ipv4Privado(ntohl(a4.s_addr));
  }
  if (inet_pton(AF_INET6, h, &a6) == 1) {
    const unsigned char *b = a6.s6_addr;
    int tudoZero = 1;
    for (int i = 0; i < 15; i++) if (b[i]) { tudoZero = 0; break; }
    if (tudoZero && (b[15] == 0 || b[15] == 1)) return 1; // :: ou ::1
    if ((b[0] & 0xFEu) == 0xFCu) return 1;                // fc00::/7 (ULA)
    if (b[0] == 0xFEu && (b[1] & 0xC0u) == 0x80u) return 1; // fe80::/10 (link-local)
    // ::ffff:a.b.c.d (IPv4 mapeado em IPv6)
    if (b[0]==0 && b[1]==0 && b[2]==0 && b[3]==0 && b[4]==0 && b[5]==0 &&
        b[6]==0 && b[7]==0 && b[8]==0 && b[9]==0 && b[10]==0xFFu && b[11]==0xFFu) {
      uint32_t v4 = ((uint32_t)b[12] << 24) | ((uint32_t)b[13] << 16) |
                    ((uint32_t)b[14] << 8) | (uint32_t)b[15];
      return ipv4Privado(v4);
    }
    return 0;
  }
  return 0;
}

static int hostLocal(const char *url) {
  const char *p, *fim, *colon;
  char host[128];
  size_t n;
  if (!url) return 1;
  p = strstr(url, "://");
  if (!p) return 1;
  p += 3;
  fim = p + strcspn(p, "/?#");
  {
    const char *at = NULL, *q;
    for (q = p; q < fim; q++) if (*q == '@') at = q;
    if (at) p = at + 1;
  }
  if (p >= fim) return 1;
  if (*p == '[') {
    const char *fech = memchr(p, ']', (size_t)(fim - p));
    n = fech ? (size_t)(fech - p + 1) : (size_t)(fim - p);
  } else {
    colon = memchr(p, ':', (size_t)(fim - p));
    n = colon ? (size_t)(colon - p) : (size_t)(fim - p);
  }
  if (!n || n >= sizeof host) return 1;
  memcpy(host, p, n);
  host[n] = 0;
  for (size_t i = 0; i < n; i++) host[i] = (char)tolower((unsigned char)host[i]);
  if (!strcmp(host, "localhost") || !strcmp(host, "127.0.0.1") || !strcmp(host, "::1")) return 1;
  if (n > 6 && !strcmp(host + n - 6, ".local")) return 1;
  if (ehIpPrivado(host)) return 1;
  return 0;
}

static void detectarExtMime(const char *url, char *extOut, size_t extCap, char *mimeOut, size_t mimeCap) {
  const char *p, *fim, *dot = NULL;
  char ext[12] = "";
  p = strstr(url, "://");
  p = p ? p + 3 : url;
  p += strcspn(p, "/?#");
  fim = p + strcspn(p, "?#");
  for (const char *q = fim; q > p; q--) {
    if (q[-1] == '/') break;
    if (q[-1] == '.') { dot = q; break; }
  }
  if (dot && dot < fim) {
    size_t len = (size_t)(fim - dot);
    if (len >= 2 && len < sizeof ext) {
      for (size_t i = 0; i < len; i++) ext[i] = (char)tolower((unsigned char)dot[i]);
      ext[len] = 0;
    }
  }
  if (!strcmp(ext, "m3u8") || !strcmp(ext, "m3u")) {
    snprintf(extOut, extCap, "m3u8"); snprintf(mimeOut, mimeCap, "application/vnd.apple.mpegurl");
  } else if (!strcmp(ext, "mkv")) {
    snprintf(extOut, extCap, "mkv"); snprintf(mimeOut, mimeCap, "video/x-matroska");
  } else if (!strcmp(ext, "mp4") || !strcmp(ext, "m4v") || !strcmp(ext, "mov")) {
    snprintf(extOut, extCap, "mp4"); snprintf(mimeOut, mimeCap, "video/mp4");
  } else if (!strcmp(ext, "ts") || !strcmp(ext, "m2ts")) {
    snprintf(extOut, extCap, "ts"); snprintf(mimeOut, mimeCap, "video/mp2t");
  } else if (!strcmp(ext, "m4s") || !strcmp(ext, "m4a")) {
    snprintf(extOut, extCap, "%s", ext); snprintf(mimeOut, mimeCap, "video/iso.segment");
  } else if (!strcmp(ext, "aac")) {
    snprintf(extOut, extCap, "aac"); snprintf(mimeOut, mimeCap, "audio/aac");
  } else if (!strcmp(ext, "vtt")) {
    snprintf(extOut, extCap, "vtt"); snprintf(mimeOut, mimeCap, "text/vtt");
  } else if (!strcmp(ext, "key")) {
    snprintf(extOut, extCap, "key"); snprintf(mimeOut, mimeCap, "application/octet-stream");
  } else if (!strcmp(ext, "webm")) {
    snprintf(extOut, extCap, "webm"); snprintf(mimeOut, mimeCap, "video/webm");
  } else if (!strcmp(ext, "avi")) {
    snprintf(extOut, extCap, "avi"); snprintf(mimeOut, mimeCap, "video/x-msvideo");
  } else {
    snprintf(extOut, extCap, "mp4"); snprintf(mimeOut, mimeCap, "video/mp4");
  }
}

static int ehHlsUrl(const char *url) {
  const char *p, *fim, *q;
  if (!url) return 0;
  p = strstr(url, "://");
  p = p ? p + 3 : url;
  fim = p + strcspn(p, "?#");
  if (fim - p >= 5 && !strncasecmp(fim - 5, ".m3u8", 5)) return 1;
  if (fim - p >= 4 && !strncasecmp(fim - 4, ".m3u", 4)) return 1;
  q = strchr(fim, '?');
  if (q) {
    if (strstr(q, "output=m3u8") || strstr(q, "type=m3u8") || strstr(q, "format=m3u8") ||
        strstr(q, "output=M3U8") || strstr(q, "type=M3U8")) return 1;
  }
  return 0;
}

static int ehDashUrl(const char *url) {
  const char *p, *fim;
  if (!url) return 0;
  p = strstr(url, "://");
  p = p ? p + 3 : url;
  fim = p + strcspn(p, "?#");
  if (fim - p >= 4 && !strncasecmp(fim - 4, ".mpd", 4)) return 1;
  return 0;
}

static int enviarTudo(int sock, const void *buf, size_t n, volatile int *cancelar) {
  const char *p = (const char *)buf;
  size_t foi = 0;
  while (foi < n) {
    if (cancelar && __atomic_load_n(cancelar, __ATOMIC_RELAXED)) return 0;
    ssize_t r = send(sock, p + foi, n - foi, MSG_NOSIGNAL);
    if (r > 0) { foi += (size_t)r; continue; }
    if (r < 0 && errno == EINTR) continue;
    if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
      struct pollfd pf = { sock, POLLOUT, 0 };
      if (poll(&pf, 1, 500) <= 0) return 0;
      continue;
    }
    return 0;
  }
  return 1;
}

static void responderErro(int sock, int cod, const char *msg, int64_t total) {
  char c[256];
  if (cod == 416) {
    snprintf(c, sizeof c,
             "HTTP/1.1 416 %s\r\nContent-Range: bytes */%lld\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
             msg, (long long)total);
  } else {
    snprintf(c, sizeof c,
             "HTTP/1.1 %d %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
             cod, msg);
  }
  (void)!send(sock, c, strlen(c), MSG_NOSIGNAL);
}

static void extrairHeader(const char *req, const char *nome, char *dst, size_t cap) {
  size_t k = strlen(nome);
  dst[0] = 0;
  for (const char *p = req; *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : p + strlen(p)) {
    if (!strncasecmp(p, nome, k) && p[k] == ':') {
      const char *v = p + k + 1, *f;
      while (*v == ' ' || *v == '\t') v++;
      f = v + strcspn(v, "\r\n");
      snprintf(dst, cap, "%.*s", (int)(f - v), v);
      return;
    }
  }
}

static int sondarSessao(DohSess *s) {
  char alvo[NV_MEDIA_URL_MAX], orig[NV_MEDIA_URL_MAX], cab[2048], fin[8192];
  long sz = 0;
  int64_t tot = -1;
  int st = 0, cross = 0, tentouOrig = 0;
  char *dados;

  pthread_mutex_lock(&s->m);
  if (s->sondado) {
    int ok = (s->total > 0 || s->probeN > 0);
    pthread_mutex_unlock(&s->m);
    return ok;
  }
  snprintf(alvo, sizeof alvo, "%s", s->up);
  snprintf(orig, sizeof orig, "%s", s->orig);
  snprintf(cab, sizeof cab, "%s", s->cab);
  pthread_mutex_unlock(&s->m);

  rede_doh_forcar_url(alvo);
  fin[0] = 0;
  dados = rede_baixar_trecho64_final(alvo, cab, 0, PD_PROBE_BYTES - 1, &sz, &tot, &st,
                                     &s->cancelar, fin, &cross);
  // Se o link de CDN em cache expirou/recusou na abertura e temos a URL original
  // do add-on, renova imediatamente via origem com DoH.
  if (!dados && st != 200 && st != 206 && orig[0] && strcmp(orig, alvo) && !s->cancelar) {
    tentouOrig = 1;
    sz = 0; tot = -1; st = 0; cross = 0; fin[0] = 0;
    rede_doh_forcar_url(orig);
    dados = rede_baixar_trecho64_final(orig, cab, 0, PD_PROBE_BYTES - 1, &sz, &tot, &st,
                                       &s->cancelar, fin, &cross);
    if (dados || st == 200 || st == 206) {
      printf("[proxydoh] link em cache recusou na abertura; renovado pela URL original (HTTP %d)\n", st);
      fflush(stdout);
    }
  }
  if (!dados && st != 200 && st != 206) {
    return 0;
  }

  pthread_mutex_lock(&s->m);
  if (!s->sondado) {
    const char *baseUsada = tentouOrig ? orig : alvo;
    if (fin[0] && strlen(fin) < sizeof s->up) {
      snprintf(s->up, sizeof s->up, "%s", fin);
      s->upSemCab = cross ? 1 : 0;
    } else {
      snprintf(s->up, sizeof s->up, "%s", baseUsada);
      s->upSemCab = 0;
    }
    s->total = tot > 0 ? tot : -1;
    if (dados && sz > 0) {
      int n = sz > PD_PROBE_BYTES ? PD_PROBE_BYTES : (int)sz;
      memcpy(s->probe, dados, (size_t)n);
      s->probeN = n;
    }
    s->sondado = 1;
  }
  pthread_mutex_unlock(&s->m);
  free(dados);
  return 1;
}

static int renovarDestino(DohSess *s) {
  char orig[NV_MEDIA_URL_MAX], cab[2048], fin[8192];
  long sz = 0;
  int64_t tot = -1;
  int st = 0, cross = 0;
  char *dados;

  pthread_mutex_lock(&s->m);
  snprintf(orig, sizeof orig, "%s", s->orig);
  snprintf(cab, sizeof cab, "%s", s->cab);
  pthread_mutex_unlock(&s->m);

  rede_doh_forcar_url(orig);
  fin[0] = 0;
  dados = rede_baixar_trecho64_final(orig, cab, 0, 15, &sz, &tot, &st,
                                     &s->cancelar, fin, &cross);
  free(dados);
  if (!fin[0] || (st != 200 && st != 206)) return 0;

  pthread_mutex_lock(&s->m);
  if (strlen(fin) < sizeof s->up) {
    snprintf(s->up, sizeof s->up, "%s", fin);
    s->upSemCab = cross ? 1 : 0;
  }
  if (tot > 0) s->total = tot;
  pthread_mutex_unlock(&s->m);
  return 1;
}

typedef struct {
  int sock;
  DohSess *s;
  int parcial;
  int cabFeito;
  int falhouEnvio;
  int64_t ini;
  int64_t fim;
  int64_t prox;
  unsigned nr;
} DohEnvio;

static int enviarCabecalhos(DohEnvio *e) {
  char h[512];
  if (e->cabFeito) return 1;
  e->cabFeito = 1;
  if (e->s->total > 0) {
    int64_t len = e->fim - e->ini + 1;
    if (e->parcial) {
      snprintf(h, sizeof h,
               "HTTP/1.1 206 Partial Content\r\n"
               "Content-Type: %s\r\n"
               "Accept-Ranges: bytes\r\n"
               "Content-Range: bytes %lld-%lld/%lld\r\n"
               "Content-Length: %lld\r\n"
               "Connection: close\r\n\r\n",
               e->s->mime, (long long)e->ini, (long long)e->fim,
               (long long)e->s->total, (long long)len);
    } else {
      snprintf(h, sizeof h,
               "HTTP/1.1 200 OK\r\n"
               "Content-Type: %s\r\n"
               "Accept-Ranges: bytes\r\n"
               "Content-Length: %lld\r\n"
               "Connection: close\r\n\r\n",
               e->s->mime, (long long)len);
    }
  } else {
    snprintf(h, sizeof h,
             "HTTP/1.1 200 OK\r\n"
             "Content-Type: %s\r\n"
             "Connection: close\r\n\r\n",
             e->s->mime);
  }
  if (!enviarTudo(e->sock, h, strlen(h), &e->s->cancelar)) {
    e->falhouEnvio = 1;
    return 0;
  }
  return 1;
}

static int dohSink(void *opaque, const char *data, size_t n) {
  DohEnvio *e = (DohEnvio *)opaque;
  size_t enviar = n;
  if (!n) return 1;
  if (e->s->cancelar || e->falhouEnvio) return 0;
  if (!e->cabFeito && !enviarCabecalhos(e)) return 0;
  if (e->s->total > 0) {
    if (e->prox > e->fim) return 0;
    int64_t resta = e->fim - e->prox + 1;
    if ((int64_t)enviar > resta) enviar = (size_t)resta;
  }
  if (!enviarTudo(e->sock, data, enviar, &e->s->cancelar)) {
    e->falhouEnvio = 1;
    return 0;
  }
  e->prox += (int64_t)enviar;
  if (e->s->total > 0 && e->prox > e->fim) return 0;
  return 1;
}

static void dormirMs(DohSess *s, int ms) {
  for (int i = 0; i < ms && !s->cancelar; i += 25) {
    usleep(25000);
  }
}

// --- Suporte HLS (.m3u8) com reescrita de playlists e segmentos via DoH ------

typedef struct {
  char *p;
  size_t n;
  size_t cap;
  int estourou;
} HlsBuf;

static int hlsBufAdicionar(HlsBuf *b, const char *dados, size_t n) {
  if (!n) return 1;
  if (b->n + n + 1 > PD_HLS_MAX_PLAYLIST) { b->estourou = 1; return 0; }
  if (b->n + n + 1 > b->cap) {
    size_t nova = b->cap ? b->cap * 2 : 8192;
    while (nova < b->n + n + 1) nova *= 2;
    if (nova > PD_HLS_MAX_PLAYLIST) nova = PD_HLS_MAX_PLAYLIST;
    char *q = (char *)realloc(b->p, nova);
    if (!q) { b->estourou = 1; return 0; }
    b->p = q;
    b->cap = nova;
  }
  memcpy(b->p + b->n, dados, n);
  b->n += n;
  b->p[b->n] = 0;
  return 1;
}

static int hlsBufSink(void *opaque, const char *data, size_t n) {
  return hlsBufAdicionar((HlsBuf *)opaque, data, n);
}

static int hlsResolverUrl(const char *base, const char *rel, char *dst, size_t cap) {
  if (!rel || !*rel || !dst || cap < 16) return 0;
  if (!strncmp(rel, "http://", 7) || !strncmp(rel, "https://", 8)) {
    if (strlen(rel) >= cap) return 0;
    snprintf(dst, cap, "%s", rel);
    return 1;
  }
  if (!base || !*base) return 0;
  if (rel[0] == '/' && rel[1] == '/') {
    const char *sch = strstr(base, "://");
    if (!sch) return 0;
    int n = snprintf(dst, cap, "%.*s:%s", (int)(sch - base), base, rel);
    return n > 0 && (size_t)n < cap;
  }
  if (rel[0] == '/') {
    const char *h = strstr(base, "://");
    const char *b = h ? strchr(h + 3, '/') : NULL;
    int n = snprintf(dst, cap, "%.*s%s", b ? (int)(b - base) : (int)strlen(base), base, rel);
    return n > 0 && (size_t)n < cap;
  }
  {
    const char *h = strstr(base, "://");
    size_t semQuery = strcspn(base, "?#");
    size_t minPos = h ? (size_t)((h + 3) - base) : 0;
    size_t barra = 0;
    for (size_t i = minPos; i < semQuery; i++) if (base[i] == '/') barra = i;
    int n;
    if (barra > minPos) n = snprintf(dst, cap, "%.*s/%s", (int)barra, base, rel);
    else n = snprintf(dst, cap, "%.*s/%s", (int)semQuery, base, rel);
    return n > 0 && (size_t)n < cap;
  }
}

static void hlsDetectarExt(const char *url, int ehPlaylist, char *extOut, size_t cap) {
  char mime[48];
  if (ehPlaylist || ehHlsUrl(url)) {
    snprintf(extOut, cap, "m3u8");
    return;
  }
  detectarExtMime(url, extOut, cap, mime, sizeof mime);
  // Se nao tinha extensao explicita num segmento HLS, usa .ts como padrao seguro.
  if (!strcmp(extOut, "mp4")) {
    const char *p = strstr(url, "://");
    p = p ? p + 3 : url;
    const char *fim = p + strcspn(p, "?#");
    int temMp4 = (fim - p >= 4 && (!strncasecmp(fim - 4, ".mp4", 4) ||
                                   !strncasecmp(fim - 4, ".m4v", 4) ||
                                   !strncasecmp(fim - 4, ".mov", 4)));
    if (!temMp4) snprintf(extOut, cap, "ts");
  }
}

static uint32_t hlsRegistrarUrl(DohSess *s, const char *urlAbs, int ehPlaylist,
                                char *extOut, size_t extCap) {
  uint32_t id = 0;
  char ext[12];
  hlsDetectarExt(urlAbs, ehPlaylist, ext, sizeof ext);
  if (extOut && extCap) snprintf(extOut, extCap, "%s", ext);

  pthread_mutex_lock(&s->m);
  if (!s->hlsUrls) {
    s->hlsUrls = (DohHlsEnt *)calloc(PD_HLS_MAX_URLS, sizeof(DohHlsEnt));
    if (!s->hlsUrls) { pthread_mutex_unlock(&s->m); return 0; }
  }
  // Reaproveita entrada recente identica (evita churn em playlists live atualizadas a cada 2s).
  uint32_t ult = s->hlsSeq;
  uint32_t checar = ult < 256 ? ult : 256;
  for (uint32_t k = 0; k < checar; k++) {
    uint32_t candId = ult - k;
    DohHlsEnt *ent = &s->hlsUrls[candId % PD_HLS_MAX_URLS];
    if (ent->id == candId && ent->url && !strcmp(ent->url, urlAbs)) {
      if (ehPlaylist) ent->ehPlaylist = 1;
      if (extOut && extCap) snprintf(extOut, extCap, "%s", ent->ext);
      pthread_mutex_unlock(&s->m);
      return candId;
    }
  }
  id = ++s->hlsSeq;
  if (id == 0) id = ++s->hlsSeq;
  DohHlsEnt *slot = &s->hlsUrls[id % PD_HLS_MAX_URLS];
  free(slot->url);
  slot->url = strdup(urlAbs);
  if (!slot->url) {
    slot->id = 0;
    pthread_mutex_unlock(&s->m);
    return 0;
  }
  slot->id = id;
  slot->ehPlaylist = ehPlaylist || ehHlsUrl(urlAbs);
  snprintf(slot->ext, sizeof slot->ext, "%s", ext);
  pthread_mutex_unlock(&s->m);
  return id;
}

static int hlsObterUrl(DohSess *s, uint32_t id, char *dst, size_t cap,
                       int *ehPlaylistOut, char *extOut, size_t extCap) {
  int ok = 0;
  if (!id) return 0;
  pthread_mutex_lock(&s->m);
  if (s->hlsUrls) {
    DohHlsEnt *slot = &s->hlsUrls[id % PD_HLS_MAX_URLS];
    if (slot->id == id && slot->url && strlen(slot->url) < cap) {
      snprintf(dst, cap, "%s", slot->url);
      if (ehPlaylistOut) *ehPlaylistOut = slot->ehPlaylist;
      if (extOut && extCap) snprintf(extOut, extCap, "%s", slot->ext);
      ok = 1;
    }
  }
  pthread_mutex_unlock(&s->m);
  return ok;
}

static int hlsBaixarPlaylist(DohSess *s, const char *url, const char *cab,
                             char **textoOut, size_t *lenOut,
                             char *finalOut, size_t finalCap, int *httpOut) {
  HlsBuf buf = {0};
  char fin[8192];
  int64_t tot = -1, got = 0;
  int st = 0, cross = 0, rc;
  *textoOut = NULL;
  *lenOut = 0;
  if (finalOut && finalCap) finalOut[0] = 0;
  if (httpOut) *httpOut = 0;

  fin[0] = 0;
  rede_doh_forcar_url(url);
  rc = rede_fluxo64(url, cab ? cab : "", 0, hlsBufSink, &buf,
                    &tot, &st, &s->cancelar, fin, &cross, 15000L, &got);
  if (httpOut) *httpOut = st;
  if (rc == 0 && !buf.estourou && buf.p && buf.n > 0) {
    if (finalOut && finalCap)
      snprintf(finalOut, finalCap, "%s", fin[0] ? fin : url);
    *textoOut = buf.p;
    *lenOut = buf.n;
    return 1;
  }
  free(buf.p);
  buf.p = NULL; buf.n = 0; buf.cap = 0;

  // Fallback para servidores HLS que rejeitam Range: bytes=0- em playlists dinamicas.
  if (!s->cancelar && (st == 400 || st == 416 || st == 0)) {
    const char *v[16];
    char copia[2048];
    int nv = 0, st2 = 0;
    if (cab && *cab) {
      char *l, *ctx = NULL;
      snprintf(copia, sizeof copia, "%s", cab);
      for (l = strtok_r(copia, "\n", &ctx); l && nv < 15; l = strtok_r(NULL, "\n", &ctx))
        if (*l) v[nv++] = l;
    }
    v[nv] = NULL;
    rede_doh_forcar_url(url);
    char *b = rede_baixar_st(url, 12, nv ? v : NULL, &st2);
    if (httpOut && st2) *httpOut = st2;
    if (b && st2 >= 200 && st2 < 300) {
      size_t blen = strlen(b);
      if (blen > 0 && blen < PD_HLS_MAX_PLAYLIST) {
        if (finalOut && finalCap) snprintf(finalOut, finalCap, "%s", url);
        *textoOut = b;
        *lenOut = blen;
        return 1;
      }
    }
    free(b);
  }
  return 0;
}

static int hlsReescrever(DohSess *s, const char *texto, size_t len, const char *baseUrl,
                         char **outBuf, size_t *outLen) {
  HlsBuf out = {0};
  const char *p = texto, *fimTexto = texto + len;
  int proxEhPlaylist = 0;
  *outBuf = NULL;
  *outLen = 0;

  while (p < fimTexto) {
    const char *nl = (const char *)memchr(p, '\n', (size_t)(fimTexto - p));
    const char *linhaFim = nl ? nl : fimTexto;
    const char *semCr = linhaFim;
    if (semCr > p && semCr[-1] == '\r') semCr--;
    size_t lLen = (size_t)(semCr - p);

    if (lLen == 0) {
      if (!hlsBufAdicionar(&out, "\n", 1)) goto erro;
      p = nl ? nl + 1 : fimTexto;
      continue;
    }

    if (p[0] == '#') {
      if (lLen >= 17 && !strncasecmp(p, "#EXT-X-STREAM-INF", 17)) proxEhPlaylist = 1;
      // Reescreve atributos URI="..." (EXT-X-MEDIA, EXT-X-KEY, EXT-X-MAP, EXT-X-I-FRAME-STREAM-INF).
      const char *cur = p;
      int tagPlaylist = (lLen >= 12 && !strncasecmp(p, "#EXT-X-MEDIA", 12)) ||
                        (lLen >= 25 && !strncasecmp(p, "#EXT-X-I-FRAME-STREAM-INF", 25));
      while (cur < semCr) {
        const char *uAttr = NULL;
        for (const char *q = cur; q + 5 <= semCr; q++) {
          if (!strncasecmp(q, "URI=\"", 5) &&
              (q == p || q[-1] == ',' || q[-1] == ':' || q[-1] == ' ')) {
            uAttr = q;
            break;
          }
        }
        if (!uAttr) {
          if (!hlsBufAdicionar(&out, cur, (size_t)(semCr - cur))) goto erro;
          break;
        }
        const char *valIni = uAttr + 5;
        const char *valFim = (const char *)memchr(valIni, '"', (size_t)(semCr - valIni));
        if (!valFim || valFim == valIni) {
          if (!hlsBufAdicionar(&out, cur, (size_t)(semCr - cur))) goto erro;
          break;
        }
        if (!hlsBufAdicionar(&out, cur, (size_t)(valIni - cur))) goto erro;
        char rel[NV_MEDIA_URL_MAX], absUrl[NV_MEDIA_URL_MAX], localUrl[256], ext[12];
        size_t vLen = (size_t)(valFim - valIni);
        if (vLen < sizeof rel) {
          memcpy(rel, valIni, vLen);
          rel[vLen] = 0;
          if (hlsResolverUrl(baseUrl, rel, absUrl, sizeof absUrl)) {
            uint32_t id = hlsRegistrarUrl(s, absUrl, tagPlaylist, ext, sizeof ext);
            if (id) {
              int n = snprintf(localUrl, sizeof localUrl, "http://127.0.0.1:%d/doh/%s/h/%u.%s",
                               srvPorta, s->token, id, ext);
              if (n > 0 && (size_t)n < sizeof localUrl) {
                if (!hlsBufAdicionar(&out, localUrl, (size_t)n)) goto erro;
                cur = valFim;
                continue;
              }
            }
          }
        }
        if (!hlsBufAdicionar(&out, valIni, vLen)) goto erro;
        cur = valFim;
      }
      if (!hlsBufAdicionar(&out, "\n", 1)) goto erro;
    } else {
      // Linha de URI (sub-playlist ou segmento).
      const char *a = p, *z = semCr;
      while (a < z && (*a == ' ' || *a == '\t')) a++;
      while (z > a && (z[-1] == ' ' || z[-1] == '\t')) z--;
      size_t uLen = (size_t)(z - a);
      char rel[NV_MEDIA_URL_MAX], absUrl[NV_MEDIA_URL_MAX], localUrl[256], ext[12];
      int reescrito = 0;
      if (uLen > 0 && uLen < sizeof rel) {
        memcpy(rel, a, uLen);
        rel[uLen] = 0;
        if (hlsResolverUrl(baseUrl, rel, absUrl, sizeof absUrl)) {
          uint32_t id = hlsRegistrarUrl(s, absUrl, proxEhPlaylist, ext, sizeof ext);
          if (id) {
            int n = snprintf(localUrl, sizeof localUrl, "http://127.0.0.1:%d/doh/%s/h/%u.%s",
                             srvPorta, s->token, id, ext);
            if (n > 0 && (size_t)n < sizeof localUrl) {
              if (!hlsBufAdicionar(&out, localUrl, (size_t)n)) goto erro;
              if (!hlsBufAdicionar(&out, "\n", 1)) goto erro;
              reescrito = 1;
            }
          }
        }
      }
      proxEhPlaylist = 0;
      if (!reescrito) {
        if (!hlsBufAdicionar(&out, p, lLen)) goto erro;
        if (!hlsBufAdicionar(&out, "\n", 1)) goto erro;
      }
    }
    p = nl ? nl + 1 : fimTexto;
  }

  if (!out.p) {
    out.p = strdup("");
    if (!out.p) return 0;
  }
  *outBuf = out.p;
  *outLen = out.n;
  return 1;
erro:
  free(out.p);
  return 0;
}

typedef struct {
  int sock;
  DohSess *s;
  const char *mime;
  int parcial;
  int cabFeito;
  int falhouEnvio;
  int64_t ini;
  int64_t fim;
  int64_t prox;
} HlsSegEnvio;

static int hlsSegSink(void *opaque, const char *data, size_t n) {
  HlsSegEnvio *e = (HlsSegEnvio *)opaque;
  size_t enviar = n;
  if (!n) return 1;
  if (e->s->cancelar || e->falhouEnvio) return 0;
  if (!e->cabFeito) {
    char c[512];
    int len;
    if (e->parcial && e->fim >= e->ini) {
      len = snprintf(c, sizeof c,
                     "HTTP/1.1 206 Partial Content\r\n"
                     "Content-Type: %s\r\n"
                     "Accept-Ranges: bytes\r\n"
                     "Content-Range: bytes %lld-%lld/*\r\n"
                     "Content-Length: %lld\r\n"
                     "Cache-Control: no-store\r\n"
                     "Connection: close\r\n\r\n",
                     e->mime, (long long)e->ini, (long long)e->fim,
                     (long long)(e->fim - e->ini + 1));
    } else {
      len = snprintf(c, sizeof c,
                     "HTTP/1.1 200 OK\r\n"
                     "Content-Type: %s\r\n"
                     "Accept-Ranges: bytes\r\n"
                     "Cache-Control: no-store\r\n"
                     "Connection: close\r\n\r\n",
                     e->mime);
    }
    if (len <= 0 || !enviarTudo(e->sock, c, (size_t)len, &e->s->cancelar)) {
      e->falhouEnvio = 1;
      return 0;
    }
    e->cabFeito = 1;
  }
  if (e->parcial && e->fim >= e->ini) {
    if (e->prox > e->fim) return 0;
    int64_t resta = e->fim - e->prox + 1;
    if ((int64_t)enviar > resta) enviar = (size_t)resta;
  }
  if (!enviarTudo(e->sock, data, enviar, &e->s->cancelar)) {
    e->falhouEnvio = 1;
    return 0;
  }
  e->prox += (int64_t)enviar;
  if (e->parcial && e->fim >= e->ini && e->prox > e->fim) return 0;
  return 1;
}

static void responderPlaylistHls(int sock, DohSess *s, const char *url, const char *fallbackOrig,
                                 const char *cab, int head) {
  char *bruto = NULL, *reescrito = NULL;
  size_t brutoLen = 0, reLen = 0;
  char fin[8192];
  int st = 0;
  if (!hlsBaixarPlaylist(s, url, cab, &bruto, &brutoLen, fin, sizeof fin, &st)) {
    if (fallbackOrig && *fallbackOrig && strcmp(fallbackOrig, url) && !s->cancelar) {
      if (!hlsBaixarPlaylist(s, fallbackOrig, cab, &bruto, &brutoLen, fin, sizeof fin, &st)) {
        responderErro(sock, (st >= 400 && st < 600) ? st : 502, "Bad Gateway", 0);
        return;
      }
      pthread_mutex_lock(&s->m);
      if (fin[0] && strlen(fin) < sizeof s->up) snprintf(s->up, sizeof s->up, "%s", fin);
      pthread_mutex_unlock(&s->m);
    } else {
      responderErro(sock, (st >= 400 && st < 600) ? st : 502, "Bad Gateway", 0);
      return;
    }
  }
  rede_estacionar_handle_fio(url, fin[0] ? fin : NULL);
  if (!hlsReescrever(s, bruto, brutoLen, fin[0] ? fin : url, &reescrito, &reLen)) {
    free(bruto);
    responderErro(sock, 502, "Bad Gateway", 0);
    return;
  }
  free(bruto);
  {
    char hdr[384];
    int hlen = snprintf(hdr, sizeof hdr,
                        "HTTP/1.1 200 OK\r\n"
                        "Content-Type: application/vnd.apple.mpegurl\r\n"
                        "Content-Length: %zu\r\n"
                        "Cache-Control: no-store\r\n"
                        "Connection: close\r\n\r\n",
                        reLen);
    if (hlen > 0 && enviarTudo(sock, hdr, (size_t)hlen, &s->cancelar) && !head && reLen > 0) {
      enviarTudo(sock, reescrito, reLen, &s->cancelar);
    }
  }
  free(reescrito);
}

static void atenderHls(int sock, DohSess *s, const char *subPath, const char *range, int head) {
  char cab[2048];
  pthread_mutex_lock(&s->m);
  snprintf(cab, sizeof cab, "%s", s->cab);
  pthread_mutex_unlock(&s->m);

  // Rota principal: /doh/<token>/video.m3u8
  if (!strncmp(subPath, "video.", 6)) {
    char up[NV_MEDIA_URL_MAX], orig[NV_MEDIA_URL_MAX];
    pthread_mutex_lock(&s->m);
    snprintf(up, sizeof up, "%s", s->up[0] ? s->up : s->orig);
    snprintf(orig, sizeof orig, "%s", s->orig);
    pthread_mutex_unlock(&s->m);
    responderPlaylistHls(sock, s, up, orig, cab, head);
    return;
  }

  // Sub-rota: /doh/<token>/h/<id>.<ext>
  if (!strncmp(subPath, "h/", 2)) {
    unsigned long idUl = strtoul(subPath + 2, NULL, 10);
    char alvoUrl[NV_MEDIA_URL_MAX], ext[12], mime[48], dummyExt[12];
    int ehPlaylist = 0;
    if (!idUl || !hlsObterUrl(s, (uint32_t)idUl, alvoUrl, sizeof alvoUrl,
                              &ehPlaylist, ext, sizeof ext)) {
      responderErro(sock, 404, "Not Found", 0);
      return;
    }
    if (ehPlaylist) {
      responderPlaylistHls(sock, s, alvoUrl, NULL, cab, head);
      return;
    }
    detectarExtMime(alvoUrl, dummyExt, sizeof dummyExt, mime, sizeof mime);
    if (!strcmp(ext, "ts")) snprintf(mime, sizeof mime, "video/mp2t");
    else if (!strcmp(ext, "key")) snprintf(mime, sizeof mime, "application/octet-stream");
    else if (!strcmp(ext, "vtt")) snprintf(mime, sizeof mime, "text/vtt");

    if (head) {
      char hdr[256];
      int hlen = snprintf(hdr, sizeof hdr,
                          "HTTP/1.1 200 OK\r\nContent-Type: %s\r\nAccept-Ranges: bytes\r\n"
                          "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                          mime);
      if (hlen > 0) enviarTudo(sock, hdr, (size_t)hlen, &s->cancelar);
      return;
    }

    HlsSegEnvio e;
    memset(&e, 0, sizeof e);
    e.sock = sock;
    e.s = s;
    e.mime = mime;
    e.ini = 0;
    e.fim = -1;
    if (range && *range) {
      long long a = -1, z = -1;
      const char *r = strstr(range, "bytes=");
      if (r && sscanf(r + 6, "%lld-%lld", &a, &z) >= 1 && a >= 0) {
        e.parcial = 1;
        e.ini = a;
        if (z >= a) e.fim = z;
      }
    }
    e.prox = e.ini;

    for (int tent = 0; tent < 2; tent++) {
      int st = 0, cross = 0, rc;
      int64_t tot = -1, veio = 0;
      rede_doh_forcar_url(alvoUrl);
      rc = rede_fluxo64(alvoUrl, cab, e.prox, hlsSegSink, &e,
                        &tot, &st, &s->cancelar, NULL, &cross, 15000L, &veio);
      if (rc == 0 && !e.falhouEnvio && !s->cancelar) {
        rede_estacionar_handle_fio(alvoUrl, NULL);
      }
      if (e.falhouEnvio || s->cancelar || rc == 0 || rc == 1) break;
      if (tent == 0 && !e.cabFeito && !s->cancelar) {
        dormirMs(s, 150);
        continue;
      }
      if (!e.cabFeito) responderErro(sock, (st >= 400 && st < 600) ? st : 502, "Bad Gateway", 0);
      break;
    }
    return;
  }

  responderErro(sock, 404, "Not Found", 0);
}

typedef struct { int sock; } DohConn;

static void *atenderCliente(void *arg) {
  DohConn *cx = (DohConn *)arg;
  int sock = cx->sock;
  char req[PD_CAB_MAX], met[8] = "", alvo[256] = "", range[96] = "";
  size_t tot = 0;
  uint64_t prazo = agoraMs() + 5000;
  DohSess *s = NULL;
  DohEnvio e;
  int head = 0;

  free(cx);
  memset(&e, 0, sizeof e);
  {
    int um = 1;
    struct timeval tv = { 2, 0 };
    setsockopt(sock, IPPROTO_TCP, TCP_NODELAY, &um, sizeof um);
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  }

  req[0] = 0;
  while (tot < sizeof req - 1 && !strstr(req, "\r\n\r\n") && !strstr(req, "\n\n")) {
    struct pollfd pf = { sock, POLLIN, 0 };
    int resta = (int)(prazo > agoraMs() ? prazo - agoraMs() : 0);
    if (resta <= 0 || poll(&pf, 1, resta) <= 0) goto fim;
    ssize_t r = recv(sock, req + tot, sizeof req - 1 - tot, 0);
    if (r <= 0) goto fim;
    tot += (size_t)r;
    req[tot] = 0;
  }

  if (sscanf(req, "%7s %255s", met, alvo) != 2) goto fim;
  if (strcmp(met, "GET") && strcmp(met, "HEAD")) {
    responderErro(sock, 405, "Method Not Allowed", 0);
    goto fim;
  }
  head = !strcmp(met, "HEAD");

  s = sessPegarAtual();
  if (!s || s->cancelar || strncmp(alvo, "/doh/", 5) ||
      strncmp(alvo + 5, s->token, strlen(s->token)) ||
      alvo[5 + strlen(s->token)] != '/') {
    responderErro(sock, 404, "Not Found", 0);
    goto fim;
  }

  if (s->ehHls) {
    extrairHeader(req, "Range", range, sizeof range);
    atenderHls(sock, s, alvo + 6 + strlen(s->token), range, head);
    goto fim;
  }

  if (!sondarSessao(s)) {
    responderErro(sock, 502, "Bad Gateway", 0);
    goto fim;
  }

  e.sock = sock;
  e.s = s;
  e.nr = atomic_fetch_add(&s->pedidos, 1) + 1;
  extrairHeader(req, "Range", range, sizeof range);
  e.ini = 0;
  e.fim = s->total > 0 ? s->total - 1 : -1;

  if (range[0] && s->total > 0) {
    long long a = -1, z = -1;
    const char *r = strstr(range, "bytes=");
    if (r && sscanf(r + 6, "%lld-%lld", &a, &z) >= 1 && a >= 0) {
      e.parcial = 1;
      e.ini = a;
      if (z >= a && z < s->total) e.fim = z;
    } else if (r && sscanf(r + 6, "-%lld", &z) == 1 && z > 0) {
      e.parcial = 1;
      e.ini = s->total > z ? s->total - z : 0;
    }
  }

  if (s->total > 0 && e.ini >= s->total) {
    responderErro(sock, 416, "Range Not Satisfiable", s->total);
    goto fim;
  }

  e.prox = e.ini;
  if (head) {
    enviarCabecalhos(&e);
    goto fim;
  }

  // Se o player pediu so os primeiros bytes ja em cache da sonda, entrega em 0 ms.
  if (s->total > 0 && e.ini == 0 && e.fim < s->probeN) {
    if (enviarCabecalhos(&e)) {
      enviarTudo(sock, s->probe, (size_t)(e.fim + 1), &s->cancelar);
    }
    goto fim;
  }

  {
    int renovou = 0;
    for (int tent = 0; tent < 4; tent++) {
      char up[NV_MEDIA_URL_MAX];
      int semCab = 0, st = 0, cross = 0, rc;
      int64_t veio = 0, totStream = -1;

      pthread_mutex_lock(&s->m);
      snprintf(up, sizeof up, "%s", s->up[0] ? s->up : s->orig);
      semCab = s->upSemCab;
      pthread_mutex_unlock(&s->m);

      rede_doh_forcar_url(up);
      rc = rede_fluxo64(up, semCab ? "" : s->cab, e.prox, dohSink, &e,
                        &totStream, &st, &s->cancelar, NULL, &cross, PD_STALL_MS, &veio);
      if (e.falhouEnvio || s->cancelar) break;
      if (s->total > 0 && e.prox > e.fim) break;
      if (s->total <= 0 && rc == 0) break;

      if (tent < 3) {
        struct pollfd pcli = { sock, 0, 0 };
        if (poll(&pcli, 1, 0) > 0 && (pcli.revents & (POLLERR | POLLHUP | POLLNVAL))) break;
        if ((st == 401 || st == 403 || st == 404 || st == 410) && !renovou) {
          renovou = renovarDestino(s);
        }
        if (st == 416) {
          if (!e.cabFeito) responderErro(sock, 416, "Range Not Satisfiable", s->total > 0 ? s->total : 0);
          break;
        }
        dormirMs(s, tent == 0 ? 150 : 350 * tent);
        if (s->cancelar) break;
        continue;
      }
      if (!e.cabFeito) {
        responderErro(sock, (st >= 400 && st < 600) ? st : 502, "Bad Gateway", 0);
      }
      break;
    }
  }

fim:
  sessSoltar(s);
  close(sock);
  return NULL;
}

static void *fioServidor(void *arg) {
  (void)arg;
  for (;;) {
    int c = accept(srvSock, NULL, NULL);
    if (c < 0) {
      if (errno == EINTR) continue;
      usleep(20000);
      continue;
    }
    DohConn *cx = (DohConn *)malloc(sizeof *cx);
    if (!cx) { close(c); continue; }
    cx->sock = c;
    pthread_t th;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    if (pthread_create(&th, &attr, atenderCliente, cx) != 0) {
      free(cx);
      close(c);
    }
    pthread_attr_destroy(&attr);
  }
  return NULL;
}

static int garantirServidor(void) {
  if (srvPorta > 0) return srvPorta;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return 0;
  int um = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &um, sizeof um);
  struct sockaddr_in addr;
  memset(&addr, 0, sizeof addr);
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  if (bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0 || listen(fd, 16) != 0) {
    close(fd);
    return 0;
  }
  socklen_t alen = sizeof addr;
  if (getsockname(fd, (struct sockaddr *)&addr, &alen) != 0) {
    close(fd);
    return 0;
  }
  srvSock = fd;
  srvPorta = ntohs(addr.sin_port);
  pthread_t th;
  pthread_attr_t attr;
  pthread_attr_init(&attr);
  pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize(&attr, 128 * 1024);
  if (pthread_create(&th, &attr, fioServidor, NULL) != 0) {
    pthread_attr_destroy(&attr);
    close(fd);
    srvSock = -1;
    srvPorta = 0;
    return 0;
  }
  pthread_attr_destroy(&attr);
  printf("[proxydoh] servidor local pronto em 127.0.0.1:%d\n", srvPorta);
  fflush(stdout);
  return srvPorta;
}

int proxydoh_disponivel(void) { return 1; }

int proxydoh_e_url(const char *url) {
  char pref[64];
  if (!url || srvPorta <= 0) return 0;
  snprintf(pref, sizeof pref, "http://127.0.0.1:%d/doh/", srvPorta);
  return strncmp(url, pref, strlen(pref)) == 0;
}

int proxydoh_url_origem(const char *fonte, const char *origem, const char *cabecalhos,
                        char *saida, size_t n) {
  DohSess *nova, *antiga;
  const char *origUsada;
  int porta;
  static unsigned seq = 0;

  if (!fonte || !*fonte || !saida || n < 64) return 0;
  if (rede_dns_modo() == REDE_DNS_SISTEMA) return 0;
  if (strncmp(fonte, "http://", 7) && strncmp(fonte, "https://", 8)) return 0;
  if (hostLocal(fonte) || ehDashUrl(fonte)) return 0;
  if (strlen(fonte) >= NV_MEDIA_URL_MAX) return 0;

  origUsada = (origem && *origem &&
               (!strncmp(origem, "http://", 7) || !strncmp(origem, "https://", 8)) &&
               strlen(origem) < NV_MEDIA_URL_MAX)
                  ? origem
                  : fonte;

  pthread_mutex_lock(&srvTrava);
  porta = garantirServidor();
  if (porta <= 0) {
    pthread_mutex_unlock(&srvTrava);
    return 0;
  }

  nova = (DohSess *)calloc(1, sizeof *nova);
  if (!nova) {
    pthread_mutex_unlock(&srvTrava);
    return 0;
  }
  pthread_mutex_init(&nova->m, NULL);
  atomic_init(&nova->refs, 1);
  atomic_init(&nova->pedidos, 0);
  nova->total = -1;
  nova->ehHls = ehHlsUrl(fonte) || ehHlsUrl(origUsada);
  snprintf(nova->token, sizeof nova->token, "%08x%08x",
           (unsigned)agoraMs(), ++seq * 2654435761u);
  snprintf(nova->orig, sizeof nova->orig, "%s", origUsada);
  snprintf(nova->up, sizeof nova->up, "%s", fonte);
  snprintf(nova->cab, sizeof nova->cab, "%s", cabecalhos ? cabecalhos : "");
  if (nova->ehHls) {
    snprintf(nova->ext, sizeof nova->ext, "m3u8");
    snprintf(nova->mime, sizeof nova->mime, "application/vnd.apple.mpegurl");
  } else {
    detectarExtMime(fonte, nova->ext, sizeof nova->ext, nova->mime, sizeof nova->mime);
  }

  antiga = sessAtual;
  sessAtual = nova;
  if (antiga) __atomic_store_n(&antiga->cancelar, 1, __ATOMIC_RELEASE);
  pthread_mutex_unlock(&srvTrava);

  if (antiga) sessSoltar(antiga);

  snprintf(saida, n, "http://127.0.0.1:%d/doh/%s/video.%s", porta, nova->token, nova->ext);
  printf("[proxydoh] sessao aberta (DoH modo=%d) -> 127.0.0.1:%d/doh/%s/video.%s\n",
         rede_dns_modo(), porta, nova->token, nova->ext);
  fflush(stdout);
  return 1;
}

int proxydoh_url(const char *fonte, const char *cabecalhos, char *saida, size_t n) {
  return proxydoh_url_origem(fonte, NULL, cabecalhos, saida, n);
}

void proxydoh_parar(void) {
  DohSess *antiga;
  pthread_mutex_lock(&srvTrava);
  antiga = sessAtual;
  sessAtual = NULL;
  if (antiga) __atomic_store_n(&antiga->cancelar, 1, __ATOMIC_RELEASE);
  pthread_mutex_unlock(&srvTrava);
  if (antiga) sessSoltar(antiga);
}

#endif

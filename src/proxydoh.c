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
int  proxydoh_url(const char *fonte, const char *cabecalhos, char *saida, size_t n) {
  (void)fonte; (void)cabecalhos; (void)saida; (void)n;
  return 0;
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

typedef struct {
  char token[24];
  char orig[NV_MEDIA_URL_MAX];
  char cab[2048];
  char ext[12];
  char mime[48];
  pthread_mutex_t m;
  char up[NV_MEDIA_URL_MAX];
  int upSemCab;
  int sondado;
  int64_t total;
  unsigned char probe[PD_PROBE_BYTES];
  int probeN;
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

static int ehIpLiteral(const char *h) {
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
  if (inet_pton(AF_INET, h, &a4) == 1) return 1;
  if (inet_pton(AF_INET6, h, &a6) == 1) return 1;
  return 0;
}

static int hostLocalOuIp(const char *url) {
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
  if (ehIpLiteral(host)) return 1;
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
  if (!strcmp(ext, "mkv")) {
    snprintf(extOut, extCap, "mkv"); snprintf(mimeOut, mimeCap, "video/x-matroska");
  } else if (!strcmp(ext, "mp4") || !strcmp(ext, "m4v") || !strcmp(ext, "mov")) {
    snprintf(extOut, extCap, "mp4"); snprintf(mimeOut, mimeCap, "video/mp4");
  } else if (!strcmp(ext, "ts")) {
    snprintf(extOut, extCap, "ts"); snprintf(mimeOut, mimeCap, "video/mp2t");
  } else if (!strcmp(ext, "webm")) {
    snprintf(extOut, extCap, "webm"); snprintf(mimeOut, mimeCap, "video/webm");
  } else if (!strcmp(ext, "avi")) {
    snprintf(extOut, extCap, "avi"); snprintf(mimeOut, mimeCap, "video/x-msvideo");
  } else {
    snprintf(extOut, extCap, "mp4"); snprintf(mimeOut, mimeCap, "video/mp4");
  }
}

static int ehAdaptativo(const char *url) {
  const char *p, *fim;
  if (!url) return 0;
  p = strstr(url, "://");
  p = p ? p + 3 : url;
  fim = p + strcspn(p, "?#");
  if (fim - p >= 5 && !strncasecmp(fim - 5, ".m3u8", 5)) return 1;
  if (fim - p >= 4 && !strncasecmp(fim - 4, ".m3u", 4)) return 1;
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
  char orig[NV_MEDIA_URL_MAX], cab[2048], fin[8192];
  long sz = 0;
  int64_t tot = -1;
  int st = 0, cross = 0;
  char *dados;

  pthread_mutex_lock(&s->m);
  if (s->sondado) {
    int ok = (s->total > 0 || s->probeN > 0);
    pthread_mutex_unlock(&s->m);
    return ok;
  }
  snprintf(orig, sizeof orig, "%s", s->orig);
  snprintf(cab, sizeof cab, "%s", s->cab);
  pthread_mutex_unlock(&s->m);

  rede_doh_forcar_url(orig);
  fin[0] = 0;
  dados = rede_baixar_trecho64_final(orig, cab, 0, PD_PROBE_BYTES - 1, &sz, &tot, &st,
                                     &s->cancelar, fin, &cross);
  if (!dados && st != 200 && st != 206) {
    return 0;
  }

  pthread_mutex_lock(&s->m);
  if (!s->sondado) {
    if (fin[0] && strlen(fin) < sizeof s->up) {
      snprintf(s->up, sizeof s->up, "%s", fin);
      s->upSemCab = cross ? 1 : 0;
    } else {
      snprintf(s->up, sizeof s->up, "%s", orig);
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

int proxydoh_url(const char *fonte, const char *cabecalhos, char *saida, size_t n) {
  DohSess *nova, *antiga;
  int porta;
  static unsigned seq = 0;

  if (!fonte || !*fonte || !saida || n < 64) return 0;
  if (rede_dns_modo() == REDE_DNS_SISTEMA) return 0;
  if (strncmp(fonte, "http://", 7) && strncmp(fonte, "https://", 8)) return 0;
  if (hostLocalOuIp(fonte) || ehAdaptativo(fonte)) return 0;
  if (strlen(fonte) >= NV_MEDIA_URL_MAX) return 0;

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
  snprintf(nova->token, sizeof nova->token, "%08x%08x",
           (unsigned)agoraMs(), ++seq * 2654435761u);
  snprintf(nova->orig, sizeof nova->orig, "%s", fonte);
  snprintf(nova->up, sizeof nova->up, "%s", fonte);
  snprintf(nova->cab, sizeof nova->cab, "%s", cabecalhos ? cabecalhos : "");
  detectarExtMime(fonte, nova->ext, sizeof nova->ext, nova->mime, sizeof nova->mime);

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

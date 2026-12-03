// Calibracao segura de offset de relogio via header HTTP `Date:` para o HMAC BestCine.
// Compartilhado entre src/rede.c e tests/rede_relogio.c (mesmo padrao de video_reconexao.h).
#ifndef BC_RELOGIO_H
#define BC_RELOGIO_H

#include <ctype.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BC_RELOGIO_TOLERANCIA_S 30LL
#define BC_RELOGIO_DESVIO_MIN_S 15LL

static char bcRelogioHost[128];
static long long bcRelogioOffsetS = 0;
#ifndef _WIN32
static pthread_mutex_t bcRelogioHostMu = PTHREAD_MUTEX_INITIALIZER;
#define BC_REL_LOCK()   pthread_mutex_lock(&bcRelogioHostMu)
#define BC_REL_UNLOCK() pthread_mutex_unlock(&bcRelogioHostMu)
#else
#define BC_REL_LOCK()   ((void)0)
#define BC_REL_UNLOCK() ((void)0)
#endif

static int bcRelogioAscLower(int c) {
  return (c >= 'A' && c <= 'Z') ? (c + ('a' - 'A')) : c;
}

static int bcRelogioHostIgual(const char *a, const char *b) {
  size_t i = 0;
  if (!a || !b || !a[0] || !b[0]) return 0;
  while (a[i] && b[i]) {
    if (bcRelogioAscLower((unsigned char)a[i]) != bcRelogioAscLower((unsigned char)b[i])) return 0;
    i++;
  }
  return a[i] == 0 && b[i] == 0;
}

// Extrai host em minusculas somente de URLs https:// (nunca http://).
static int bc_relogio_extr_host_https(const char *url, char *dst, size_t tam) {
  const char *p, *fim;
  size_t n = 0;
  if (!dst || tam == 0) return 0;
  dst[0] = 0;
  if (!url) return 0;
  if (bcRelogioAscLower((unsigned char)url[0]) != 'h' ||
      bcRelogioAscLower((unsigned char)url[1]) != 't' ||
      bcRelogioAscLower((unsigned char)url[2]) != 't' ||
      bcRelogioAscLower((unsigned char)url[3]) != 'p' ||
      bcRelogioAscLower((unsigned char)url[4]) != 's' ||
      url[5] != ':' || url[6] != '/' || url[7] != '/') return 0;
  p = url + 8;
  if (*p == '[') {
    fim = strchr(p, ']');
    if (!fim) return 0;
    fim++;
  } else {
    fim = p;
    while (*fim && *fim != '/' && *fim != '?' && *fim != '#' && *fim != ':') fim++;
  }
  n = (size_t)(fim - p);
  if (n == 0 || n >= tam) return 0;
  for (size_t i = 0; i < n; i++) dst[i] = (char)bcRelogioAscLower((unsigned char)p[i]);
  dst[n] = 0;
  return 1;
}

static long long bcRelogioDiasCivilUtc(int y, int m, int d) {
  y -= (m <= 2);
  int era = (y >= 0 ? y : y - 399) / 400;
  unsigned yoe = (unsigned)(y - era * 400);
  unsigned doy = (153U * (unsigned)(m + (m > 2 ? -3 : 9)) + 2U) / 5U + (unsigned)d - 1U;
  unsigned doe = yoe * 365U + yoe / 4U - yoe / 100U + doy;
  return (long long)era * 146097LL + (long long)doe - 719468LL;
}

// Interpreta cabecalho HTTP `Date:` RFC 1123 ("Thu, 03 Dec 2026 03:27:29 GMT").
static int bc_relogio_parse_http_date(const char *s, size_t len, long long *outSec) {
  static const char *const MESES[12] = {
    "jan", "feb", "mar", "apr", "may", "jun",
    "jul", "aug", "sep", "oct", "nov", "dec"
  };
  char buf[64], mon[8];
  int day = 0, year = 0, hh = 0, mm = 0, ss = 0, mIdx = -1;
  const char *p;
  if (!s || !outSec) return 0;
  while (len > 0 && (*s == ' ' || *s == '\t')) { s++; len--; }
  while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' || s[len - 1] == ' ')) len--;
  if (len < 16 || len >= sizeof buf) return 0;
  memcpy(buf, s, len);
  buf[len] = 0;
  p = strchr(buf, ',');
  p = p ? p + 1 : buf;
  while (*p == ' ' || *p == '\t') p++;
  if (sscanf(p, "%d %3[A-Za-z] %d %d:%d:%d", &day, mon, &year, &hh, &mm, &ss) != 6) return 0;
  for (int i = 0; i < 3; i++) mon[i] = (char)bcRelogioAscLower((unsigned char)mon[i]);
  mon[3] = 0;
  for (int i = 0; i < 12; i++) {
    if (!strcmp(mon, MESES[i])) { mIdx = i + 1; break; }
  }
  if (mIdx < 1 || year < 1970 || day < 1 || day > 31 || hh < 0 || hh > 23 ||
      mm < 0 || mm > 59 || ss < 0 || ss > 60) return 0;
  *outSec = bcRelogioDiasCivilUtc(year, mIdx, day) * 86400LL +
            (long long)hh * 3600LL + (long long)mm * 60LL + (long long)ss;
  return 1;
}

static long long bc_relogio_offset_s(void) {
#if defined(__GNUC__) || defined(__clang__)
  return __atomic_load_n(&bcRelogioOffsetS, __ATOMIC_ACQUIRE);
#else
  return bcRelogioOffsetS;
#endif
}

static void bc_relogio_registrar_url_bestcine(const char *url, const char *padraoUrl) {
  char h[128];
  if (bc_relogio_extr_host_https(url, h, sizeof h) ||
      bc_relogio_extr_host_https(padraoUrl, h, sizeof h)) {
    BC_REL_LOCK();
    if (!bcRelogioHostIgual(bcRelogioHost, h)) {
      snprintf(bcRelogioHost, sizeof bcRelogioHost, "%s", h);
    }
    BC_REL_UNLOCK();
  }
}

static int bc_relogio_origem_confiavel(const char *url, const char *padraoUrl) {
  char h[128], padraoHost[128];
  int ok = 0;
  if (!bc_relogio_extr_host_https(url, h, sizeof h)) return 0;
  if (bc_relogio_extr_host_https(padraoUrl, padraoHost, sizeof padraoHost) &&
      bcRelogioHostIgual(h, padraoHost)) return 1;
  BC_REL_LOCK();
  ok = bcRelogioHost[0] && bcRelogioHostIgual(h, bcRelogioHost);
  BC_REL_UNLOCK();
  return ok;
}

static int bc_relogio_observar_date(const char *url, const char *padraoUrl,
                                    const char *dateVal, size_t len, long long localNowS) {
  long long srvSec = 0, diff, target, prev;
  if (!bc_relogio_origem_confiavel(url, padraoUrl)) return 0;
  if (!bc_relogio_parse_http_date(dateVal, len, &srvSec)) return 0;
  diff = srvSec - localNowS;
  target = (diff >= -BC_RELOGIO_TOLERANCIA_S && diff <= BC_RELOGIO_TOLERANCIA_S) ? 0 : diff;
  prev = bc_relogio_offset_s();
  if (target == prev) return 0;
#if defined(__GNUC__) || defined(__clang__)
  __atomic_store_n(&bcRelogioOffsetS, target, __ATOMIC_RELEASE);
#else
  bcRelogioOffsetS = target;
#endif
  diff = target - prev;
  return (diff < 0 ? -diff : diff) > BC_RELOGIO_DESVIO_MIN_S;
}

static int bc_relogio_url_assinada(const char *url) {
  return url && strstr(url, "/bc_") &&
         (strstr(url, "/bestcine-tv/") || strstr(url, "/bestcine-vod/"));
}

static void bc_relogio_zerar_teste(void) {
  bcRelogioHost[0] = 0;
#if defined(__GNUC__) || defined(__clang__)
  __atomic_store_n(&bcRelogioOffsetS, 0LL, __ATOMIC_RELEASE);
#else
  bcRelogioOffsetS = 0;
#endif
}

#endif

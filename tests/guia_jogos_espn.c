// Regression test for BestCine-TV ESPN multiesporte parser in src/guia_jogos.inc.
#define _CRT_SECURE_NO_WARNINGS
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define timegm _mkgmtime
typedef int pthread_t;
typedef int pthread_mutex_t;
#define PTHREAD_MUTEX_INITIALIZER 0
static int pthread_mutex_lock(pthread_mutex_t *m) { (void)m; return 0; }
static int pthread_mutex_unlock(pthread_mutex_t *m) { (void)m; return 0; }
static int pthread_create(pthread_t *t, void *a, void *(*fn)(void *), void *arg) {
  (void)t; (void)a; (void)fn; (void)arg; return -1;
}
static int pthread_detach(pthread_t t) { (void)t; return 0; }
#else
#include <pthread.h>
#endif

static char *rede_baixar_st(const char *url, int segundos, const char *const *cab, int *status) {
  (void)url; (void)segundos; (void)cab;
  if (status) *status = 0;
  return NULL;
}

typedef struct { char nome[128]; } GCanal;
static GCanal *canais = NULL;
static int nCanais = 0;

#include "js.c"
#include "guia_jogos.inc"

static time_t brtMoment(int y, int mo, int d, int h, int mi) {
  struct tm tm = {0};
  tm.tm_year = y - 1900;
  tm.tm_mon = mo - 1;
  tm.tm_mday = d;
  tm.tm_hour = h + 3; // 00:00 BRT == 03:00 UTC
  tm.tm_min = mi;
  return timegm(&tm);
}

int main(void) {
  BcJogo out[BC_JOGOS_MAX];
  time_t agora = brtMoment(2026, 12, 2, 22, 0);

  // 1. NBA: status.type -> state="in" + team object (failed before bcJsonSubObj fix)
  {
    const char *nbaJson =
      "{\"leagues\":[{\"logos\":[{\"href\":\"https://cdn/nba.png\"}]}],"
      "\"events\":[{"
      "\"date\":\"2026-12-03T00:30Z\","
      "\"competitions\":[{"
      "\"date\":\"2026-12-03T00:30Z\","
      "\"type\":{\"id\":\"1\",\"abbreviation\":\"STD\"},"
      "\"competitors\":["
      "{\"homeAway\":\"home\",\"team\":{\"shortDisplayName\":\"Celtics\",\"logo\":\"https://cdn/bos.png\"},\"score\":\"103\"},"
      "{\"homeAway\":\"away\",\"team\":{\"shortDisplayName\":\"Hornets\",\"logo\":\"https://cdn/cha.png\"},\"score\":\"96\"}"
      "],"
      "\"status\":{\"type\":{\"state\":\"in\",\"shortDetail\":\"10.3 - 4th\"}}"
      "}]}]}";
    int n = bcJogoParseEspn(nbaJson, "NBA", BC_ESPORTE_BASQUETE, 1, agora, out, BC_JOGOS_MAX, 0);
    assert(n == 1);
    assert(out[0].esporte == BC_ESPORTE_BASQUETE);
    assert(out[0].estado == BC_JOGO_VIVO);
    assert(!strcmp(out[0].casa, "Celtics"));
    assert(!strcmp(out[0].fora, "Hornets"));
    assert(!strcmp(out[0].casaPlacar, "103"));
    assert(!strcmp(out[0].foraPlacar, "96"));
    assert(!strcmp(out[0].status, "10.3 - 4th"));
  }

  // 2. F1: comp.type session abbreviation + athlete leader + flag
  {
    const char *f1Json =
      "{\"events\":[{\"shortName\":\"Qatar GP\","
      "\"competitions\":[{"
      "\"date\":\"2026-12-02T14:00Z\","
      "\"type\":{\"id\":\"1\",\"abbreviation\":\"FP1\"},"
      "\"competitors\":[{\"order\":1,\"athlete\":{\"displayName\":\"Kimi Antonelli\",\"flag\":{\"href\":\"https://cdn/it.png\"}}}],"
      "\"status\":{\"type\":{\"state\":\"post\",\"shortDetail\":\"Final\"}}"
      "}]}]}";
    int n = bcJogoParseEspn(f1Json, "Formula 1", BC_ESPORTE_AUTOMOBILISMO, 1, agora, out, BC_JOGOS_MAX, 0);
    assert(n == 1);
    assert(out[0].esporte == BC_ESPORTE_AUTOMOBILISMO);
    assert(out[0].estado == BC_JOGO_FIM);
    assert(!strcmp(out[0].casa, "Qatar GP"));
    assert(strstr(out[0].fora, "Kimi Antonelli") != NULL);
    assert(!strcmp(out[0].liga, "Formula 1 - Treino Livre 1"));
    assert(!strcmp(out[0].casaLogo, "https://cdn/it.png"));
  }

  // 3. Tennis (WTA/ATP): groupings checked before nested competitions; both singles & doubles parsed
  {
    const char *tennisJson =
      "{\"events\":[{\"name\":\"Open Angers\",\"groupings\":["
      "{\"grouping\":{\"displayName\":\"Singles\"},\"competitions\":["
      "{\"date\":\"2026-12-01T10:00Z\",\"status\":{\"type\":{\"state\":\"post\",\"shortDetail\":\"Final\"}},"
      "\"competitors\":[{\"homeAway\":\"home\",\"athlete\":{\"displayName\":\"Past Player\"}},{\"homeAway\":\"away\",\"athlete\":{\"displayName\":\"Past Opp\"}}]},"
      "{\"date\":\"2026-12-02T13:00Z\",\"status\":{\"type\":{\"state\":\"post\",\"shortDetail\":\"Final\"}},"
      "\"competitors\":[{\"homeAway\":\"home\",\"athlete\":{\"displayName\":\"V. Podrez\",\"flag\":{\"href\":\"https://cdn/ua.png\"}}},{\"homeAway\":\"away\",\"athlete\":{\"displayName\":\"M. Bolkvadze\"}}]}"
      "]},"
      "{\"grouping\":{\"displayName\":\"Doubles\"},\"competitions\":["
      "{\"date\":\"2026-12-02T15:00Z\",\"status\":{\"type\":{\"state\":\"pre\",\"shortDetail\":\"15:00\"}},"
      "\"competitors\":[{\"homeAway\":\"home\",\"roster\":{\"shortDisplayName\":\"A. Pair / B. Pair\"}},{\"homeAway\":\"away\",\"roster\":{\"shortDisplayName\":\"C. Pair / D. Pair\"}}]}"
      "]}"
      "]}]}";
    int n = bcJogoParseEspn(tennisJson, "WTA Tenis", BC_ESPORTE_TENIS, 1, agora, out, BC_JOGOS_MAX, 0);
    assert(n == 2);
    assert(!strcmp(out[0].casa, "V. Podrez"));
    assert(!strcmp(out[0].fora, "M. Bolkvadze"));
    assert(!strcmp(out[1].casa, "A. Pair / B. Pair"));
    assert(!strcmp(out[1].fora, "C. Pair / D. Pair"));
  }

  // 4. Reserve check: busy soccer schedules must never exhaust all slots before multiesportes
  assert(BC_JOGOS_FUT_MAX < BC_JOGOS_MAX);
  assert((BC_JOGOS_MAX - BC_JOGOS_FUT_MAX) >= 60);

  printf("guia_jogos_espn: ok\n");
  return 0;
}

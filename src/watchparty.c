/* watchparty.c — Motor nativo BestCine Watch Party em C puro (HTTP + WebSocket).
 * - Compatível 1:1 com a API /api/watch-party/* e /ws/watch-party do BestCine.
 * - Zero _Thread_local (compatível com Tizen TPK 4.0, webOS, Android TV, WGT/WASM).
 * - Privacidade: sempre usa o nome público da conta (nunca expõe e-mail/token).
 */

#include "watchparty.h"

#include "discordws.h"
#include "js.h"
#include "jsw.h"
#include "nuvem.h"
#include "perfis.h"
#include "rede.h"
#include "sessao.h"
#include "streams.h"

#if defined(__APPLE__) && (defined(__GNUC__) || defined(__clang__))
extern int perfis_ativo(void) __attribute__((weak_import));
extern const ContaPerfil *perfis_item_ativo(void) __attribute__((weak_import));
extern int perfil_infantil_ativo(void) __attribute__((weak_import));
#elif defined(__GNUC__) || defined(__clang__)
#pragma weak perfis_ativo
#pragma weak perfis_item_ativo
extern int perfil_infantil_ativo(void) __attribute__((weak));
#else
int perfil_infantil_ativo(void);
#endif

#include <ctype.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define WP_HEARTBEAT_MS          25000u
#define WP_STATUS_REFRESH_MS     90000u
#define WP_WS_RETRY_INIT_MS       1200u
#define WP_WS_RETRY_MAX_MS       12000u
#define WP_DERIVA_CHECK_MS        1000u
#define WP_DERIVA_SEEK_MS         2400LL
#define WP_PERSIST_DEBOUNCE_MS    1200u
#define WP_ALFABETO              "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"

static pthread_mutex_t gTrava = PTHREAD_MUTEX_INITIALIZER;
static WpEstado        gEst;
static WpPublicRoom    gPublicas[WP_MAX_PUBLICAS];
static int             gNPublicas = 0;
static int             gPublicasCarregando = 0;
static int             gPublicasSilencioso = 0;
static int             gPublicasJaCarregou = 0;

static DiscordWs      *gWs = NULL;
static char            gWsPartyId[64];
static char            gWsMemberId[64];
static unsigned        gWsProxTentativaMs = 0;
static unsigned        gWsBackoffMs = WP_WS_RETRY_INIT_MS;
static int             gWsSolicitado = 0;

static char            gDeviceId[64];
static long long       gClockOffsetMs = 0;   /* serverTimeMs - localEpochMs */
static int             gChatAberto = 0;
static unsigned        gUltimoHeartbeatMs = 0;
static unsigned        gUltimoStatusMs = 0;
static unsigned        gUltimaDerivaMs = 0;
static unsigned        gUltimoPersistMs = 0;
static int             gPersistPendente = 0;
static int             gIniciado = 0;

/* Comandos pendentes para app.c e player.c */
static int             gTemCmdMidia = 0;
static WpMedia         gCmdMidia;
static int             gTemCmdPlayback = 0;
static int             gCmdPaused = 0;
static double          gCmdPosSec = 0.0;
static int             gCmdSeek = 0;
static char            gAviso[224];
static int             gTemAviso = 0;

/* ===================== Helpers de tempo e string ===================== */

static long long agoraEpochMs(void) {
  return (long long)time(NULL) * 1000LL;
}

static long long agoraServidorMsLocked(void) {
  return agoraEpochMs() + gClockOffsetMs;
}

static void copiarSeg(char *dst, size_t tam, const char *src) {
  if (!dst || tam == 0) return;
  if (!src) { dst[0] = 0; return; }
  snprintf(dst, tam, "%s", src);
}

static int contemIcase(const char *hay, const char *needle) {
  size_t nlen;
  if (!hay || !needle || !needle[0]) return 0;
  nlen = strlen(needle);
  for (; *hay; hay++) {
    size_t i = 0;
    while (i < nlen && hay[i] &&
           tolower((unsigned char)hay[i]) == tolower((unsigned char)needle[i])) {
      i++;
    }
    if (i == nlen) return 1;
  }
  return 0;
}

static int jsBool(const char *ini, const char *fim, const char *chave, int padrao) {
  char bruto[32];
  if (!js_bruto(ini, fim, chave, bruto, sizeof bruto)) return padrao;
  if (strcmp(bruto, "true") == 0 || strcmp(bruto, "1") == 0) return 1;
  if (strcmp(bruto, "false") == 0 || strcmp(bruto, "0") == 0) return 0;
  return padrao;
}

static const char *jsObjeto(const char *ini, const char *fim, const char *chave) {
  char padrao[96];
  const char *p, *lim = fim ? fim : (ini ? ini + strlen(ini) : NULL);
  int plen;
  if (!ini || !chave || !chave[0]) return NULL;
  plen = snprintf(padrao, sizeof padrao, "\"%s\"", chave);
  if (plen <= 0) return NULL;
  p = ini;
  while (p < lim) {
    const char *hit = strstr(p, padrao);
    if (!hit || hit >= lim) return NULL;
    p = hit + plen;
    while (p < lim && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    if (p < lim && *p == ':') {
      p++;
      while (p < lim && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
      if (p < lim && *p == '{') return p;
      return NULL;
    }
  }
  return NULL;
}

static void garantirDeviceIdLocked(void) {
  if (gDeviceId[0]) return;
  unsigned long seed = (unsigned long)time(NULL) ^ (unsigned long)(uintptr_t)&gDeviceId;
  snprintf(gDeviceId, sizeof gDeviceId, "bctv_%08lx%04x",
           seed & 0xffffffffUL, (unsigned)(seed >> 16) & 0xffffu);
}

static void definirAvisoLocked(const char *msg) {
  if (!msg || !msg[0]) return;
  copiarSeg(gAviso, sizeof gAviso, msg);
  gTemAviso = 1;
}

static void fecharWsLocked(void) {
  if (gWs) {
    dws_fechar(gWs);
    gWs = NULL;
  }
  gEst.conectado = 0;
  gWsSolicitado = 0;
  gWsPartyId[0] = 0;
  gWsMemberId[0] = 0;
}

static void limparSalaLocked(void) {
  fecharWsLocked();
  gEst.ativo = 0;
  gEst.conectado = 0;
  gEst.id[0] = 0;
  gEst.code[0] = 0;
  gEst.memberId[0] = 0;
  gEst.hostMemberId[0] = 0;
  gEst.ehHost = 0;
  gEst.hostOnly = 1;
  gEst.isPublic = 0;
  gEst.nMembros = 0;
  gEst.nChat = 0;
  gEst.naoLidas = 0;
  memset(&gEst.media, 0, sizeof gEst.media);
  memset(&gEst.playback, 0, sizeof gEst.playback);
  gPersistPendente = 0;
  gTemCmdMidia = 0;
  gTemCmdPlayback = 0;
}

/* ===================== Utilitários públicos ===================== */

int wp_media_eh_tv(const WpMedia *m) {
  if (!m) return 0;
  if (m->isLiveTv) return 1;
  if (contemIcase(m->type, "tv") && strlen(m->type) <= 4) return 1;
  if (strcmp(m->type, "live") == 0 || strcmp(m->metaType, "tv") == 0 ||
      strcmp(m->metaType, "live") == 0) return 1;
  if (strncmp(m->metaId, "bestcine_tv_", 12) == 0) return 1;
  return 0;
}

void wp_media_key(const WpMedia *m, char *dst, size_t tam) {
  char mt[16];
  size_t i;
  if (!dst || tam == 0) return;
  if (!m) { dst[0] = 0; return; }
  copiarSeg(mt, sizeof mt, m->metaType[0] ? m->metaType : m->type);
  for (i = 0; mt[i]; i++) mt[i] = (char)tolower((unsigned char)mt[i]);
  if (m->season > 0 && m->episode > 0) {
    snprintf(dst, tam, "%s|%s|%d|%d", mt, m->metaId, m->season, m->episode);
  } else {
    snprintf(dst, tam, "%s|%s||", mt, m->metaId);
  }
}

void wp_normalizar_codigo(const char *src, char *dst, size_t tam) {
  size_t out = 0;
  if (!dst || tam == 0) return;
  if (!src) { dst[0] = 0; return; }
  for (; *src && out + 1 < tam && out < WP_COD_TAM; src++) {
    char c = (char)toupper((unsigned char)*src);
    if (strchr(WP_ALFABETO, c) != NULL) {
      dst[out++] = c;
    }
  }
  dst[out] = 0;
}

void wp_formatar_codigo(const char *code, char *dst, size_t tam) {
  char norm[16];
  wp_normalizar_codigo(code, norm, sizeof norm);
  if (strlen(norm) == WP_COD_TAM) {
    snprintf(dst, tam, "%.3s %.3s", norm, norm + 3);
  } else {
    copiarSeg(dst, tam, norm);
  }
}

void wp_sanitizar_nome_publico(const char *raw, const char *fallback, char *dst, size_t tam) {
  const char *cands[2];
  int c;
  if (!dst || tam == 0) return;
  cands[0] = raw;
  cands[1] = fallback;
  for (c = 0; c < 2; c++) {
    char buf[96];
    const char *s = cands[c];
    size_t o = 0;
    const char *at;
    if (!s || !s[0]) continue;
    for (; *s && o + 1 < sizeof buf; s++) {
      unsigned char ch = (unsigned char)*s;
      if (ch == '\r' || ch == '\n' || ch == '\t' || ch == '<' || ch == '>') ch = ' ';
      if (ch == ' ' && (o == 0 || buf[o - 1] == ' ')) continue;
      buf[o++] = (char)ch;
    }
    while (o > 0 && buf[o - 1] == ' ') o--;
    buf[o] = 0;
    if (!buf[0]) continue;
    /* Nunca expor endereco de e-mail completo */
    at = strchr(buf, '@');
    if (at && strchr(at + 1, '.') != NULL) {
      size_t prefixo = (size_t)(at - buf);
      if (prefixo > 0) {
        buf[prefixo] = 0;
        while (prefixo > 0 && buf[prefixo - 1] == ' ') buf[--prefixo] = 0;
      } else {
        continue;
      }
    }
    if (buf[0]) {
      if (strlen(buf) > 32) buf[32] = 0;
      copiarSeg(dst, tam, buf);
      return;
    }
  }
  copiarSeg(dst, tam, "BestCine");
}

long long wp_calcular_posicao_esperada_ms(const WpPlayback *pb, long long agoraSrvMs, long long duracaoMs) {
  long long pos;
  if (!pb || !pb->valid) return 0;
  pos = pb->positionMs;
  if (!pb->paused && pb->atMs > 0 && agoraSrvMs > pb->atMs) {
    float r = (pb->rate >= 0.25f && pb->rate <= 4.0f) ? pb->rate : 1.0f;
    pos += (long long)((double)(agoraSrvMs - pb->atMs) * (double)r);
  }
  if (pos < 0) pos = 0;
  if (duracaoMs > 0 && pos > duracaoMs) pos = duracaoMs;
  return pos;
}

void wp_traduzir_erro(const char *code, char *dst, size_t tam) {
  if (!dst || tam == 0) return;
  if (!code || !code[0]) { dst[0] = 0; return; }
  if (strcmp(code, "party_not_found") == 0)
    copiarSeg(dst, tam, "Nenhuma sessão encontrada com esse código.");
  else if (strcmp(code, "party_full") == 0)
    copiarSeg(dst, tam, "Esta sessão em grupo está cheia.");
  else if (strcmp(code, "removed") == 0 || strcmp(code, "not_member") == 0)
    copiarSeg(dst, tam, "Você não pode entrar nesta sessão em grupo.");
  else if (strcmp(code, "party_ended") == 0)
    copiarSeg(dst, tam, "Esta sessão em grupo foi encerrada.");
  else if (strcmp(code, "rate_limited") == 0)
    copiarSeg(dst, tam, "Muitas tentativas. Tente novamente em instantes.");
  else if (strcmp(code, "sign_in_required") == 0)
    copiarSeg(dst, tam, "Entre na sua conta BestCine para usar a Party.");
  else if (strcmp(code, "apoiador_required") == 0)
    copiarSeg(dst, tam, "Criar salas é exclusivo para contas Apoiador. Você pode entrar com código ou em salas públicas.");
  else if (strcmp(code, "apoiador_quality_required") == 0)
    copiarSeg(dst, tam, "Esta sala está em qualidade exclusiva para contas Apoiador (ex.: 4K).");
  else if (strcmp(code, "apoiador_channel_required") == 0)
    copiarSeg(dst, tam, "Este canal ao vivo é exclusivo para contas Apoiador.");
  else if (strcmp(code, "already_hosting") == 0)
    copiarSeg(dst, tam, "Você já tem uma sessão em grupo ativa em outro aparelho. Encerre a sala atual antes de criar outra.");
  else if (strcmp(code, "already_in_party") == 0)
    copiarSeg(dst, tam, "Sua conta já está conectada nesta sessão em grupo em outro aparelho.");
  else if (strcmp(code, "unavailable") == 0)
    copiarSeg(dst, tam, "As sessões em grupo não estão disponíveis no momento.");
  else if (strchr(code, ' ') != NULL)
    copiarSeg(dst, tam, code);
  else
    copiarSeg(dst, tam, "Não foi possível conectar à sessão em grupo.");
}

/* ===================== Parse JSON ===================== */

static void parseMediaObj(const char *obj, WpMedia *m) {
  const char *fim, *srcObj;
  memset(m, 0, sizeof *m);
  m->sourceFileIdx = -1;
  if (!obj || *obj != '{') return;
  fim = js_fim(obj);
  if (!fim) return;
  js_texto(obj, fim, "type", m->type, sizeof m->type);
  js_texto(obj, fim, "meta_id", m->metaId, sizeof m->metaId);
  js_texto(obj, fim, "meta_type", m->metaType, sizeof m->metaType);
  js_texto(obj, fim, "video_id", m->videoId, sizeof m->videoId);
  m->season = (int)js_num(obj, fim, "season", 0);
  m->episode = (int)js_num(obj, fim, "episode", 0);
  js_texto(obj, fim, "title", m->title, sizeof m->title);
  js_texto(obj, fim, "episode_title", m->episodeTitle, sizeof m->episodeTitle);
  js_texto(obj, fim, "poster", m->poster, sizeof m->poster);
  js_texto(obj, fim, "background", m->background, sizeof m->background);
  js_texto(obj, fim, "logo", m->logo, sizeof m->logo);
  js_texto(obj, fim, "tv_group", m->tvGroup, sizeof m->tvGroup);
  srcObj = jsObjeto(obj, fim, "source");
  if (srcObj) {
    const char *sfim = js_fim(srcObj);
    if (sfim) {
      js_texto(srcObj, sfim, "name", m->sourceName, sizeof m->sourceName);
      js_texto(srcObj, sfim, "filename", m->sourceFilename, sizeof m->sourceFilename);
      js_texto(srcObj, sfim, "binge_group", m->sourceBingeGroup, sizeof m->sourceBingeGroup);
      js_texto(srcObj, sfim, "info_hash", m->sourceInfoHash, sizeof m->sourceInfoHash);
      m->sourceFileIdx = (int)js_num(srcObj, sfim, "file_idx", -1);
    }
  }
  m->isLiveTv = wp_media_eh_tv(m);
}

static void parsePlaybackObj(const char *obj, WpPlayback *pb) {
  const char *fim;
  memset(pb, 0, sizeof *pb);
  pb->rate = 1.0f;
  if (!obj || *obj != '{') return;
  fim = js_fim(obj);
  if (!fim) return;
  pb->seq = (long long)js_num(obj, fim, "seq", 0);
  js_texto(obj, fim, "member_id", pb->memberId, sizeof pb->memberId);
  pb->paused = jsBool(obj, fim, "paused", 0);
  pb->positionMs = (long long)js_num(obj, fim, "position_ms", 0);
  pb->rate = (float)js_num(obj, fim, "rate", 1.0);
  if (pb->rate < 0.25f || pb->rate > 4.0f) pb->rate = 1.0f;
  pb->atMs = (long long)js_num(obj, fim, "at", 0);
  js_texto(obj, fim, "media_key", pb->mediaKey, sizeof pb->mediaKey);
  pb->waiting = jsBool(obj, fim, "waiting", 0);
  pb->valid = 1;
}

int wp_parse_snapshot_json(const char *json, WpEstado *st, char *errOut, size_t errTam) {
  const char *fim, *partyObj, *pfim, *mediaObj, *pbObj, *arr;
  char errCode[64] = {0};
  if (errOut && errTam) errOut[0] = 0;
  if (!json || !st) return 0;
  fim = js_fim(json);
  if (!fim) fim = json + strlen(json);

  if (js_texto(json, fim, "error", errCode, sizeof errCode) && errCode[0]) {
    if (errOut && errTam) {
      char msgSrv[192] = {0};
      if (js_texto(json, fim, "message", msgSrv, sizeof msgSrv) && msgSrv[0]) {
        copiarSeg(errOut, errTam, msgSrv);
      } else {
        copiarSeg(errOut, errTam, errCode);
      }
    }
    return 0;
  }

  partyObj = jsObjeto(json, fim, "party");
  if (!partyObj) return 0;
  pfim = js_fim(partyObj);
  if (!pfim) return 0;

  js_texto(partyObj, pfim, "id", st->id, sizeof st->id);
  js_texto(partyObj, pfim, "code", st->code, sizeof st->code);
  js_texto(partyObj, pfim, "host_member_id", st->hostMemberId, sizeof st->hostMemberId);
  st->hostOnly = jsBool(partyObj, pfim, "host_only", 1);
  st->isPublic = jsBool(partyObj, pfim, "is_public", 0);
  st->maxMembers = (int)js_num(partyObj, pfim, "max_members", 10);
  if (st->maxMembers < 2) st->maxMembers = 10;

  mediaObj = jsObjeto(partyObj, pfim, "media");
  if (mediaObj) parseMediaObj(mediaObj, &st->media);

  pbObj = jsObjeto(partyObj, pfim, "playback");
  if (pbObj) parsePlaybackObj(pbObj, &st->playback);

  {
    /* Le o "member_id" no nivel raiz do JSON (ignorando "party.playback.member_id") */
    char mid[64] = {0};
    if (partyObj && partyObj > json && js_texto(json, partyObj, "member_id", mid, sizeof mid) && mid[0]) {
      copiarSeg(st->memberId, sizeof st->memberId, mid);
    } else if (pfim && pfim < fim && js_texto(pfim, fim, "member_id", mid, sizeof mid) && mid[0]) {
      copiarSeg(st->memberId, sizeof st->memberId, mid);
    } else if (js_texto(json, fim, "member_id", mid, sizeof mid) && mid[0]) {
      copiarSeg(st->memberId, sizeof st->memberId, mid);
    }
  }
  st->ehHost = (st->memberId[0] && st->hostMemberId[0] &&
                strcmp(st->memberId, st->hostMemberId) == 0);
  st->ativo = (st->id[0] != 0 && st->code[0] != 0);

  arr = js_array(json, fim, "members");
  if (arr) {
    int n = 0;
    const char *p = arr;
    while (p && *p == '{' && n < WP_MAX_MEMBROS) {
      const char *mfim = js_fim(p);
      if (!mfim) break;
      memset(&st->membros[n], 0, sizeof st->membros[n]);
      js_texto(p, mfim, "id", st->membros[n].id, sizeof st->membros[n].id);
      js_texto(p, mfim, "display_name", st->membros[n].displayName, sizeof st->membros[n].displayName);
      wp_sanitizar_nome_publico(st->membros[n].displayName, "BestCine",
                                st->membros[n].displayName, sizeof st->membros[n].displayName);
      js_texto(p, mfim, "avatar_url", st->membros[n].avatarUrl, sizeof st->membros[n].avatarUrl);
      js_texto(p, mfim, "avatar_color", st->membros[n].avatarColor, sizeof st->membros[n].avatarColor);
      copiarSeg(st->membros[n].status, sizeof st->membros[n].status, "ready");
      if (st->membros[n].id[0]) n++;
      p = js_prox(mfim);
    }
    st->nMembros = n;
  }

  return st->ativo ? 1 : 0;
}

int wp_parse_publicas_json(const char *json, WpPublicRoom *dst, int max) {
  const char *fim, *arr, *p;
  int n = 0;
  if (!json || !dst || max <= 0) return 0;
  fim = js_fim(json);
  if (!fim) fim = json + strlen(json);
  arr = js_array(json, fim, "parties");
  if (!arr) return 0;
  p = arr;
  while (p && *p == '{' && n < max) {
    const char *rfim = js_fim(p);
    const char *mobj;
    if (!rfim) break;
    memset(&dst[n], 0, sizeof dst[n]);
    js_texto(p, rfim, "id", dst[n].id, sizeof dst[n].id);
    js_texto(p, rfim, "code", dst[n].code, sizeof dst[n].code);
    js_texto(p, rfim, "host_name", dst[n].hostName, sizeof dst[n].hostName);
    wp_sanitizar_nome_publico(dst[n].hostName, "BestCine",
                              dst[n].hostName, sizeof dst[n].hostName);
    js_texto(p, rfim, "host_avatar_url", dst[n].hostAvatarUrl, sizeof dst[n].hostAvatarUrl);
    js_texto(p, rfim, "host_avatar_color", dst[n].hostAvatarColor, sizeof dst[n].hostAvatarColor);
    dst[n].memberCount = (int)js_num(p, rfim, "member_count", 1);
    dst[n].maxMembers = (int)js_num(p, rfim, "max_members", 10);
    dst[n].isFull = jsBool(p, rfim, "is_full", 0);
    dst[n].canJoin = jsBool(p, rfim, "can_join", 1);
    js_texto(p, rfim, "required_quality", dst[n].requiredQuality, sizeof dst[n].requiredQuality);
    js_texto(p, rfim, "restricted_group", dst[n].restrictedGroup, sizeof dst[n].restrictedGroup);
    dst[n].createdAtMs = (long long)js_num(p, rfim, "created_at", 0);
    mobj = jsObjeto(p, rfim, "media");
    if (mobj) parseMediaObj(mobj, &dst[n].media);
    if (dst[n].id[0] && dst[n].code[0]) n++;
    p = js_prox(rfim);
  }
  return n;
}

static void parseChatMsgObj(const char *obj, const char *fim, const char *selfMemberId, WpChatMsg *msg) {
  memset(msg, 0, sizeof *msg);
  msg->id = (long long)js_num(obj, fim, "id", 0);
  js_texto(obj, fim, "member_id", msg->memberId, sizeof msg->memberId);
  js_texto(obj, fim, "name", msg->name, sizeof msg->name);
  wp_sanitizar_nome_publico(msg->name, "BestCine", msg->name, sizeof msg->name);
  js_texto(obj, fim, "avatar_color", msg->avatarColor, sizeof msg->avatarColor);
  js_texto(obj, fim, "body", msg->body, sizeof msg->body);
  msg->sentAtMs = (long long)js_num(obj, fim, "sent_at", 0);
  msg->mine = jsBool(obj, fim, "mine", 0);
  msg->system = jsBool(obj, fim, "system", 0) || strcmp(msg->memberId, "system") == 0;
  if (msg->system) {
    msg->mine = 0;
  } else if (!msg->mine && selfMemberId && selfMemberId[0] && strcmp(msg->memberId, selfMemberId) == 0) {
    msg->mine = 1;
  }
}

static void inserirChatMsgLocked(const WpChatMsg *m) {
  int i;
  if (!m || !m->body[0]) return;
  if (m->id > 0) {
    for (i = 0; i < gEst.nChat; i++) {
      if (gEst.chat[i].id == m->id) return;
    }
  }
  if (gEst.nChat >= WP_MAX_CHAT) {
    memmove(&gEst.chat[0], &gEst.chat[1], sizeof(WpChatMsg) * (WP_MAX_CHAT - 1));
    gEst.nChat = WP_MAX_CHAT - 1;
  }
  gEst.chat[gEst.nChat++] = *m;
  if (!m->mine && !m->system && !gChatAberto) {
    gEst.naoLidas++;
    {
      char prev[224];
      snprintf(prev, sizeof prev, "%s: %.120s", m->name, m->body);
      definirAvisoLocked(prev);
    }
  }
}

/* ===================== Serialização JSON ===================== */

static void escreverMediaJsw(Jsw *w, const WpMedia *m) {
  jsw_obj_ini(w);
  jsw_cs(w, "type", m->type[0] ? m->type : (m->isLiveTv ? "tv" : "movie"));
  jsw_cs(w, "meta_id", m->metaId);
  jsw_cs(w, "meta_type", m->metaType[0] ? m->metaType : (m->isLiveTv ? "tv" : "movie"));
  if (m->videoId[0]) jsw_cs(w, "video_id", m->videoId);
  if (m->season > 0) jsw_ci(w, "season", m->season);
  if (m->episode > 0) jsw_ci(w, "episode", m->episode);
  jsw_cs(w, "title", m->title);
  if (m->episodeTitle[0]) jsw_cs(w, "episode_title", m->episodeTitle);
  if (m->poster[0]) jsw_cs(w, "poster", m->poster);
  if (m->background[0]) jsw_cs(w, "background", m->background);
  if (m->logo[0]) jsw_cs(w, "logo", m->logo);
  if (m->tvGroup[0]) jsw_cs(w, "tv_group", m->tvGroup);
  if (m->sourceName[0] || m->sourceFilename[0] || m->sourceBingeGroup[0] || m->sourceInfoHash[0]) {
    jsw_chave(w, "source");
    jsw_obj_ini(w);
    if (m->sourceInfoHash[0]) jsw_cs(w, "info_hash", m->sourceInfoHash);
    if (m->sourceFileIdx >= 0) jsw_ci(w, "file_idx", m->sourceFileIdx);
    if (m->sourceFilename[0]) jsw_cs(w, "filename", m->sourceFilename);
    if (m->sourceBingeGroup[0]) jsw_cs(w, "binge_group", m->sourceBingeGroup);
    if (m->sourceName[0]) jsw_cs(w, "name", m->sourceName);
    jsw_obj_fim(w);
  }
  jsw_obj_fim(w);
}

static void escreverPlaybackJsw(Jsw *w, const WpPlayback *pb) {
  jsw_obj_ini(w);
  jsw_ci(w, "seq", pb->seq);
  if (pb->memberId[0]) jsw_cs(w, "member_id", pb->memberId);
  jsw_cb(w, "paused", pb->paused);
  jsw_ci(w, "position_ms", pb->positionMs);
  jsw_chave(w, "rate");
  jsw_num(w, (double)(pb->rate >= 0.25f ? pb->rate : 1.0f));
  jsw_ci(w, "at", pb->atMs);
  if (pb->mediaKey[0]) jsw_cs(w, "media_key", pb->mediaKey);
  jsw_cb(w, "waiting", pb->waiting);
  jsw_obj_fim(w);
}

/* ===================== HTTP Worker genérico ===================== */

enum {
  WP_REQ_STATUS = 1,
  WP_REQ_PUBLICAS,
  WP_REQ_CRIAR,
  WP_REQ_ENTRAR,
  WP_REQ_HEARTBEAT,
  WP_REQ_UPDATE,
  WP_REQ_HOST_ONLY,
  WP_REQ_VISIBILITY,
  WP_REQ_REMOVER,
  WP_REQ_SAIR,
  WP_REQ_ENCERRAR,
  WP_REQ_CHAT_LIST,
  WP_REQ_CHAT_SEND
};

typedef struct {
  int   tipo;
  int   ehPost;
  char  url[512];
  char  tok[128];
  char *corpo;
} WpHttpJob;

static void dispararChatListLocked(void);

static void atualizarRelogioLocked(const char *resp) {
  long long srvMs;
  if (!resp) return;
  srvMs = (long long)js_num(resp, NULL, "server_time_ms", 0);
  if (srvMs > 1700000000000LL) {
    gClockOffsetMs = srvMs - agoraEpochMs();
  }
}

static void processarRespostaHttp(int tipo, int status, const char *resp) {
  pthread_mutex_lock(&gTrava);

  if (tipo == WP_REQ_STATUS) {
    if (resp && status >= 200 && status < 300) {
      gEst.habilitado = jsBool(resp, NULL, "enabled", 0);
      gEst.podeCriar = jsBool(resp, NULL, "can_create", 0);
      atualizarRelogioLocked(resp);
    }
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (tipo == WP_REQ_PUBLICAS) {
    gPublicasCarregando = 0;
    gPublicasSilencioso = 0;
    gPublicasJaCarregou = 1;
    if (resp && status >= 200 && status < 300) {
      gNPublicas = wp_parse_publicas_json(resp, gPublicas, WP_MAX_PUBLICAS);
      atualizarRelogioLocked(resp);
    }
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (tipo == WP_REQ_CHAT_LIST) {
    if (resp && status >= 200 && status < 300 && gEst.ativo) {
      const char *arr = js_array(resp, NULL, "messages");
      const char *p = arr;
      while (p && *p == '{') {
        const char *mfim = js_fim(p);
        WpChatMsg msg;
        if (!mfim) break;
        parseChatMsgObj(p, mfim, gEst.memberId, &msg);
        inserirChatMsgLocked(&msg);
        p = js_prox(mfim);
      }
    }
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (tipo == WP_REQ_CHAT_SEND) {
    if (resp && status >= 200 && status < 300 && gEst.ativo) {
      const char *mobj = jsObjeto(resp, NULL, "message");
      if (mobj) {
        const char *mfim = js_fim(mobj);
        if (mfim) {
          WpChatMsg msg;
          parseChatMsgObj(mobj, mfim, gEst.memberId, &msg);
          msg.mine = 1;
          inserirChatMsgLocked(&msg);
        }
      }
    }
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (tipo == WP_REQ_SAIR || tipo == WP_REQ_ENCERRAR) {
    limparSalaLocked();
    gEst.ocupado = 0;
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (tipo == WP_REQ_CRIAR || tipo == WP_REQ_ENTRAR) {
    gEst.ocupado = 0;
    if (!resp || status == 0) {
      wp_traduzir_erro("network", gEst.erro, sizeof gEst.erro);
      definirAvisoLocked(gEst.erro);
    } else {
      WpEstado novo;
      char errCode[64] = {0};
      memset(&novo, 0, sizeof novo);
      novo.habilitado = gEst.habilitado;
      novo.podeCriar = gEst.podeCriar;
      atualizarRelogioLocked(resp);
      if (wp_parse_snapshot_json(resp, &novo, errCode, sizeof errCode)) {
        fecharWsLocked();
        gEst = novo;
        gEst.erro[0] = 0;
        gWsSolicitado = 1;
        gWsBackoffMs = WP_WS_RETRY_INIT_MS;
        gWsProxTentativaMs = 0;
        dispararChatListLocked();
        if (tipo == WP_REQ_ENTRAR) {
          gCmdMidia = gEst.media;
          gTemCmdMidia = 1;
          if (!gEst.media.isLiveTv && gEst.playback.valid) {
            gCmdPaused = gEst.playback.paused;
            gCmdPosSec = (double)wp_calcular_posicao_esperada_ms(&gEst.playback, agoraServidorMsLocked(), 0) / 1000.0;
            gCmdSeek = 1;
            gTemCmdPlayback = 1;
          }
          definirAvisoLocked("Você entrou na sessão em grupo");
        } else {
          char codFmt[16], aviso[128];
          wp_formatar_codigo(gEst.code, codFmt, sizeof codFmt);
          snprintf(aviso, sizeof aviso, "Sessão iniciada • Código: %s", codFmt);
          definirAvisoLocked(aviso);
        }
      } else {
        wp_traduzir_erro(errCode[0] ? errCode : "network", gEst.erro, sizeof gEst.erro);
        definirAvisoLocked(gEst.erro);
      }
    }
    pthread_mutex_unlock(&gTrava);
    return;
  }

  /* HEARTBEAT / UPDATE / HOST_ONLY / VISIBILITY / REMOVER */
  if (resp && status >= 200 && status < 300 && gEst.ativo) {
    char errCode[64] = {0};
    char prevKey[192], nextKey[192];
    WpEstado snap;
    atualizarRelogioLocked(resp);
    wp_media_key(&gEst.media, prevKey, sizeof prevKey);
    snap = gEst;
    if (wp_parse_snapshot_json(resp, &snap, errCode, sizeof errCode)) {
      snap.conectado = gEst.conectado;
      snap.nChat = gEst.nChat;
      memcpy(snap.chat, gEst.chat, sizeof snap.chat);
      snap.naoLidas = gEst.naoLidas;
      gEst = snap;
      wp_media_key(&gEst.media, nextKey, sizeof nextKey);
      if (!gEst.ehHost && strcmp(prevKey, nextKey) != 0) {
        gCmdMidia = gEst.media;
        gTemCmdMidia = 1;
      }
    } else if (errCode[0]) {
      if (strcmp(errCode, "party_ended") == 0) {
        limparSalaLocked();
        definirAvisoLocked("A sessão em grupo foi encerrada");
      } else if (strcmp(errCode, "removed") == 0 || strcmp(errCode, "not_member") == 0) {
        limparSalaLocked();
        definirAvisoLocked("Você foi removido da sessão em grupo");
      }
    }
  }
  pthread_mutex_unlock(&gTrava);
}

static void *wpHttpWorker(void *u) {
  WpHttpJob *job = (WpHttpJob *)u;
  char authCab[160];
  const char *cab[4];
  int st = 0;
  char *resp = NULL;
  if (!job) return NULL;
  snprintf(authCab, sizeof authCab, "Authorization: Bearer %s", job->tok);
  cab[0] = authCab;
  cab[1] = "Accept: application/json";
  cab[2] = "Cache-Control: no-store";
  cab[3] = NULL;

  if (job->ehPost) {
    resp = rede_postar_st(job->url, 15, cab, job->corpo ? job->corpo : "{}", &st);
  } else {
    resp = rede_baixar_st(job->url, 15, cab, &st);
  }
  processarRespostaHttp(job->tipo, st, resp);
  free(resp);
  free(job->corpo);
  memset(job->tok, 0, sizeof job->tok);
  free(job);
  return NULL;
}

static int dispararHttp(int tipo, int ehPost, const char *caminho, const char *corpoJson) {
  char tok[128];
  const char *base = nuvem_bestcine_url();
  WpHttpJob *job;
  pthread_t th;
  if (!base || !base[0] || !sessao_bc_token_copiar(tok, sizeof tok)) return 0;
  if (strncmp(tok, "bc_", 3) != 0) return 0;

  job = (WpHttpJob *)calloc(1, sizeof *job);
  if (!job) return 0;
  job->tipo = tipo;
  job->ehPost = ehPost;
  snprintf(job->tok, sizeof job->tok, "%s", tok);
  snprintf(job->url, sizeof job->url, "%s%s", base, caminho);
  if (corpoJson) {
    job->corpo = strdup(corpoJson);
    if (!job->corpo) { free(job); return 0; }
  }
  if (pthread_create(&th, NULL, wpHttpWorker, job) == 0) {
    pthread_detach(th);
    return 1;
  }
  free(job->corpo);
  free(job);
  return 0;
}

static void dispararChatListLocked(void) {
  char path[256];
  if (!gEst.ativo || !gEst.id[0]) return;
  garantirDeviceIdLocked();
  snprintf(path, sizeof path, "/api/watch-party/chat/list?party_id=%s&device_id=%s",
           gEst.id, gDeviceId);
  dispararHttp(WP_REQ_CHAT_LIST, 0, path, NULL);
}

/* ===================== WebSocket Handling ===================== */

static void enviarWsJsonLocked(const char *event, const char *payloadRawJson) {
  Jsw w;
  if (!gWs || dws_estado(gWs) != DWS_ABERTO) return;
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "event", event);
  jsw_chave(&w, "payload");
  jsw_bruto(&w, payloadRawJson ? payloadRawJson : "{}");
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) {
    dws_enviar(gWs, jsw_texto_final(&w));
  }
  jsw_livre(&w);
}

static void abrirWsSeNecessarioLocked(unsigned agoraMs) {
  char tok[128], wsUrl[512];
  const char *base;
  const char *hostParte;
  if (!gEst.ativo || !gWsSolicitado || gWs) return;
  if (gWsProxTentativaMs && (int)(agoraMs - gWsProxTentativaMs) < 0) return;

  base = nuvem_bestcine_url();
  if (!base || !base[0] || !sessao_bc_token_copiar(tok, sizeof tok)) return;
  if (strncmp(base, "https://", 8) == 0) hostParte = base + 8;
  else if (strncmp(base, "http://", 7) == 0) hostParte = base + 7;
  else hostParte = base;

  snprintf(wsUrl, sizeof wsUrl, "wss://%s/ws/watch-party?token=%s&party_id=%s&member_id=%s",
           hostParte, tok, gEst.id, gEst.memberId);
  gWs = dws_abrir(wsUrl);
  copiarSeg(gWsPartyId, sizeof gWsPartyId, gEst.id);
  copiarSeg(gWsMemberId, sizeof gWsMemberId, gEst.memberId);
  memset(tok, 0, sizeof tok);
}

static void tratarEventoWsLocked(const char *raw) {
  const char *fim, *pay, *pfim;
  char ev[32] = {0};
  if (!raw || *raw != '{') return;
  fim = js_fim(raw);
  if (!fim) fim = raw + strlen(raw);
  if (!js_texto(raw, fim, "event", ev, sizeof ev) || !ev[0]) return;
  pay = jsObjeto(raw, fim, "payload");
  pfim = pay ? js_fim(pay) : NULL;

  if (strcmp(ev, "state") == 0 && pay && pfim) {
    WpPlayback pb;
    parsePlaybackObj(pay, &pb);
    if (!pb.valid) return;
    if (gEst.hostOnly && pb.memberId[0] && strcmp(pb.memberId, gEst.hostMemberId) != 0) return;
    if (gEst.playback.valid && pb.seq < gEst.playback.seq) return;
    gEst.playback = pb;
    if (!gEst.ehHost && !gEst.media.isLiveTv) {
      gCmdPaused = pb.paused;
      gCmdPosSec = (double)wp_calcular_posicao_esperada_ms(&pb, agoraServidorMsLocked(), 0) / 1000.0;
      gCmdSeek = 1;
      gTemCmdPlayback = 1;
    }
    return;
  }

  if (strcmp(ev, "media") == 0 && pay && pfim) {
    const char *mobj = jsObjeto(pay, pfim, "media");
    WpMedia nextM;
    char aviso[224];
    parseMediaObj(mobj ? mobj : pay, &nextM);
    if (!nextM.metaId[0]) return;
    gEst.media = nextM;
    if (!gEst.ehHost) {
      gCmdMidia = nextM;
      gTemCmdMidia = 1;
      snprintf(aviso, sizeof aviso, "A sessão agora está assistindo a %.120s", nextM.title);
      definirAvisoLocked(aviso);
    }
    return;
  }

  if (strcmp(ev, "chat") == 0 && pay && pfim) {
    WpChatMsg msg;
    parseChatMsgObj(pay, pfim, gEst.memberId, &msg);
    inserirChatMsgLocked(&msg);
    return;
  }

  if (strcmp(ev, "control") == 0 && pay && pfim) {
    int ho = jsBool(pay, pfim, "host_only", gEst.hostOnly);
    gEst.hostOnly = ho;
    if (!gEst.ehHost) {
      definirAvisoLocked(ho ? "Apenas o anfitrião pode controlar a reprodução agora"
                            : "Todos podem controlar a reprodução agora");
    }
    return;
  }

  if (strcmp(ev, "visibility") == 0 && pay && pfim) {
    gEst.isPublic = jsBool(pay, pfim, "is_public", gEst.isPublic);
    return;
  }

  if (strcmp(ev, "member_joined") == 0 && pay && pfim) {
    const char *mobj = jsObjeto(pay, pfim, "member");
    if (mobj) {
      const char *mfim = js_fim(mobj);
      if (mfim) {
        WpMember m;
        int i, existe = 0;
        memset(&m, 0, sizeof m);
        js_texto(mobj, mfim, "id", m.id, sizeof m.id);
        js_texto(mobj, mfim, "display_name", m.displayName, sizeof m.displayName);
        wp_sanitizar_nome_publico(m.displayName, "BestCine", m.displayName, sizeof m.displayName);
        js_texto(mobj, mfim, "avatar_url", m.avatarUrl, sizeof m.avatarUrl);
        js_texto(mobj, mfim, "avatar_color", m.avatarColor, sizeof m.avatarColor);
        copiarSeg(m.status, sizeof m.status, "ready");
        for (i = 0; i < gEst.nMembros; i++) {
          if (strcmp(gEst.membros[i].id, m.id) == 0) { existe = 1; break; }
        }
        if (!existe && m.id[0] && gEst.nMembros < WP_MAX_MEMBROS) {
          gEst.membros[gEst.nMembros++] = m;
          if (strcmp(m.id, gEst.memberId) != 0) {
            char aviso[160];
            snprintf(aviso, sizeof aviso, "%s entrou na sessão em grupo", m.displayName);
            definirAvisoLocked(aviso);
          }
        }
      }
    }
    return;
  }

  if (strcmp(ev, "member_left") == 0 && pay && pfim) {
    char mid[64] = {0}, reason[48] = {0}, newHost[64] = {0};
    int removed = jsBool(pay, pfim, "removed", 0);
    js_texto(pay, pfim, "member_id", mid, sizeof mid);
    js_texto(pay, pfim, "reason", reason, sizeof reason);
    js_texto(pay, pfim, "host_member_id", newHost, sizeof newHost);
    if (mid[0] && strcmp(mid, gEst.memberId) == 0) {
      limparSalaLocked();
      if (strcmp(reason, "apoiador_quality_required") == 0)
        definirAvisoLocked("Você saiu: a qualidade mudou para exclusivo Apoiador");
      else if (strcmp(reason, "apoiador_channel_required") == 0)
        definirAvisoLocked("Você saiu: o anfitrião mudou para canal exclusivo Apoiador");
      else if (removed || strcmp(reason, "removed") == 0)
        definirAvisoLocked("Você foi removido da sessão em grupo");
      else
        definirAvisoLocked("Você saiu da sessão em grupo");
      return;
    }
    if (newHost[0]) {
      copiarSeg(gEst.hostMemberId, sizeof gEst.hostMemberId, newHost);
      gEst.ehHost = (strcmp(gEst.memberId, gEst.hostMemberId) == 0);
    }
    if (mid[0]) {
      int i;
      for (i = 0; i < gEst.nMembros; i++) {
        if (strcmp(gEst.membros[i].id, mid) == 0) {
          char nome[64];
          copiarSeg(nome, sizeof nome, gEst.membros[i].displayName);
          if (i + 1 < gEst.nMembros) {
            memmove(&gEst.membros[i], &gEst.membros[i + 1],
                    sizeof(WpMember) * (size_t)(gEst.nMembros - i - 1));
          }
          gEst.nMembros--;
          {
            char aviso[160];
            snprintf(aviso, sizeof aviso, "%s saiu da sessão em grupo", nome);
            definirAvisoLocked(aviso);
          }
          break;
        }
      }
    }
    return;
  }

  if (strcmp(ev, "ended") == 0) {
    limparSalaLocked();
    definirAvisoLocked("A sessão em grupo foi encerrada");
    return;
  }

  if (strcmp(ev, "state_request") == 0 && gEst.ehHost && gEst.playback.valid && !gEst.media.isLiveTv) {
    Jsw w;
    jsw_iniciar(&w);
    escreverPlaybackJsw(&w, &gEst.playback);
    if (jsw_texto_final(&w)) enviarWsJsonLocked("state", jsw_texto_final(&w));
    jsw_livre(&w);
    return;
  }
}

/* ===================== Ciclo de vida & API pública ===================== */

void wp_iniciar(void) {
  pthread_mutex_lock(&gTrava);
  if (!gIniciado) {
    memset(&gEst, 0, sizeof gEst);
    gEst.hostOnly = 1;
    garantirDeviceIdLocked();
    gIniciado = 1;
  }
  pthread_mutex_unlock(&gTrava);
  wp_atualizar_status();
}

void wp_encerrar(void) {
  pthread_mutex_lock(&gTrava);
  fecharWsLocked();
  gIniciado = 0;
  pthread_mutex_unlock(&gTrava);
}

void wp_atualizar(unsigned agoraMs) {
  int dispararHb = 0;
  int dispararStatus = 0;
  int dispararPersist = 0;
  char hbBody[256] = {0};
  char *persistBody = NULL;

  pthread_mutex_lock(&gTrava);
  if (!gIniciado) {
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (!sessao_bc_ativa()) {
    if (gEst.ativo) limparSalaLocked();
    gEst.habilitado = 0;
    gEst.podeCriar = 0;
    pthread_mutex_unlock(&gTrava);
    return;
  }

  if (gUltimoStatusMs == 0 || (agoraMs - gUltimoStatusMs) >= WP_STATUS_REFRESH_MS) {
    gUltimoStatusMs = agoraMs;
    dispararStatus = 1;
  }

  if (gEst.ativo) {
    abrirWsSeNecessarioLocked(agoraMs);
    if (gWs) {
      int st = dws_estado(gWs);
      if (st == DWS_ABERTO) {
        char *msg;
        if (!gEst.conectado) {
          char mkey[192] = {0};
          Jsw sw;
          gEst.conectado = 1;
          gWsBackoffMs = WP_WS_RETRY_INIT_MS;
          wp_media_key(&gEst.media, mkey, sizeof mkey);
          jsw_iniciar(&sw);
          jsw_obj_ini(&sw);
          jsw_cs(&sw, "member_id", gEst.memberId);
          jsw_cs(&sw, "status", "ready");
          if (mkey[0]) jsw_cs(&sw, "media_key", mkey);
          jsw_obj_fim(&sw);
          if (jsw_texto_final(&sw)) enviarWsJsonLocked("status", jsw_texto_final(&sw));
          jsw_livre(&sw);
          if (!gEst.ehHost && !gEst.media.isLiveTv) {
            enviarWsJsonLocked("state_request", "{}");
          }
          dispararChatListLocked();
        }
        while ((msg = dws_receber(gWs)) != NULL) {
          tratarEventoWsLocked(msg);
          free(msg);
        }
      } else if (st == DWS_CAIU) {
        dws_fechar(gWs);
        gWs = NULL;
        gEst.conectado = 0;
        gWsProxTentativaMs = agoraMs + gWsBackoffMs;
        gWsBackoffMs = (gWsBackoffMs * 2u > WP_WS_RETRY_MAX_MS) ? WP_WS_RETRY_MAX_MS : (gWsBackoffMs * 2u);
      }
    }

    if (gUltimoHeartbeatMs == 0 || (agoraMs - gUltimoHeartbeatMs) >= WP_HEARTBEAT_MS) {
      Jsw w;
      gUltimoHeartbeatMs = agoraMs;
      jsw_iniciar(&w);
      jsw_obj_ini(&w);
      jsw_cs(&w, "party_id", gEst.id);
      jsw_cs(&w, "device_id", gDeviceId);
      jsw_obj_fim(&w);
      if (jsw_texto_final(&w)) {
        copiarSeg(hbBody, sizeof hbBody, jsw_texto_final(&w));
        dispararHb = 1;
      }
      jsw_livre(&w);
    }

    if (gPersistPendente && gEst.ehHost && gEst.playback.valid &&
        (agoraMs - gUltimoPersistMs) >= WP_PERSIST_DEBOUNCE_MS) {
      Jsw w;
      gPersistPendente = 0;
      gUltimoPersistMs = agoraMs;
      jsw_iniciar(&w);
      jsw_obj_ini(&w);
      jsw_cs(&w, "party_id", gEst.id);
      jsw_cs(&w, "device_id", gDeviceId);
      jsw_chave(&w, "playback");
      escreverPlaybackJsw(&w, &gEst.playback);
      jsw_obj_fim(&w);
      if (jsw_texto_final(&w)) {
        persistBody = strdup(jsw_texto_final(&w));
        if (persistBody) dispararPersist = 1;
      }
      jsw_livre(&w);
    }
  }
  pthread_mutex_unlock(&gTrava);

  if (dispararStatus) dispararHttp(WP_REQ_STATUS, 0, "/api/watch-party/status", NULL);
  if (dispararHb) dispararHttp(WP_REQ_HEARTBEAT, 1, "/api/watch-party/heartbeat", hbBody);
  if (dispararPersist && persistBody) {
    dispararHttp(WP_REQ_UPDATE, 1, "/api/watch-party/update", persistBody);
    free(persistBody);
  }
}

void wp_obter_estado(WpEstado *out) {
  if (!out) return;
  pthread_mutex_lock(&gTrava);
  *out = gEst;
  pthread_mutex_unlock(&gTrava);
}

int wp_em_sala(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gEst.ativo;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_eh_host(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gEst.ativo && gEst.ehHost;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_controle_travado(const char *mediaKeyAtual) {
  int r = 0;
  pthread_mutex_lock(&gTrava);
  if (gEst.ativo && !gEst.media.isLiveTv && gEst.hostOnly && !gEst.ehHost) {
    if (!mediaKeyAtual || !mediaKeyAtual[0]) {
      r = 1;
    } else {
      char k[192];
      wp_media_key(&gEst.media, k, sizeof k);
      r = (strcmp(k, mediaKeyAtual) == 0);
    }
  }
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_habilitado(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gEst.habilitado;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_pode_criar(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gEst.habilitado && gEst.podeCriar;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_ocupado(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gEst.ocupado;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_nao_lidas(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gEst.ativo ? gEst.naoLidas : 0;
  pthread_mutex_unlock(&gTrava);
  return r;
}

void wp_marcar_chat_lido(int aberto) {
  pthread_mutex_lock(&gTrava);
  gChatAberto = aberto ? 1 : 0;
  if (aberto) gEst.naoLidas = 0;
  pthread_mutex_unlock(&gTrava);
}

void wp_atualizar_status(void) {
  dispararHttp(WP_REQ_STATUS, 0, "/api/watch-party/status", NULL);
}

static void carregarPublicasInterno(int silencioso) {
  pthread_mutex_lock(&gTrava);
  if (gPublicasCarregando) {
    pthread_mutex_unlock(&gTrava);
    return;
  }
  gPublicasCarregando = 1;
  gPublicasSilencioso = silencioso ? 1 : 0;
  pthread_mutex_unlock(&gTrava);
  if (!dispararHttp(WP_REQ_PUBLICAS, 0, "/api/watch-party/public", NULL)) {
    pthread_mutex_lock(&gTrava);
    gPublicasCarregando = 0;
    gPublicasSilencioso = 0;
    pthread_mutex_unlock(&gTrava);
  }
}

void wp_carregar_publicas(void) {
  carregarPublicasInterno(0);
}

void wp_carregar_publicas_silencioso(void) {
  carregarPublicasInterno(1);
}

int wp_publicas_carregando(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gPublicasCarregando && !gPublicasSilencioso;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_publicas_ja_carregou(void) {
  int r;
  pthread_mutex_lock(&gTrava);
  r = gPublicasJaCarregou;
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_obter_publicas(WpPublicRoom *dst, int max) {
  int n;
  if (!dst || max <= 0) return 0;
  pthread_mutex_lock(&gTrava);
  n = (gNPublicas < max) ? gNPublicas : max;
  if (n > 0) memcpy(dst, gPublicas, sizeof(WpPublicRoom) * (size_t)n);
  pthread_mutex_unlock(&gTrava);
  return n;
}

void wp_criar(const WpMedia *media, long long posMs, int paused, int isPublic) {
  Jsw w;
  char nome[64];
  char nomePerfil[64] = "";
  const char *avatarUrl = NULL;
  const char *avatarCor = NULL;
  int profileIdx = perfis_ativo ? perfis_ativo() : 1;
  const ContaPerfil *pAtivo = perfis_item_ativo ? perfis_item_ativo() : NULL;
  int infantil = (profileIdx > 1 && perfil_infantil_ativo && perfil_infantil_ativo()) ? 1 : 0;
  char *body = NULL;
  if (!media || !media->metaId[0]) return;
  if (profileIdx < 1 || profileIdx > 6) profileIdx = 1;
  wp_sanitizar_nome_publico(sessao_bc_nome(), "BestCine", nome, sizeof nome);
  if (pAtivo) {
    if (pAtivo->nome[0]) wp_sanitizar_nome_publico(pAtivo->nome, "", nomePerfil, sizeof nomePerfil);
    if (pAtivo->corHex[0]) avatarCor = pAtivo->corHex;
    if (profileIdx > 1) {
      if (strncmp(pAtivo->avatarUrl, "https://", 8) == 0 || strncmp(pAtivo->avatarUrl, "http://", 7) == 0) {
        avatarUrl = pAtivo->avatarUrl;
      }
    }
  }
  if (profileIdx <= 1 && sessao_bc_avatar() && strncmp(sessao_bc_avatar(), "https://", 8) == 0) {
    avatarUrl = sessao_bc_avatar();
  }

  pthread_mutex_lock(&gTrava);
  garantirDeviceIdLocked();
  gEst.ocupado = 1;
  gEst.erro[0] = 0;

  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_cs(&w, "display_name", nome);
  jsw_ci(&w, "profile_index", profileIdx);
  if (nomePerfil[0]) jsw_cs(&w, "profile_name", nomePerfil);
  if (avatarUrl) jsw_cs(&w, "avatar_url", avatarUrl);
  if (avatarCor) jsw_cs(&w, "avatar_color", avatarCor);
  if (infantil) jsw_cb(&w, "parental_restricted", 1);
  jsw_cb(&w, "is_public", isPublic ? 1 : 0);
  jsw_chave(&w, "media");
  escreverMediaJsw(&w, media);
  if (!wp_media_eh_tv(media)) {
    WpPlayback pb;
    memset(&pb, 0, sizeof pb);
    pb.seq = 1;
    pb.paused = paused ? 1 : 0;
    pb.positionMs = posMs > 0 ? posMs : 0;
    pb.rate = 1.0f;
    pb.atMs = agoraServidorMsLocked();
    wp_media_key(media, pb.mediaKey, sizeof pb.mediaKey);
    jsw_chave(&w, "playback");
    escreverPlaybackJsw(&w, &pb);
  }
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);

  if (!body || !dispararHttp(WP_REQ_CRIAR, 1, "/api/watch-party/create", body)) {
    pthread_mutex_lock(&gTrava);
    gEst.ocupado = 0;
    wp_traduzir_erro("sign_in_required", gEst.erro, sizeof gEst.erro);
    pthread_mutex_unlock(&gTrava);
  }
  free(body);
}

void wp_entrar(const char *codigo) {
  char norm[16], nome[64];
  char nomePerfil[64] = "";
  const char *avatarUrl = NULL;
  const char *avatarCor = NULL;
  int profileIdx = perfis_ativo ? perfis_ativo() : 1;
  const ContaPerfil *pAtivo = perfis_item_ativo ? perfis_item_ativo() : NULL;
  int infantil = (profileIdx > 1 && perfil_infantil_ativo && perfil_infantil_ativo()) ? 1 : 0;
  char *body = NULL;
  Jsw w;
  wp_normalizar_codigo(codigo, norm, sizeof norm);
  if (strlen(norm) != WP_COD_TAM) {
    pthread_mutex_lock(&gTrava);
    copiarSeg(gEst.erro, sizeof gEst.erro, "Digite um código válido de 6 caracteres.");
    definirAvisoLocked(gEst.erro);
    pthread_mutex_unlock(&gTrava);
    return;
  }
  if (profileIdx < 1 || profileIdx > 6) profileIdx = 1;
  wp_sanitizar_nome_publico(sessao_bc_nome(), "BestCine", nome, sizeof nome);
  if (pAtivo) {
    if (pAtivo->nome[0]) wp_sanitizar_nome_publico(pAtivo->nome, "", nomePerfil, sizeof nomePerfil);
    if (pAtivo->corHex[0]) avatarCor = pAtivo->corHex;
    if (profileIdx > 1) {
      if (strncmp(pAtivo->avatarUrl, "https://", 8) == 0 || strncmp(pAtivo->avatarUrl, "http://", 7) == 0) {
        avatarUrl = pAtivo->avatarUrl;
      }
    }
  }
  if (profileIdx <= 1 && sessao_bc_avatar() && strncmp(sessao_bc_avatar(), "https://", 8) == 0) {
    avatarUrl = sessao_bc_avatar();
  }

  pthread_mutex_lock(&gTrava);
  garantirDeviceIdLocked();
  gEst.ocupado = 1;
  gEst.erro[0] = 0;
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "code", norm);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_cs(&w, "display_name", nome);
  jsw_ci(&w, "profile_index", profileIdx);
  if (nomePerfil[0]) jsw_cs(&w, "profile_name", nomePerfil);
  if (avatarUrl) jsw_cs(&w, "avatar_url", avatarUrl);
  if (avatarCor) jsw_cs(&w, "avatar_color", avatarCor);
  if (infantil) jsw_cb(&w, "parental_restricted", 1);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);

  if (!body || !dispararHttp(WP_REQ_ENTRAR, 1, "/api/watch-party/join", body)) {
    pthread_mutex_lock(&gTrava);
    gEst.ocupado = 0;
    wp_traduzir_erro("sign_in_required", gEst.erro, sizeof gEst.erro);
    pthread_mutex_unlock(&gTrava);
  }
  free(body);
}

void wp_sair(void) {
  char *body = NULL;
  Jsw w;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo) { pthread_mutex_unlock(&gTrava); return; }
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  limparSalaLocked();
  definirAvisoLocked("Você saiu da sessão em grupo");
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_SAIR, 1, "/api/watch-party/leave", body);
    free(body);
  }
}

void wp_encerrar_sala(void) {
  char *body = NULL;
  Jsw w;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || !gEst.ehHost) { pthread_mutex_unlock(&gTrava); return; }
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  limparSalaLocked();
  definirAvisoLocked("Sessão encerrada para todos");
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_ENCERRAR, 1, "/api/watch-party/end", body);
    free(body);
  }
}

void wp_definir_host_only(int hostOnly) {
  char *body = NULL;
  Jsw w;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || !gEst.ehHost) { pthread_mutex_unlock(&gTrava); return; }
  gEst.hostOnly = hostOnly ? 1 : 0;
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_cb(&w, "host_only", gEst.hostOnly);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_HOST_ONLY, 1, "/api/watch-party/host-only", body);
    free(body);
  }
}

void wp_definir_publica(int isPublic) {
  char *body = NULL;
  Jsw w;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || !gEst.ehHost) { pthread_mutex_unlock(&gTrava); return; }
  gEst.isPublic = isPublic ? 1 : 0;
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_cb(&w, "is_public", gEst.isPublic);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  definirAvisoLocked(gEst.isPublic ? "Sala agora está Pública na aba Party"
                                   : "Sala agora está Privada");
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_VISIBILITY, 1, "/api/watch-party/visibility", body);
    free(body);
  }
}

void wp_remover_membro(const char *memberId) {
  char *body = NULL;
  Jsw w;
  if (!memberId || !memberId[0]) return;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || !gEst.ehHost || strcmp(memberId, gEst.memberId) == 0) {
    pthread_mutex_unlock(&gTrava);
    return;
  }
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_cs(&w, "member_id", memberId);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_REMOVER, 1, "/api/watch-party/remove-member", body);
    free(body);
  }
}

void wp_enviar_chat(const char *texto) {
  char limpo[408];
  char clientId[48];
  char *body = NULL;
  Jsw w;
  size_t len;
  if (!texto) return;
  while (*texto == ' ' || *texto == '\t' || *texto == '\r' || *texto == '\n') texto++;
  copiarSeg(limpo, sizeof limpo, texto);
  len = strlen(limpo);
  while (len > 0 && (limpo[len - 1] == ' ' || limpo[len - 1] == '\r' || limpo[len - 1] == '\n')) {
    limpo[--len] = 0;
  }
  if (!limpo[0]) return;

  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo) { pthread_mutex_unlock(&gTrava); return; }
  snprintf(clientId, sizeof clientId, "tv_%lld_%d", agoraEpochMs(), gEst.nChat + 1);
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_cs(&w, "body", limpo);
  jsw_cs(&w, "client_id", clientId);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_CHAT_SEND, 1, "/api/watch-party/chat/send", body);
    free(body);
  }
}

void wp_publicar_playback(int paused, long long posMs, float rate) {
  Jsw w;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || gEst.media.isLiveTv) { pthread_mutex_unlock(&gTrava); return; }
  if (gEst.hostOnly && !gEst.ehHost) { pthread_mutex_unlock(&gTrava); return; }

  gEst.playback.seq = (gEst.playback.valid ? gEst.playback.seq : 0) + 1;
  copiarSeg(gEst.playback.memberId, sizeof gEst.playback.memberId, gEst.memberId);
  gEst.playback.paused = paused ? 1 : 0;
  gEst.playback.positionMs = posMs > 0 ? posMs : 0;
  gEst.playback.rate = (rate >= 0.25f && rate <= 4.0f) ? rate : 1.0f;
  gEst.playback.atMs = agoraServidorMsLocked();
  wp_media_key(&gEst.media, gEst.playback.mediaKey, sizeof gEst.playback.mediaKey);
  gEst.playback.waiting = 0;
  gEst.playback.valid = 1;

  jsw_iniciar(&w);
  escreverPlaybackJsw(&w, &gEst.playback);
  if (jsw_texto_final(&w)) enviarWsJsonLocked("state", jsw_texto_final(&w));
  jsw_livre(&w);

  gPersistPendente = 1;
  pthread_mutex_unlock(&gTrava);
}

void wp_publicar_midia(const WpMedia *media, long long posMs) {
  char *body = NULL;
  Jsw w;
  char prevKey[192], nextKey[192];
  if (!media || !media->metaId[0]) return;

  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || !gEst.ehHost) { pthread_mutex_unlock(&gTrava); return; }
  wp_media_key(&gEst.media, prevKey, sizeof prevKey);
  wp_media_key(media, nextKey, sizeof nextKey);
  if (strcmp(prevKey, nextKey) == 0 && strcmp(gEst.media.title, media->title) == 0) {
    pthread_mutex_unlock(&gTrava);
    return;
  }

  gEst.media = *media;
  gEst.media.isLiveTv = wp_media_eh_tv(&gEst.media);
  if (!gEst.media.isLiveTv) {
    gEst.playback.seq = (gEst.playback.valid ? gEst.playback.seq : 0) + 1;
    copiarSeg(gEst.playback.memberId, sizeof gEst.playback.memberId, gEst.memberId);
    gEst.playback.paused = 0;
    gEst.playback.positionMs = posMs > 0 ? posMs : 0;
    gEst.playback.rate = 1.0f;
    gEst.playback.atMs = agoraServidorMsLocked();
    copiarSeg(gEst.playback.mediaKey, sizeof gEst.playback.mediaKey, nextKey);
    gEst.playback.waiting = 0;
    gEst.playback.valid = 1;
  }

  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "party_id", gEst.id);
  jsw_cs(&w, "device_id", gDeviceId);
  jsw_chave(&w, "media");
  escreverMediaJsw(&w, &gEst.media);
  if (!gEst.media.isLiveTv) {
    jsw_chave(&w, "playback");
    escreverPlaybackJsw(&w, &gEst.playback);
  }
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) body = strdup(jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);

  if (body) {
    dispararHttp(WP_REQ_UPDATE, 1, "/api/watch-party/update", body);
    free(body);
  }
}

void wp_sincronizar_agora(int pausedAtual, long long posMsAtual, float rateAtual) {
  int ehHost = 0;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || gEst.media.isLiveTv) { pthread_mutex_unlock(&gTrava); return; }
  ehHost = gEst.ehHost;
  if (!ehHost) {
    enviarWsJsonLocked("state_request", "{}");
    if (gEst.playback.valid) {
      gCmdPaused = gEst.playback.paused;
      gCmdPosSec = (double)wp_calcular_posicao_esperada_ms(&gEst.playback, agoraServidorMsLocked(), 0) / 1000.0;
      gCmdSeek = 1;
      gTemCmdPlayback = 1;
    }
    definirAvisoLocked("Sincronizado com a sessão");
  }
  pthread_mutex_unlock(&gTrava);

  if (ehHost) {
    wp_publicar_playback(pausedAtual, posMsAtual, rateAtual);
    pthread_mutex_lock(&gTrava);
    definirAvisoLocked("Sincronização enviada para a sala");
    pthread_mutex_unlock(&gTrava);
  }
}

void wp_reportar_status_local(const char *status, const char *mediaKey) {
  Jsw w;
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || !gWs || dws_estado(gWs) != DWS_ABERTO) {
    pthread_mutex_unlock(&gTrava);
    return;
  }
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "status", status ? status : "ready");
  if (mediaKey && mediaKey[0]) jsw_cs(&w, "media_key", mediaKey);
  jsw_obj_fim(&w);
  if (jsw_texto_final(&w)) enviarWsJsonLocked("status", jsw_texto_final(&w));
  jsw_livre(&w);
  pthread_mutex_unlock(&gTrava);
}

void wp_verificar_deriva(const char *mediaKeyAtual, int isLiveTv, int tocandoAtual,
                         double posAtualSec, double duracaoSec, unsigned agoraMs) {
  pthread_mutex_lock(&gTrava);
  if (!gEst.ativo || gEst.ehHost || isLiveTv || gEst.media.isLiveTv || !gEst.playback.valid) {
    pthread_mutex_unlock(&gTrava);
    return;
  }
  if ((agoraMs - gUltimaDerivaMs) < WP_DERIVA_CHECK_MS) {
    pthread_mutex_unlock(&gTrava);
    return;
  }
  gUltimaDerivaMs = agoraMs;

  if (mediaKeyAtual && mediaKeyAtual[0]) {
    char roomKey[192];
    wp_media_key(&gEst.media, roomKey, sizeof roomKey);
    if (strcmp(roomKey, mediaKeyAtual) != 0) {
      pthread_mutex_unlock(&gTrava);
      return;
    }
  }

  {
    long long durMs = (duracaoSec > 0.5) ? (long long)(duracaoSec * 1000.0) : 0;
    long long esperadoMs = wp_calcular_posicao_esperada_ms(&gEst.playback, agoraServidorMsLocked(), durMs);
    long long atualMs = (posAtualSec > 0.0) ? (long long)(posAtualSec * 1000.0) : 0;
    long long diffMs = esperadoMs - atualMs;
    if (diffMs < 0) diffMs = -diffMs;
    int precisaPausa = (gEst.playback.paused != (!tocandoAtual));
    int precisaSeek = (diffMs >= WP_DERIVA_SEEK_MS);
    if (precisaPausa || precisaSeek) {
      gCmdPaused = gEst.playback.paused;
      gCmdPosSec = (double)esperadoMs / 1000.0;
      gCmdSeek = precisaSeek;
      gTemCmdPlayback = 1;
    }
  }
  pthread_mutex_unlock(&gTrava);
}

int wp_retirar_comando_midia(WpMedia *out) {
  int r = 0;
  pthread_mutex_lock(&gTrava);
  if (gTemCmdMidia && out) {
    *out = gCmdMidia;
    gTemCmdMidia = 0;
    r = 1;
  }
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_retirar_comando_playback(int *outPaused, double *outPosSec, int *outSeek) {
  int r = 0;
  pthread_mutex_lock(&gTrava);
  if (gTemCmdPlayback) {
    if (outPaused) *outPaused = gCmdPaused;
    if (outPosSec) *outPosSec = gCmdPosSec;
    if (outSeek)   *outSeek   = gCmdSeek;
    gTemCmdPlayback = 0;
    r = 1;
  }
  pthread_mutex_unlock(&gTrava);
  return r;
}

int wp_retirar_aviso(char *dst, size_t tam) {
  int r = 0;
  pthread_mutex_lock(&gTrava);
  if (gTemAviso && dst && tam > 0) {
    copiarSeg(dst, tam, gAviso);
    gTemAviso = 0;
    r = 1;
  }
  pthread_mutex_unlock(&gTrava);
  return r;
}

/* ===================== Seleção automática da fonte do anfitrião ===================== */

static int detectarIdiomaTexto(const char *txt) {
  /* 1 = Legendado, 2 = Dublado/Dual, 0 = Indefinido */
  if (!txt || !txt[0]) return 0;
  if (contemIcase(txt, "legendado") || contemIcase(txt, "subtitulado") || contemIcase(txt, "leg pt"))
    return 1;
  if (contemIcase(txt, "dublado") || contemIcase(txt, "dual") || contemIcase(txt, "nacional") ||
      contemIcase(txt, "pt-br") || contemIcase(txt, "ptbr"))
    return 2;
  return 0;
}

static int detectarAlturaTexto(const char *txt) {
  if (!txt || !txt[0]) return 0;
  if (contemIcase(txt, "4k") || contemIcase(txt, "2160")) return 2160;
  if (contemIcase(txt, "1080")) return 1080;
  if (contemIcase(txt, "720"))  return 720;
  if (contemIcase(txt, "480"))  return 480;
  return 0;
}

int wp_escolher_indice_fonte(const WpMedia *alvo) {
  int n = stream_n();
  int i, melhorIdx = -1, melhorPontos = -1;
  int alvoIdioma, alvoAltura;
  if (n <= 0) return -1;
  if (!alvo) return 0;

  alvoIdioma = detectarIdiomaTexto(alvo->sourceName);
  if (!alvoIdioma) alvoIdioma = detectarIdiomaTexto(alvo->sourceFilename);
  alvoAltura = detectarAlturaTexto(alvo->sourceName);
  if (!alvoAltura) alvoAltura = detectarAlturaTexto(alvo->sourceFilename);

  for (i = 0; i < n; i++) {
    const Stream *s = stream_item(i);
    int pts = 0;
    int sIdioma, sAltura;
    if (!s || !s->url[0]) continue;

    /* 1. Match exato por infoHash / filename / bingeGroup */
    if (alvo->sourceInfoHash[0] && s->infoHash[0] &&
        contemIcase(s->infoHash, alvo->sourceInfoHash)) {
      pts += 1000;
    }
    if (alvo->sourceFilename[0] && s->arquivo[0] &&
        contemIcase(s->arquivo, alvo->sourceFilename)) {
      pts += 600;
    }
    if (alvo->sourceBingeGroup[0] && s->bingeGroup[0] &&
        strcmp(s->bingeGroup, alvo->sourceBingeGroup) == 0) {
      pts += 400;
    }

    /* 2. Match rigoroso de idioma (nunca trocar Dublado <-> Legendado quando informado) */
    sIdioma = detectarIdiomaTexto(s->rotulo);
    if (!sIdioma) sIdioma = detectarIdiomaTexto(s->descricao);
    if (alvoIdioma != 0 && sIdioma != 0) {
      if (alvoIdioma == sIdioma) pts += 250;
      else pts -= 400;
    }

    /* 3. Proximidade de resolucao (cascata 4K -> 1080p -> 720p -> 480p) */
    sAltura = s->altura > 0 ? s->altura : detectarAlturaTexto(s->rotulo);
    if (alvoAltura > 0 && sAltura > 0) {
      if (sAltura == alvoAltura) pts += 120;
      else if (sAltura < alvoAltura) pts += 60 - (alvoAltura - sAltura) / 100;
      else pts += 30;
    }

    if (pts > melhorPontos) {
      melhorPontos = pts;
      melhorIdx = i;
    }
  }
  return (melhorIdx >= 0) ? melhorIdx : 0;
}

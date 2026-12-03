// Jogos de hoje no BestCine TV (cliente direto FutebolnaTV + fallback ESPN).
// Incluido por src/guia.c antes de src/guia_bestcine.inc.

#define BC_JOGOS_MAX        260
#define BC_JOGOS_FUT_MAX    (BC_JOGOS_MAX - 60)
#define BC_JOGO_CANAIS_MAX    8
#define BC_JOGOS_TTL_S      300

enum {
  BC_JOGO_BREVE = 0,
  BC_JOGO_VIVO  = 1,
  BC_JOGO_FIM   = 2
};

enum {
  BC_JOGOS_FONTE_FNT     = 0,
  BC_JOGOS_FONTE_ESPN    = 1,
  BC_JOGOS_FONTE_HIBRIDO = 2
};

enum {
  BC_ESPORTE_FUTEBOL = 0,
  BC_ESPORTE_BASQUETE = 1,
  BC_ESPORTE_TENIS = 2,
  BC_ESPORTE_NFL = 3,
  BC_ESPORTE_AUTOMOBILISMO = 4,
  BC_ESPORTE_LUTAS = 5,
  BC_ESPORTE_N = 6
};

static const char *bcEsporteNome(int esp) {
  switch (esp) {
    case BC_ESPORTE_BASQUETE:      return "Basquete";
    case BC_ESPORTE_TENIS:         return "T\xc3\xaanis";
    case BC_ESPORTE_NFL:           return "Futebol Am.";
    case BC_ESPORTE_AUTOMOBILISMO: return "F\xc3\xb3rmula 1";
    case BC_ESPORTE_LUTAS:         return "UFC / MMA";
    default:                       return "Futebol";
  }
}

typedef struct {
  char liga[80];
  char ligaLogo[256];
  char casa[64];
  char fora[64];
  char casaLogo[256];
  char foraLogo[256];
  char casaPlacar[16];
  char foraPlacar[16];
  char hora[16];
  char status[24];
  int  estado;
  int  esporte;
  long long inicioMs;
  int  nCanais;
  char canais[BC_JOGO_CANAIS_MAX][64];
} BcJogo;

static pthread_mutex_t bcJogosMu = PTHREAD_MUTEX_INITIALIZER;
static BcJogo bcJogosStag[BC_JOGOS_MAX];
static int    bcJogosStagN;
static int    bcJogosStagFonte;
static int    bcJogosStagPronto;
static int    bcJogosStagFalhou;
static int    bcJogosCarregando;
static time_t bcJogosCacheEm;
static unsigned bcJogosGeracao;

static BcJogo bcJogosPub[BC_JOGOS_MAX];
static int    bcJogosPubN;
static int    bcJogosPubFonte;
static int    bcJogosPubPronto;
static int    bcJogosPubFalhou;
static int    bcJogosPubCarregando;
static unsigned bcJogosPubGer;

static void bcJogoFormatarHoraBrt(long long secUtc, char *dst, size_t cap) {
  long long brtSec, totalMin;
  int hh, mm;
  if (!cap) return;
  dst[0] = 0;
  if (secUtc <= 0) return;
  brtSec = secUtc - 3LL * 3600LL;
  totalMin = ((brtSec / 60LL) % 1440LL + 1440LL) % 1440LL;
  hh = (int)(totalMin / 60LL);
  mm = (int)(totalMin % 60LL);
  snprintf(dst, cap, "%02d:%02d", hh, mm);
}

static const char *bcJogoEntre(const char *ini, const char *fim, const char *abre, const char *fecha, size_t *outLen) {
  const char *p, *q;
  size_t la = strlen(abre), lf = strlen(fecha);
  if (!ini || !fim || ini >= fim) return NULL;
  p = ini;
  while (p + la <= fim) {
    if (!memcmp(p, abre, la)) {
      p += la;
      q = p;
      while (q + lf <= fim) {
        if (!memcmp(q, fecha, lf)) {
          if (outLen) *outLen = (size_t)(q - p);
          return p;
        }
        q++;
      }
      return NULL;
    }
    p++;
  }
  return NULL;
}

static void bcJogoTextoLimpo(const char *src, size_t n, char *dst, size_t cap) {
  size_t i = 0, w = 0;
  int inTag = 0, espaco = 1;
  if (!cap) return;
  dst[0] = 0;
  if (!src || !n) return;
  while (i < n && w + 1 < cap) {
    unsigned char c = (unsigned char)src[i];
    if (c == '<') { inTag = 1; i++; continue; }
    if (c == '>') { inTag = 0; i++; continue; }
    if (inTag) { i++; continue; }
    if (c == '&') {
      if (i + 5 <= n && !memcmp(src + i, "&amp;", 5))       { dst[w++] = '&'; i += 5; espaco = 0; continue; }
      if (i + 6 <= n && !memcmp(src + i, "&quot;", 6))      { dst[w++] = '"'; i += 6; espaco = 0; continue; }
      if (i + 5 <= n && !memcmp(src + i, "&#39;", 5))       { dst[w++] = '\''; i += 5; espaco = 0; continue; }
      if (i + 6 <= n && !memcmp(src + i, "&#039;", 6))      { dst[w++] = '\''; i += 6; espaco = 0; continue; }
      if (i + 4 <= n && !memcmp(src + i, "&lt;", 4))        { dst[w++] = '<'; i += 4; espaco = 0; continue; }
      if (i + 4 <= n && !memcmp(src + i, "&gt;", 4))        { dst[w++] = '>'; i += 4; espaco = 0; continue; }
      if (i + 6 <= n && !memcmp(src + i, "&nbsp;", 6))      { if (!espaco) { dst[w++] = ' '; espaco = 1; } i += 6; continue; }
    }
    if (c <= ' ') {
      if (!espaco) { dst[w++] = ' '; espaco = 1; }
      i++;
      continue;
    }
    dst[w++] = (char)c;
    espaco = 0;
    i++;
  }
  while (w > 0 && dst[w - 1] == ' ') w--;
  dst[w] = 0;
}

static void bcJogoAttr(const char *ini, const char *fim, const char *nome, char *dst, size_t cap) {
  char pat[64];
  size_t len = 0;
  const char *v;
  if (!cap) return;
  dst[0] = 0;
  snprintf(pat, sizeof pat, "%s=\"", nome);
  v = bcJogoEntre(ini, fim, pat, "\"", &len);
  if (v) bcJogoTextoLimpo(v, len, dst, cap);
}

static void bcJogoFirstImgSrc(const char *ini, const char *fim, char *dst, size_t cap) {
  const char *p = ini;
  if (!cap) return;
  dst[0] = 0;
  while (p + 4 < fim) {
    if (!memcmp(p, "<img", 4)) {
      bcJogoAttr(p, fim, "src", dst, cap);
      if (strncmp(dst, "http", 4) != 0) dst[0] = 0;
      return;
    }
    p++;
  }
}

static int bcJogoStrCaseEqAscii(const char *a, const char *b) {
  while (*a && *b) {
    unsigned char ca = (unsigned char)*a++;
    unsigned char cb = (unsigned char)*b++;
    if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca + ('a' - 'A'));
    if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb + ('a' - 'A'));
    if (ca != cb) return 0;
  }
  return *a == 0 && *b == 0;
}

static void bcJogoFormatarNomeCanal(const char *raw, char *dst, size_t cap) {
  static const char *const MAIUSC[] = {
    "ESPN", "TNT", "HBO", "SBT", "TV", "GE", "CNN", "DAZN",
    "UFC", "NBA", "TV5", "RTP", "N1", "FC", "PPV", "BR"
  };
  static const struct { const char *k, *v; } ESP[] = {
    { "sportv", "SporTV" },
    { "youtube", "YouTube" },
    { "cazetv", "Caz\xc3\xa9TV" },
    { "caz\xc3\xa9tv", "Caz\xc3\xa9TV" },
    { "onefootball", "OneFootball" },
    { "bandsports", "BandSports" },
    { "xsports", "XSports" }
  };
  char buf[96];
  size_t out = 0, i = 0;
  if (!cap) return;
  dst[0] = 0;
  snprintf(buf, sizeof buf, "%s", raw ? raw : "");
  while (buf[i] && out + 1 < cap) {
    char tok[48];
    size_t tl = 0;
    const char *esp = NULL;
    int ma = 0, temDig = 0;
    while (buf[i] == ' ' || buf[i] == '\t') i++;
    if (!buf[i]) break;
    while (buf[i] && buf[i] != ' ' && buf[i] != '\t' && tl + 1 < sizeof tok) {
      if (buf[i] >= '0' && buf[i] <= '9') temDig = 1;
      tok[tl++] = buf[i++];
    }
    tok[tl] = 0;
    while (buf[i] && buf[i] != ' ' && buf[i] != '\t') i++;

    for (size_t k = 0; k < sizeof ESP / sizeof ESP[0]; k++) {
      if (bcJogoStrCaseEqAscii(tok, ESP[k].k)) { esp = ESP[k].v; break; }
    }
    if (out > 0 && out + 1 < cap) dst[out++] = ' ';
    if (esp) {
      snprintf(dst + out, cap - out, "%s", esp);
      out += strlen(dst + out);
      continue;
    }
    for (size_t k = 0; k < sizeof MAIUSC / sizeof MAIUSC[0]; k++) {
      if (bcJogoStrCaseEqAscii(tok, MAIUSC[k])) { ma = 1; break; }
    }
    if (!ma && temDig && tl <= 3) ma = 1;
    if (ma) {
      for (size_t j = 0; j < tl && out + 1 < cap; j++) {
        unsigned char c = (unsigned char)tok[j];
        dst[out++] = (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : (char)c;
      }
      dst[out] = 0;
    } else {
      for (size_t j = 0; j < tl && out + 1 < cap; j++) {
        unsigned char c = (unsigned char)tok[j];
        if (j == 0 && c >= 'a' && c <= 'z') dst[out++] = (char)(c - ('a' - 'A'));
        else if (j > 0 && c >= 'A' && c <= 'Z') dst[out++] = (char)(c + ('a' - 'A'));
        else dst[out++] = (char)c;
      }
      dst[out] = 0;
    }
  }
}

static int bcJogoParseFnt(const char *html, BcJogo *out, int maxN) {
  const char *p = html;
  int n = 0;
  if (!html || !out || maxN <= 0) return 0;
  while ((p = strstr(p, "<article class=\"match")) != NULL && n < maxN) {
    const char *artFim = strstr(p, "</article>");
    const char *head, *timeB, *teams, *chSec, *tp;
    size_t len = 0;
    char tsBuf[32], stBuf[24], strong[32], small[32];
    long long tsSec = 0;
    BcJogo j;
    if (!artFim) artFim = p + strlen(p);
    memset(&j, 0, sizeof j);

    bcJogoAttr(p, artFim, "data-ts", tsBuf, sizeof tsBuf);
    tsSec = strtoll(tsBuf, NULL, 10);
    if (tsSec <= 0) { p = artFim; continue; }
    j.inicioMs = tsSec * 1000LL;

    bcJogoAttr(p, artFim, "data-status", stBuf, sizeof stBuf);
    if (!strcmp(stBuf, "live")) j.estado = BC_JOGO_VIVO;
    else if (!strcmp(stBuf, "final") || !strcmp(stBuf, "finished") || !strcmp(stBuf, "ft")) j.estado = BC_JOGO_FIM;
    else j.estado = BC_JOGO_BREVE;

    head = bcJogoEntre(p, artFim, "class=\"m-head\">", "</div>", &len);
    if (head) {
      size_t ll = 0;
      const char *b = bcJogoEntre(head, head + len, "<b>", "</b>", &ll);
      if (b) bcJogoTextoLimpo(b, ll, j.liga, sizeof j.liga);
      bcJogoFirstImgSrc(head, head + len, j.ligaLogo, sizeof j.ligaLogo);
    }
    if (!j.liga[0]) snprintf(j.liga, sizeof j.liga, "Futebol");

    strong[0] = small[0] = 0;
    timeB = bcJogoEntre(p, artFim, "class=\"m-time\">", "</div>", &len);
    if (timeB) {
      size_t sl = 0;
      const char *s1 = bcJogoEntre(timeB, timeB + len, "<strong>", "</strong>", &sl);
      if (s1) bcJogoTextoLimpo(s1, sl, strong, sizeof strong);
      const char *s2 = bcJogoEntre(timeB, timeB + len, "<small>", "</small>", &sl);
      if (s2) bcJogoTextoLimpo(s2, sl, small, sizeof small);
    }
    if (j.estado == BC_JOGO_VIVO) {
      snprintf(j.status, sizeof j.status, "%s",
               bcJogoStrCaseEqAscii(strong, "INT") ? "Intervalo" : (strong[0] ? strong : "AO VIVO"));
      snprintf(j.hora, sizeof j.hora, "%s", small);
      if (!j.hora[0]) bcJogoFormatarHoraBrt(tsSec, j.hora, sizeof j.hora);
    } else if (j.estado == BC_JOGO_FIM) {
      snprintf(j.status, sizeof j.status, "%s", small[0] ? small : (strong[0] ? strong : "FIM"));
      snprintf(j.hora, sizeof j.hora, "%s", strong);
      if (!j.hora[0]) bcJogoFormatarHoraBrt(tsSec, j.hora, sizeof j.hora);
    } else {
      j.status[0] = 0;
      if (strong[0]) snprintf(j.hora, sizeof j.hora, "%s", strong);
      else bcJogoFormatarHoraBrt(tsSec, j.hora, sizeof j.hora);
    }

    teams = bcJogoEntre(p, artFim, "class=\"m-teams\">", "class=\"m-channels", &len);
    if (!teams) {
      teams = strstr(p, "class=\"m-teams\">");
      len = (teams && teams < artFim) ? (size_t)(artFim - teams) : 0;
    }
    if (teams && len > 0) {
      const char *tend = teams + len;
      int ti = 0;
      tp = teams;
      while (tp < tend && ti < 2) {
        const char *mteam = NULL;
        const char *mnext = NULL;
        for (const char *scan = tp; scan + 13 <= tend; scan++) {
          if (!memcmp(scan, "class=\"m-team", 13)) { mteam = scan + 13; break; }
        }
        if (!mteam) break;
        mnext = tend;
        for (const char *scan = mteam; scan + 13 <= tend; scan++) {
          if (!memcmp(scan, "class=\"m-team", 13)) { mnext = scan; break; }
        }
        {
          size_t nl = 0, pl = 0;
          const char *nm = bcJogoEntre(mteam, mnext, "class=\"m-name\">", "</span>", &nl);
          const char *sc = bcJogoEntre(mteam, mnext, "class=\"m-score\">", "</span>", &pl);
          char nomeBuf[64], logoBuf[256], placBuf[16];
          nomeBuf[0] = logoBuf[0] = placBuf[0] = 0;
          if (nm) bcJogoTextoLimpo(nm, nl, nomeBuf, sizeof nomeBuf);
          bcJogoFirstImgSrc(mteam, mnext, logoBuf, sizeof logoBuf);
          if (sc) bcJogoTextoLimpo(sc, pl, placBuf, sizeof placBuf);
          if (nomeBuf[0]) {
            if (ti == 0) {
              snprintf(j.casa, sizeof j.casa, "%s", nomeBuf);
              snprintf(j.casaLogo, sizeof j.casaLogo, "%s", logoBuf);
              snprintf(j.casaPlacar, sizeof j.casaPlacar, "%s", placBuf);
            } else {
              snprintf(j.fora, sizeof j.fora, "%s", nomeBuf);
              snprintf(j.foraLogo, sizeof j.foraLogo, "%s", logoBuf);
              snprintf(j.foraPlacar, sizeof j.foraPlacar, "%s", placBuf);
            }
            ti++;
          }
        }
        tp = mnext;
      }
    }

    chSec = strstr(p, "class=\"m-channels");
    if (chSec && chSec < artFim) {
      const char *cp = chSec;
      while (cp < artFim && j.nCanais < BC_JOGO_CANAIS_MAX) {
        const char *sp = strstr(cp, "<span");
        const char *spFim;
        size_t bl = 0, el = 0;
        const char *bb, *eb;
        char bRaw[48], bFmt[48], eRaw[48], eFmt[48], finalNome[64];
        int dup = 0;
        if (!sp || sp >= artFim) break;
        spFim = strstr(sp, "</span>");
        if (!spFim || spFim > artFim) spFim = artFim;
        bRaw[0] = eRaw[0] = 0;
        bb = bcJogoEntre(sp, spFim, "<b>", "</b>", &bl);
        if (bb) bcJogoTextoLimpo(bb, bl, bRaw, sizeof bRaw);
        eb = bcJogoEntre(sp, spFim, "<small>", "</small>", &el);
        if (eb) bcJogoTextoLimpo(eb, el, eRaw, sizeof eRaw);
        if (bRaw[0]) {
          char *er = eRaw;
          size_t rl;
          bcJogoFormatarNomeCanal(bRaw, bFmt, sizeof bFmt);
          if (*er == '(') er++;
          rl = strlen(er);
          while (rl > 0 && er[rl - 1] == ')') er[--rl] = 0;
          if (*er) {
            bcJogoFormatarNomeCanal(er, eFmt, sizeof eFmt);
            snprintf(finalNome, sizeof finalNome, "%s (%s)", bFmt, eFmt);
          } else {
            snprintf(finalNome, sizeof finalNome, "%s", bFmt);
          }
          for (int k = 0; k < j.nCanais; k++) {
            if (!strcmp(j.canais[k], finalNome)) { dup = 1; break; }
          }
          if (!dup && finalNome[0]) {
            snprintf(j.canais[j.nCanais], sizeof j.canais[j.nCanais], "%s", finalNome);
            j.nCanais++;
          }
        }
        cp = spFim;
      }
    }

    if (j.casa[0] || j.fora[0]) {
      out[n++] = j;
    }
    p = artFim;
  }
  return n;
}

static int bcJogoEhHojeOuVivoBrt(long long ms, int estado, time_t agora) {
  long long sec;
  long long dEv, dAg;
  if (estado == BC_JOGO_VIVO) return 1;
  if (ms <= 0) return 0;
  sec = ms / 1000LL;
  dEv = (sec - 3LL * 3600LL) / 86400LL;
  if ((sec - 3LL * 3600LL) < 0 && (sec - 3LL * 3600LL) % 86400LL) dEv--;
  dAg = ((long long)agora - 3LL * 3600LL) / 86400LL;
  if (((long long)agora - 3LL * 3600LL) < 0 && ((long long)agora - 3LL * 3600LL) % 86400LL) dAg--;
  return dEv == dAg;
}

static void bcJogoAddCanalUnico(BcJogo *j, const char *nome) {
  if (!j || !nome || !nome[0] || j->nCanais >= BC_JOGO_CANAIS_MAX) return;
  for (int k = 0; k < j->nCanais; k++) {
    if (!strcmp(j->canais[k], nome)) return;
  }
  snprintf(j->canais[j->nCanais], sizeof j->canais[j->nCanais], "%s", nome);
  j->nCanais++;
}

static void bcJogoAdicionarCanaisBrEsporte(BcJogo *j, int esporte) {
  if (esporte == BC_ESPORTE_BASQUETE) {
    bcJogoAddCanalUnico(j, "ESPN");
    bcJogoAddCanalUnico(j, "ESPN 2");
    bcJogoAddCanalUnico(j, "BandSports");
  } else if (esporte == BC_ESPORTE_LUTAS) {
    bcJogoAddCanalUnico(j, "UFC Fight Pass");
    bcJogoAddCanalUnico(j, "Combate");
    bcJogoAddCanalUnico(j, "Band");
  } else if (esporte == BC_ESPORTE_AUTOMOBILISMO) {
    bcJogoAddCanalUnico(j, "Band");
    bcJogoAddCanalUnico(j, "BandSports");
  } else if (esporte == BC_ESPORTE_NFL) {
    bcJogoAddCanalUnico(j, "ESPN");
    bcJogoAddCanalUnico(j, "ESPN 2");
    bcJogoAddCanalUnico(j, "RedeTV");
    bcJogoAddCanalUnico(j, "Caz\xc3\xa9TV");
  } else if (esporte == BC_ESPORTE_TENIS) {
    bcJogoAddCanalUnico(j, "ESPN");
    bcJogoAddCanalUnico(j, "ESPN 2");
    bcJogoAddCanalUnico(j, "ESPN 3");
  }
}

static void bcJogoSessaoF1(const char *abbr, char *dst, size_t cap) {
  if (!cap) return;
  dst[0] = 0;
  if (!abbr || !abbr[0]) return;
  if (!strcmp(abbr, "FP1")) snprintf(dst, cap, "Treino Livre 1");
  else if (!strcmp(abbr, "FP2")) snprintf(dst, cap, "Treino Livre 2");
  else if (!strcmp(abbr, "FP3")) snprintf(dst, cap, "Treino Livre 3");
  else if (!strcmp(abbr, "Qual") || !strcmp(abbr, "Quali") || !strcmp(abbr, "Q"))
    snprintf(dst, cap, "Classifica\xc3\xa7\xc3\xa3o");
  else if (!strcmp(abbr, "SR") || !strcmp(abbr, "Sprint")) snprintf(dst, cap, "Sprint");
  else if (!strcmp(abbr, "Race")) snprintf(dst, cap, "Corrida");
  else snprintf(dst, cap, "%s", abbr);
}

// Localiza o inicio ('{') de um subobjeto JSON ("chave": { ... }) em [ini, fim).
// js_fim() precisa apontar para '{' ou '[', nunca para a aspa da chave.
static const char *bcJsonSubObj(const char *ini, const char *fim, const char *chave) {
  size_t klen;
  const char *p, *lim;
  if (!ini || !chave || !*chave) return NULL;
  klen = strlen(chave);
  lim = fim ? fim : ini + strlen(ini);
  p = ini;
  while (p && p < lim) {
    const char *q = strstr(p, chave);
    const char *v;
    if (!q || q >= lim) return NULL;
    v = q + klen;
    while (v < lim && (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n')) v++;
    if (v < lim && *v == ':') {
      v++;
      while (v < lim && (*v == ' ' || *v == '\t' || *v == '\r' || *v == '\n')) v++;
      if (v < lim && *v == '{') return v;
    }
    p = q + klen;
  }
  return NULL;
}

static int bcJogoParseEspnComp(const char *ev, const char *evFim, const char *comp, const char *compFim,
                               const char *ligaRotulo, const char *ligaLogo,
                               int esporte, int apenasHoje, time_t agora, BcJogo *out) {
  const char *st, *typeObj, *comps, *cIt, *lFim;
  char stBuf[16], detail[24], dateStr[40], evNome[64], sesBuf[24];
  BcJogo j;
  long long ms;
  int idxComp = 0;
  if (!comp || !compFim || !out) return 0;
  memset(&j, 0, sizeof j);
  j.esporte = esporte;
  snprintf(j.ligaLogo, sizeof j.ligaLogo, "%s", ligaLogo ? ligaLogo : "");

  st = bcJsonSubObj(comp, compFim, "\"status\"");
  if (!st) st = bcJsonSubObj(ev, evFim, "\"status\"");
  typeObj = st ? bcJsonSubObj(st, js_fim(st), "\"type\"") : NULL;
  stBuf[0] = detail[0] = dateStr[0] = evNome[0] = sesBuf[0] = 0;
  if (typeObj) {
    const char *tf = js_fim(typeObj);
    js_texto(typeObj, tf, "state", stBuf, sizeof stBuf);
    if (!js_texto(typeObj, tf, "shortDetail", detail, sizeof detail))
      js_texto(typeObj, tf, "detail", detail, sizeof detail);
  }
  if (!strcmp(stBuf, "in")) j.estado = BC_JOGO_VIVO;
  else if (!strcmp(stBuf, "post")) j.estado = BC_JOGO_FIM;
  else j.estado = BC_JOGO_BREVE;
  snprintf(j.status, sizeof j.status, "%s", detail);

  if (!js_texto(comp, compFim, "date", dateStr, sizeof dateStr))
    js_texto(ev, evFim, "date", dateStr, sizeof dateStr);
  ms = dateStr[0] ? js_ms_iso(dateStr) : 0;
  if (apenasHoje && !bcJogoEhHojeOuVivoBrt(ms, j.estado, agora)) return 0;

  j.inicioMs = ms;
  if (ms > 0) bcJogoFormatarHoraBrt(ms / 1000LL, j.hora, sizeof j.hora);

  if (esporte == BC_ESPORTE_AUTOMOBILISMO) {
    const char *ct = bcJsonSubObj(comp, compFim, "\"type\"");
    if (ct) {
      char abbr[16] = "";
      js_texto(ct, js_fim(ct), "abbreviation", abbr, sizeof abbr);
      bcJogoSessaoF1(abbr, sesBuf, sizeof sesBuf);
    }
  }
  if (sesBuf[0]) snprintf(j.liga, sizeof j.liga, "%s - %s", ligaRotulo, sesBuf);
  else snprintf(j.liga, sizeof j.liga, "%s", ligaRotulo);

  if (!js_texto(ev, evFim, "shortName", evNome, sizeof evNome))
    js_texto(ev, evFim, "name", evNome, sizeof evNome);

  comps = js_array(comp, compFim, "competitors");
  if (esporte == BC_ESPORTE_AUTOMOBILISMO) {
    char lider[64] = "", liderLogo[256] = "";
    if (comps) {
      const char *cFim = js_fim(comps);
      const char *at = bcJsonSubObj(comps, cFim, "\"athlete\"");
      if (at) {
        const char *af = js_fim(at);
        if (!js_texto(at, af, "displayName", lider, sizeof lider))
          js_texto(at, af, "shortName", lider, sizeof lider);
        const char *fl = bcJsonSubObj(at, af, "\"flag\"");
        if (fl) js_texto(fl, js_fim(fl), "href", liderLogo, sizeof liderLogo);
      }
    }
    snprintf(j.casa, sizeof j.casa, "%s", evNome[0] ? evNome : ligaRotulo);
    snprintf(j.casaLogo, sizeof j.casaLogo, "%s", liderLogo[0] ? liderLogo : (ligaLogo ? ligaLogo : ""));
    if (j.estado != BC_JOGO_BREVE && lider[0]) {
      snprintf(j.fora, sizeof j.fora, "L\xc3\xad" "der: %s", lider);
    }
  } else {
    for (cIt = comps; cIt; cIt = js_prox(js_fim(cIt)), idxComp++) {
      const char *cFim = js_fim(cIt);
      char side[16], nome[64], logo[256], score[16];
      const char *tm, *at, *ro;
      side[0] = nome[0] = logo[0] = score[0] = 0;
      js_texto(cIt, cFim, "homeAway", side, sizeof side);
      tm = bcJsonSubObj(cIt, cFim, "\"team\"");
      if (tm) {
        const char *tf = js_fim(tm);
        if (!js_texto(tm, tf, "shortDisplayName", nome, sizeof nome))
          if (!js_texto(tm, tf, "displayName", nome, sizeof nome))
            js_texto(tm, tf, "name", nome, sizeof nome);
        js_texto(tm, tf, "logo", logo, sizeof logo);
      } else if ((at = bcJsonSubObj(cIt, cFim, "\"athlete\"")) != NULL) {
        const char *af = js_fim(at);
        if (!js_texto(at, af, "displayName", nome, sizeof nome))
          js_texto(at, af, "shortName", nome, sizeof nome);
        const char *fl = bcJsonSubObj(at, af, "\"flag\"");
        if (fl) js_texto(fl, js_fim(fl), "href", logo, sizeof logo);
      } else if ((ro = bcJsonSubObj(cIt, cFim, "\"roster\"")) != NULL) {
        const char *rf = js_fim(ro);
        if (!js_texto(ro, rf, "shortDisplayName", nome, sizeof nome))
          js_texto(ro, rf, "displayName", nome, sizeof nome);
      }
      if (j.estado != BC_JOGO_BREVE) js_texto(cIt, cFim, "score", score, sizeof score);
      if ((!strcmp(side, "home") || (!side[0] && idxComp == 0)) && nome[0]) {
        snprintf(j.casa, sizeof j.casa, "%s", nome);
        snprintf(j.casaLogo, sizeof j.casaLogo, "%s", logo);
        snprintf(j.casaPlacar, sizeof j.casaPlacar, "%s", score);
      } else if ((!strcmp(side, "away") || (!side[0] && idxComp == 1)) && nome[0]) {
        snprintf(j.fora, sizeof j.fora, "%s", nome);
        snprintf(j.foraLogo, sizeof j.foraLogo, "%s", logo);
        snprintf(j.foraPlacar, sizeof j.foraPlacar, "%s", score);
      }
    }
  }

  if (esporte != BC_ESPORTE_FUTEBOL) {
    bcJogoAdicionarCanaisBrEsporte(&j, esporte);
  }
  lFim = js_array(comp, compFim, "broadcasts");
  for (const char *b = lFim; b && j.nCanais < BC_JOGO_CANAIS_MAX; b = js_prox(js_fim(b))) {
    const char *bf = js_fim(b);
    const char *names = js_array(b, bf, "names");
    for (const char *ne = names; ne && j.nCanais < BC_JOGO_CANAIS_MAX; ne = js_prox(js_fim(ne))) {
      char bn[64];
      if (js_cadeia(ne, bn, sizeof bn) && bn[0]) {
        if (esporte == BC_ESPORTE_FUTEBOL || !strncmp(bn, "ESPN", 4) || !strncmp(bn, "Band", 4) ||
            strstr(bn, "UFC") || strstr(bn, "Combate") || strstr(bn, "Caz")) {
          bcJogoAddCanalUnico(&j, bn);
        }
      }
    }
  }
  if (!j.casa[0] && !j.fora[0]) return 0;
  *out = j;
  return 1;
}

static int bcJogoParseEspn(const char *json, const char *ligaRotulo, int esporte, int apenasHoje,
                           time_t agora, BcJogo *out, int maxN, int atualN) {
  const char *events, *ev, *lg;
  char ligaLogo[256];
  int n = atualN;
  if (!json || !out || n >= maxN) return n;
  ligaLogo[0] = 0;
  lg = js_array(json, NULL, "leagues");
  if (lg) {
    const char *logos = js_array(lg, js_fim(lg), "logos");
    if (logos) js_texto(logos, js_fim(logos), "href", ligaLogo, sizeof ligaLogo);
  }
  events = js_array(json, NULL, "events");
  for (ev = events; ev && n < maxN; ev = js_prox(js_fim(ev))) {
    const char *evFim = js_fim(ev);
    const char *grps = js_array(ev, evFim, "groupings");
    if (grps) {
      for (const char *g = grps; g && n < maxN; g = js_prox(js_fim(g))) {
        const char *gFim = js_fim(g);
        const char *gComps = js_array(g, gFim, "competitions");
        for (const char *c = gComps; c && n < maxN; c = js_prox(js_fim(c))) {
          BcJogo item;
          if (bcJogoParseEspnComp(ev, evFim, c, js_fim(c), ligaRotulo, ligaLogo, esporte, apenasHoje, agora, &item)) {
            out[n++] = item;
          }
        }
      }
    } else {
      const char *comps = js_array(ev, evFim, "competitions");
      int multi = (esporte == BC_ESPORTE_LUTAS || esporte == BC_ESPORTE_AUTOMOBILISMO);
      for (const char *c = comps; c && n < maxN; c = js_prox(js_fim(c))) {
        BcJogo item;
        if (bcJogoParseEspnComp(ev, evFim, c, js_fim(c), ligaRotulo, ligaLogo, esporte, apenasHoje, agora, &item)) {
          out[n++] = item;
        }
        if (!multi) break;
      }
    }
  }
  return n;
}

static int bcJogoCmp(const void *pa, const void *pb) {
  const BcJogo *a = (const BcJogo *)pa;
  const BcJogo *b = (const BcJogo *)pb;
  int oa = a->estado == BC_JOGO_VIVO ? 0 : (a->estado == BC_JOGO_BREVE ? 1 : 2);
  int ob = b->estado == BC_JOGO_VIVO ? 0 : (b->estado == BC_JOGO_BREVE ? 1 : 2);
  if (oa != ob) return oa - ob;
  if (a->inicioMs != b->inicioMs) return a->inicioMs < b->inicioMs ? -1 : 1;
  return strcmp(a->casa, b->casa);
}

// Usa rede_baixar_st para que no Android haja fallback nativo quando libcurl falhar DNS/TLS.
static char *bcJogosBaixar(const char *url, int segundos, const char *const *cab) {
  int st = 0;
  char *body = rede_baixar_st(url, segundos, cab, &st);
  if (body && st >= 200 && st < 300) return body;
  free(body);
  return NULL;
}

static void *bcJogosFio(void *arg) {
  static const struct { const char *url, *nome; } LIGAS[] = {
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/bra.1/scoreboard", "Brasileir\xc3\xa3o S\xc3\xa9rie A" },
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/bra.2/scoreboard", "Brasileir\xc3\xa3o S\xc3\xa9rie B" },
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/conmebol.libertadores/scoreboard", "Libertadores" },
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/uefa.champions/scoreboard", "Champions League" },
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/eng.1/scoreboard", "Premier League" },
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/esp.1/scoreboard", "LaLiga" },
    { "https://site.api.espn.com/apis/site/v2/sports/soccer/ita.1/scoreboard", "Serie A" }
  };
  static const struct { const char *url, *nome; int esporte; } MULTIESPORTES[] = {
    { "https://site.api.espn.com/apis/site/v2/sports/basketball/nba/scoreboard", "NBA", BC_ESPORTE_BASQUETE },
    { "https://site.api.espn.com/apis/site/v2/sports/basketball/wnba/scoreboard", "WNBA", BC_ESPORTE_BASQUETE },
    { "https://site.api.espn.com/apis/site/v2/sports/mma/ufc/scoreboard", "UFC", BC_ESPORTE_LUTAS },
    { "https://site.api.espn.com/apis/site/v2/sports/racing/f1/scoreboard", "F\xc3\xb3rmula 1", BC_ESPORTE_AUTOMOBILISMO },
    { "https://site.api.espn.com/apis/site/v2/sports/football/nfl/scoreboard", "NFL", BC_ESPORTE_NFL },
    { "https://site.api.espn.com/apis/site/v2/sports/tennis/atp/scoreboard", "ATP T\xc3\xaanis", BC_ESPORTE_TENIS },
    { "https://site.api.espn.com/apis/site/v2/sports/tennis/wta/scoreboard", "WTA T\xc3\xaanis", BC_ESPORTE_TENIS }
  };
  static const char *const FNT_CAB[] = {
    "Accept: text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8",
    "Accept-Language: pt-BR,pt;q=0.9,en;q=0.8",
    "User-Agent: Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/126.0.0.0 Safari/537.36 BestCineTV/1.0",
    NULL
  };
  BcJogo *tmp = (BcJogo *)calloc(BC_JOGOS_MAX, sizeof(BcJogo));
  int n = 0, nFut = 0, nEsp = 0, fonte = BC_JOGOS_FONTE_FNT, ok = 0;
  char *html = NULL;
  time_t agora = time(NULL);
  (void)arg;
  if (tmp) {
    html = bcJogosBaixar("https://www.futebolnatv.com.br/", 15, FNT_CAB);
    if (html) {
      n = bcJogoParseFnt(html, tmp, BC_JOGOS_FUT_MAX);
      free(html);
      nFut = n;
    }
    if (nFut <= 0) {
      fonte = BC_JOGOS_FONTE_ESPN;
      n = 0;
      for (size_t i = 0; i < sizeof LIGAS / sizeof LIGAS[0] && n < BC_JOGOS_FUT_MAX; i++) {
        char *body = bcJogosBaixar(LIGAS[i].url, 12, NULL);
        if (body) {
          n = bcJogoParseEspn(body, LIGAS[i].nome, BC_ESPORTE_FUTEBOL, 0, agora, tmp, BC_JOGOS_FUT_MAX, n);
          free(body);
        }
      }
      nFut = n;
    }
    for (size_t i = 0; i < sizeof MULTIESPORTES / sizeof MULTIESPORTES[0] && n < BC_JOGOS_MAX; i++) {
      char *body = bcJogosBaixar(MULTIESPORTES[i].url, 10, NULL);
      if (body) {
        int antes = n;
        n = bcJogoParseEspn(body, MULTIESPORTES[i].nome, MULTIESPORTES[i].esporte, 1, agora, tmp, BC_JOGOS_MAX, n);
        if (n > antes) nEsp += (n - antes);
        free(body);
      }
    }
    if (n > 0) {
      ok = 1;
      qsort(tmp, (size_t)n, sizeof(BcJogo), bcJogoCmp);
      if (fonte == BC_JOGOS_FONTE_FNT && nEsp > 0) fonte = BC_JOGOS_FONTE_HIBRIDO;
    }
  }

  pthread_mutex_lock(&bcJogosMu);
  if (ok && tmp) {
    memcpy(bcJogosStag, tmp, (size_t)n * sizeof(BcJogo));
    bcJogosStagN = n;
    bcJogosStagFonte = fonte;
    bcJogosStagPronto = 1;
    bcJogosStagFalhou = 0;
    bcJogosCacheEm = time(NULL);
  } else {
    if (!bcJogosStagPronto) bcJogosStagFalhou = 1;
  }
  bcJogosCarregando = 0;
  bcJogosGeracao++;
  pthread_mutex_unlock(&bcJogosMu);
  free(tmp);
  return NULL;
}

static void bcJogosIniciar(int forcar) {
  pthread_t t;
  int disparar = 0;
  time_t agora = time(NULL);
  pthread_mutex_lock(&bcJogosMu);
  if (!bcJogosCarregando) {
    if (forcar || !bcJogosStagPronto || (agora - bcJogosCacheEm >= BC_JOGOS_TTL_S)) {
      bcJogosCarregando = 1;
      bcJogosPubCarregando = 1;
      bcJogosStagFalhou = 0;
      disparar = 1;
    }
  }
  pthread_mutex_unlock(&bcJogosMu);
  if (disparar) {
    if (pthread_create(&t, NULL, bcJogosFio, NULL) != 0) {
      pthread_mutex_lock(&bcJogosMu);
      bcJogosCarregando = 0;
      bcJogosPubCarregando = 0;
      bcJogosStagFalhou = 1;
      bcJogosGeracao++;
      pthread_mutex_unlock(&bcJogosMu);
    } else {
      pthread_detach(t);
    }
  }
}

static void bcJogosSincronizar(void) {
  pthread_mutex_lock(&bcJogosMu);
  bcJogosPubCarregando = bcJogosCarregando;
  if (bcJogosGeracao != bcJogosPubGer) {
    bcJogosPubGer = bcJogosGeracao;
    bcJogosPubN = bcJogosStagN;
    bcJogosPubFonte = bcJogosStagFonte;
    bcJogosPubPronto = bcJogosStagPronto;
    bcJogosPubFalhou = bcJogosStagFalhou;
    if (bcJogosPubN > 0)
      memcpy(bcJogosPub, bcJogosStag, (size_t)bcJogosPubN * sizeof(BcJogo));
  }
  pthread_mutex_unlock(&bcJogosMu);
}

static void bcJogoPlainChave(const char *s, char *dst, size_t cap) {
  char low[160];
  size_t lw = 0, i = 0, w = 0;
  if (!cap) return;
  dst[0] = 0;
  if (!s) return;
  while (s[i] && lw + 1 < sizeof low) {
    unsigned char c = (unsigned char)s[i];
    if (c == 0xC3 && s[i + 1]) {
      unsigned char d = (unsigned char)s[i + 1];
      char r = 0;
      if ((d >= 0x80 && d <= 0x85) || (d >= 0xA0 && d <= 0xA5)) r = 'a';
      else if ((d >= 0x88 && d <= 0x8B) || (d >= 0xA8 && d <= 0xAB)) r = 'e';
      else if ((d >= 0x8C && d <= 0x8F) || (d >= 0xAC && d <= 0xAF)) r = 'i';
      else if ((d >= 0x92 && d <= 0x96) || (d >= 0xB2 && d <= 0xB6)) r = 'o';
      else if ((d >= 0x99 && d <= 0x9C) || (d >= 0xB9 && d <= 0xBC)) r = 'u';
      else if (d == 0x87 || d == 0xA7) r = 'c';
      else if (d == 0x91 || d == 0xB1) r = 'n';
      if (r) { low[lw++] = r; i += 2; continue; }
    }
    if (c >= 'A' && c <= 'Z') low[lw++] = (char)(c + ('a' - 'A'));
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) low[lw++] = (char)c;
    else low[lw++] = ' ';
    i++;
  }
  low[lw] = 0;

  i = 0;
  while (low[i] && w + 1 < cap) {
    char tok[40];
    size_t tl = 0;
    while (low[i] == ' ') i++;
    if (!low[i]) break;
    while (low[i] && low[i] != ' ' && tl + 1 < sizeof tok) tok[tl++] = low[i++];
    tok[tl] = 0;
    while (low[i] && low[i] != ' ') i++;
    if (!strcmp(tok, "hd") || !strcmp(tok, "fhd") || !strcmp(tok, "uhd") ||
        !strcmp(tok, "sd") || !strcmp(tok, "4k") || !strcmp(tok, "h265") ||
        !strcmp(tok, "hevc"))
      continue;
    for (size_t k = 0; k < tl && w + 1 < cap; k++) dst[w++] = tok[k];
  }
  dst[w] = 0;
}

static int bcJogoSufixoVariante(const char *suf) {
  static const char *const V[] = {
    "1", "br", "brasil", "sp", "rj", "mg", "rs", "pr", "sc", "ba",
    "pe", "ce", "df", "go", "es", "am", "pa", "nordeste", "minas",
    "nacional", "saopaulo", "riodejaneiro", "tv", "oficial"
  };
  if (!suf || !suf[0]) return 0;
  for (size_t i = 0; i < sizeof V / sizeof V[0]; i++) {
    if (!strcmp(suf, V[i])) return 1;
  }
  return 0;
}

static GCanal *bcJogoCasarCanalRec(const char *nomeEmissora, int depth) {
  char wanted[128];
  size_t lw;
  const char *pa, *pb;
  if (!nomeEmissora || !nomeEmissora[0] || nCanais <= 0 || !canais || depth > 2) return NULL;
  pa = strchr(nomeEmissora, '(');
  pb = pa ? strchr(pa + 1, ')') : NULL;
  if (pa && pb && pb > pa + 1) {
    char inner[96];
    size_t il = (size_t)(pb - (pa + 1));
    GCanal *hit;
    if (il >= sizeof inner) il = sizeof inner - 1;
    memcpy(inner, pa + 1, il);
    inner[il] = 0;
    hit = bcJogoCasarCanalRec(inner, depth + 1);
    if (hit) return hit;
  }
  bcJogoPlainChave(nomeEmissora, wanted, sizeof wanted);
  lw = strlen(wanted);
  if (!lw) return NULL;
  for (int i = 0; i < nCanais; i++) {
    char cand[128];
    bcJogoPlainChave(canais[i].nome, cand, sizeof cand);
    if (!strcmp(cand, wanted)) return &canais[i];
  }
  for (int i = 0; i < nCanais; i++) {
    char cand[128];
    bcJogoPlainChave(canais[i].nome, cand, sizeof cand);
    if (!strncmp(cand, wanted, lw) && bcJogoSufixoVariante(cand + lw)) return &canais[i];
  }
  return NULL;
}

static GCanal *bcJogoCasarCanal(const char *nomeEmissora) {
  return bcJogoCasarCanalRec(nomeEmissora, 0);
}

static void bcJogoTermoBusca(const char *nomeEmissora, char *dst, size_t cap) {
  const char *pa, *pb;
  if (!cap) return;
  dst[0] = 0;
  if (!nomeEmissora) return;
  pa = strchr(nomeEmissora, '(');
  pb = pa ? strchr(pa + 1, ')') : NULL;
  if (pa && pb && pb > pa + 1) {
    size_t il = (size_t)(pb - (pa + 1));
    if (il >= cap) il = cap - 1;
    memcpy(dst, pa + 1, il);
    dst[il] = 0;
    return;
  }
  snprintf(dst, cap, "%s", nomeEmissora);
}

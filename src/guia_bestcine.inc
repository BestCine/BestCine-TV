// BestCine TV ao Vivo — grade estilo BestCine Windows (sidebar fixa de categorias
// a esquerda + grade de 5 colunas de cards grandes com logo centralizado, estrela
// de favoritos e programacao ao vivo real). Incluido por src/guia.c.

#define BC_SIDE_X      44.0f
#define BC_SIDE_Y      34.0f
#define BC_SIDE_W     344.0f
#define BC_SIDE_H    1012.0f
#define BC_CAT_TOP    124.0f
#define BC_CAT_BOT   1024.0f
#define BC_CAT_ROW     56.0f
#define BC_CAT_GAP      6.0f

#define BC_MAIN_X     416.0f
#define BC_MAIN_W    1460.0f
#define BC_TOP_Y       34.0f
#define BC_GRID_TOP   128.0f
#define BC_GRID_BOT  1004.0f
#define BC_COLS         5
#define BC_CARD_W     276.0f
#define BC_CARD_H     212.0f
#define BC_GAP_X       20.0f
#define BC_GAP_Y       18.0f

#define BC_CAT_TODOS   0
#define BC_CAT_FAV     1
#define BC_CAT_REC     2
#define BC_CAT_JOGOS   3
#define BC_CAT_BASE    4

#define BC_JOGO_H_FECHADO 152.0f
#define BC_JOGO_H_ABERTO  220.0f
#define BC_JOGO_GAP        14.0f

// ---- Modo Simples (lista de canais a esquerda + painel do canal em foco) ----
#define BC_S_LIST_X     44.0f
#define BC_S_LIST_W    672.0f
#define BC_S_CHIP_Y    122.0f
#define BC_S_CHIP_H     60.0f
#define BC_S_LIST_TOP  206.0f
#define BC_S_LIST_BOT 1012.0f
#define BC_S_ROW_H      80.0f
#define BC_S_ROW_GAP     8.0f
#define BC_S_DET_X     760.0f
#define BC_S_PV_W      960.0f   // previa 16:9 no painel direito
#define BC_S_PV_H      540.0f

static int    bcCatSel;      // 0 = Todos, 1 = Favoritos, 2 = Recem assistidos, 3 = Jogos de hoje, 4.. = cats[k]
static int    bcZona = 1;    // 0 = sidebar, 1 = grade/jogos, 2 = botoes topo, 3 = filtro esportes
static int    bcGridFoco;
static int    bcJogoSel;
static int    bcJogoAberto = -1;
static int    bcJogoChipSel = -1;
static BcJogoChip bcChipsCache[BC_JOGO_CANAIS_MAX];
static int        bcChipsCacheN;
static int        bcChipsCacheAbs = -1;
static unsigned   bcChipsCacheGer;
static unsigned   bcChipsCacheCanRev;
static time_t     bcChipsCacheTick;

static int      bcJogosDispIdx[BC_JOGOS_MAX];
static int      bcJogosDispN;
static unsigned bcJogosDispGer;
static unsigned bcJogosDispCanRev;
static time_t   bcJogosDispTick;
static int      bcJogosDispPronto;

static void bcJogosAtualizarDisponiveis(void) {
  time_t tick = time(NULL) / 30;
  if (bcJogosDispPronto && bcJogosDispGer == bcJogosPubGer &&
      bcJogosDispCanRev == canaisRevisao && bcJogosDispTick == tick) {
    return;
  }
  bcJogosDispN = 0;
  for (int i = 0; i < bcJogosPubN && bcJogosDispN < BC_JOGOS_MAX; i++) {
    if (nCanais <= 0 || bcJogoTemCanalDisponivel(&bcJogosPub[i])) {
      bcJogosDispIdx[bcJogosDispN++] = i;
    }
  }
  bcJogosDispGer = bcJogosPubGer;
  bcJogosDispCanRev = canaisRevisao;
  bcJogosDispTick = tick;
  bcJogosDispPronto = 1;
}

static int bcJogoChipsObter(int absIdx, const BcJogoChip **out) {
  time_t tick = time(NULL) / 30;
  if (absIdx < 0 || absIdx >= bcJogosPubN) {
    if (out) *out = NULL;
    return 0;
  }
  if (bcChipsCacheAbs != absIdx || bcChipsCacheGer != bcJogosPubGer ||
      bcChipsCacheCanRev != canaisRevisao || bcChipsCacheTick != tick) {
    bcChipsCacheN = bcJogoMontarChips(&bcJogosPub[absIdx], bcChipsCache, BC_JOGO_CANAIS_MAX);
    bcChipsCacheAbs = absIdx;
    bcChipsCacheGer = bcJogosPubGer;
    bcChipsCacheCanRev = canaisRevisao;
    bcChipsCacheTick = tick;
  }
  if (out) *out = bcChipsCache;
  return bcChipsCacheN;
}
static int    bcSportFiltro = -1; // -1 = Todos, 0..BC_ESPORTE_N-1
static int    bcSportChipFoco = 0;
static int    bcTopoFoco;    // 0 = Buscar, 1 = Atualizar
static float  bcRolCat, bcVelCat;
static float  bcRolGrid, bcVelGrid;
static float  bcRolJogos, bcVelJogos;
static float  bcRolLista, bcVelLista;   // modo Simples: rolagem da lista de canais
static Uint32 bcOkDesde;
static int    bcOkLongo;

static int bcGradeAtiva(void) {
  return aberta && !overlay && !gRetrato();
}

// MODO DE VISUALIZACAO (Ajustes > TV ao vivo): 1 = Simples (lista de canais +
// painel do canal em foco), 0 = Grade (cards, o de sempre).
static int bcModoSimples(void) { return ajustes_ltv_modo() == 1; }

// Retangulo 16:9 da previa no painel direito do modo Simples.
static void bcSimplesPvRect(GfxRect *r) {
  float detW = BC_MAIN_X + BC_MAIN_W - BC_S_DET_X;
  r->x = BC_S_DET_X + (detW - BC_S_PV_W) * 0.5f;
  r->y = BC_S_CHIP_Y;
  r->w = BC_S_PV_W;
  r->h = BC_S_PV_H;
}
// Chamado por guia_preview_rect(): no modo Simples o "mini no guia" do player
// vai para o painel direito (previa sob demanda, ligada so no OK).
static int bcModoSimplesPreviewRect(float *x, float *y, float *w, float *h) {
  GfxRect r;
  if (!bcModoSimples() || !bcGradeAtiva()) return 0;
  bcSimplesPvRect(&r);
  *x = r.x; *y = r.y; *w = r.w; *h = r.h;
  return 1;
}

// Programacao real enviada pelo servidor BestCine no campo description
// ("🔴 Agora (12:53–13:45): ..."), ignorando o eco "Canal: <nome>".
static const char *bcDescProgramacao(const GCanal *c) {
  char eco[200];
  if (!c || !c->desc || !c->desc[0]) return NULL;
  snprintf(eco, sizeof eco, "Canal: %s", c->nome ? c->nome : "");
  if (!strcmp(c->desc, eco)) return NULL;
  return c->desc;
}

static int bcLerHora2(const char *p, int *hh, int *mm) {
  if (!p[0] || !p[1] || p[2] != ':' || !p[3] || !p[4]) return 0;
  if (p[0] < '0' || p[0] > '9' || p[1] < '0' || p[1] > '9' ||
      p[3] < '0' || p[3] > '9' || p[4] < '0' || p[4] > '9') return 0;
  *hh = (p[0] - '0') * 10 + (p[1] - '0');
  *mm = (p[3] - '0') * 10 + (p[4] - '0');
  return (*hh >= 0 && *hh <= 23 && *mm >= 0 && *mm <= 59);
}

// Extrai titulo limpo, horarios (HH:MM) e progresso (0.02..1.0) de
// "Agora (HH:MM–HH:MM): Titulo" usando horario de Brasilia (UTC-3).
static int bcExtrairEpgBarra(const char *desc, time_t agoraUtc,
                             char *titDst, size_t titCap,
                             char *iniDst, size_t iniCap,
                             char *fimDst, size_t fimCap,
                             float *progDst) {
  const char *p, *fimLinha;
  int sh = 0, sm = 0, eh = 0, em = 0;
  int iniMin, fimMin, dur, brtMin, dec;
  long long brtSec;
  size_t len;
  float prog;
  if (!desc || !desc[0] || !titDst || !titCap || !iniDst || !iniCap || !fimDst || !fimCap || !progDst)
    return 0;

  fimLinha = desc;
  while (*fimLinha && *fimLinha != '\n' && *fimLinha != '\r') fimLinha++;

  // Procura "agora" (case-insensitive) na primeira linha
  p = desc;
  while (p + 5 <= fimLinha) {
    if ((p[0] == 'a' || p[0] == 'A') &&
        (p[1] == 'g' || p[1] == 'G') &&
        (p[2] == 'o' || p[2] == 'O') &&
        (p[3] == 'r' || p[3] == 'R') &&
        (p[4] == 'a' || p[4] == 'A')) {
      p += 5;
      break;
    }
    p++;
  }
  if (p + 5 > fimLinha) return 0;

  while (p < fimLinha && *p == ' ') p++;
  if (p >= fimLinha || *p != '(') return 0;
  p++;
  while (p < fimLinha && *p == ' ') p++;
  if (p + 5 > fimLinha || !bcLerHora2(p, &sh, &sm)) return 0;
  p += 5;
  while (p < fimLinha && *p == ' ') p++;

  // Separador: '-' ASCII ou en-dash (E2 80 93) / em-dash (E2 80 94)
  if (p < fimLinha && *p == '-') {
    p++;
  } else if (p + 3 <= fimLinha &&
             (unsigned char)p[0] == 0xE2 && (unsigned char)p[1] == 0x80 &&
             ((unsigned char)p[2] == 0x93 || (unsigned char)p[2] == 0x94)) {
    p += 3;
  } else {
    return 0;
  }

  while (p < fimLinha && *p == ' ') p++;
  if (p + 5 > fimLinha || !bcLerHora2(p, &eh, &em)) return 0;
  p += 5;
  while (p < fimLinha && *p == ' ') p++;
  if (p >= fimLinha || *p != ')') return 0;
  p++;
  while (p < fimLinha && *p == ' ') p++;
  if (p >= fimLinha || *p != ':') return 0;
  p++;
  while (p < fimLinha && *p == ' ') p++;
  if (p >= fimLinha) return 0;

  len = (size_t)(fimLinha - p);
  while (len > 0 && (p[len - 1] == ' ' || p[len - 1] == '\t')) len--;
  if (!len) return 0;
  if (len >= titCap) len = titCap - 1;
  memcpy(titDst, p, len);
  titDst[len] = 0;

  iniMin = sh * 60 + sm;
  fimMin = eh * 60 + em;
  dur = (fimMin > iniMin) ? (fimMin - iniMin) : ((1440 - iniMin) + fimMin);
  if (dur <= 0 || dur > 12 * 60) return 0;

  brtSec = (long long)agoraUtc - 3LL * 3600LL;
  brtMin = (int)(((brtSec / 60LL) % 1440LL + 1440LL) % 1440LL);
  dec = (fimMin > iniMin)
        ? (brtMin - iniMin)
        : (brtMin >= iniMin ? (brtMin - iniMin) : ((1440 - iniMin) + brtMin));
  prog = (float)dec / (float)dur;
  if (prog < 0.02f) prog = 0.02f;
  if (prog > 1.0f) prog = 1.0f;

  snprintf(iniDst, iniCap, "%02d:%02d", sh, sm);
  snprintf(fimDst, fimCap, "%02d:%02d", eh, em);
  *progDst = prog;
  return 1;
}

static int      *bcCatOrd = NULL;
static int       bcCatOrdCap = 0;
static int      *bcTodosOrd = NULL;
static int      *bcCatCanOrd = NULL;
static int       bcCanOrdCap = 0;
static unsigned  bcOrdRev = 0xFFFFFFFFu;
static int       bcOrdCatsN = -1;
static int       bcOrdCanaisN = -1;

static int bcCmpStrIcase(const char *a, const char *b) {
  if (!a) a = "";
  if (!b) b = "";
  while (*a && *b) {
    unsigned char ca = (unsigned char)*a++;
    unsigned char cb = (unsigned char)*b++;
    if (ca >= 'A' && ca <= 'Z') ca = (unsigned char)(ca - 'A' + 'a');
    if (cb >= 'A' && cb <= 'Z') cb = (unsigned char)(cb - 'A' + 'a');
    if (ca != cb) return (int)ca - (int)cb;
  }
  return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static int bcCmpCatIdx(const void *pa, const void *pb) {
  int ia = *(const int *)pa;
  int ib = *(const int *)pb;
  int r = bcCmpStrIcase(cats[ia].nome, cats[ib].nome);
  return r != 0 ? r : (ia - ib);
}

static int bcCmpCanalIdx(const void *pa, const void *pb) {
  int ia = *(const int *)pa;
  int ib = *(const int *)pb;
  int r = bcCmpStrIcase(canais[ia].nome, canais[ib].nome);
  return r != 0 ? r : (ia - ib);
}

// FAVORITOS PRIMEIRO EM TODOS (Ajustes › TV ao vivo › "Favoritos primeiro em
// Todos"): os favoritos no topo, cada grupo em ordem alfabetica. A ordem de
// Todos depende entao dos favoritos: a assinatura deles entra na chave do cache.
static int bcCmpTodosFavIdx(const void *pa, const void *pb) {
  int ia = *(const int *)pa;
  int ib = *(const int *)pb;
  int fa = canais[ia].fav != 0, fb = canais[ib].fav != 0;
  if (fa != fb) return fb - fa;
  return bcCmpCanalIdx(pa, pb);
}
static unsigned bcOrdFavSig = 0xFFFFFFFFu;
static unsigned bcFavAssinatura(void) {
  unsigned h = 2166136261u;
  if (!ajustes_ltv_fav_todos()) return 0;
  // favOrd e refeito a cada troca de favorito; percorrer ele (e nao canais[])
  // mantem o custo no tamanho da lista de favoritos, chamado a cada cartao.
  for (int i = 0; i < nFavOrd; i++) h = (h ^ (unsigned)favOrd[i]) * 16777619u;
  h = (h ^ (unsigned)nFavOrd) * 16777619u;
  return h | 1u;   // nunca 0: 0 e "desligado"
}

static void bcGarantirOrdenacao(void) {
  unsigned favSig = bcFavAssinatura();
  if (bcOrdRev == canaisRevisao && bcOrdCatsN == nCats && bcOrdCanaisN == nCanais && bcOrdFavSig == favSig) return;
  bcOrdRev = canaisRevisao;
  bcOrdCatsN = nCats;
  bcOrdCanaisN = nCanais;
  bcOrdFavSig = favSig;

  if (nCats > 0) {
    if (nCats > bcCatOrdCap) {
      int *p = (int *)realloc(bcCatOrd, sizeof(int) * (size_t)nCats);
      if (p) { bcCatOrd = p; bcCatOrdCap = nCats; }
    }
    if (bcCatOrd && bcCatOrdCap >= nCats) {
      for (int i = 0; i < nCats; i++) bcCatOrd[i] = i;
      qsort(bcCatOrd, (size_t)nCats, sizeof(int), bcCmpCatIdx);
    }
  }

  if (nCanais > 0) {
    if (nCanais > bcCanOrdCap) {
      int *p1 = (int *)realloc(bcTodosOrd, sizeof(int) * (size_t)nCanais);
      int *p2 = (int *)realloc(bcCatCanOrd, sizeof(int) * (size_t)nCanais);
      if (p1) bcTodosOrd = p1;
      if (p2) bcCatCanOrd = p2;
      if (p1 && p2) bcCanOrdCap = nCanais;
    }
    if (bcTodosOrd && bcCanOrdCap >= nCanais) {
      for (int i = 0; i < nCanais; i++) bcTodosOrd[i] = i;
      qsort(bcTodosOrd, (size_t)nCanais, sizeof(int), favSig ? bcCmpTodosFavIdx : bcCmpCanalIdx);
    }
    if (bcCatCanOrd && bcCanOrdCap >= nCanais) {
      for (int i = 0; i < nCanais; i++) bcCatCanOrd[i] = i;
      for (int k = 0; k < nCats; k++) {
        int ini = catIni[k];
        int cnt = catN[k];
        if (ini >= 0 && cnt > 1 && ini + cnt <= nCanais) {
          qsort(bcCatCanOrd + ini, (size_t)cnt, sizeof(int), bcCmpCanalIdx);
        }
      }
    }
  }
}

static int bcCatIndiceReal(int uiCatIdx) {
  int pos = uiCatIdx - BC_CAT_BASE;
  if (pos < 0 || pos >= nCats) return -1;
  bcGarantirOrdenacao();
  if (bcCatOrd && bcCatOrdCap >= nCats) return bcCatOrd[pos];
  return pos;
}

static int bcTotalCats(void) { return BC_CAT_BASE + nCats; }

// ORDEM DAS CATEGORIAS FIXAS (Ajustes › TV ao vivo › "Ordem das categorias da
// TV ao vivo"): bcCatSel continua sendo o indice BC_CAT_* (o resto do guia nao
// muda); so a POSICAO na barra das quatro primeiras segue a ordem do perfil.
_Static_assert(BC_CAT_BASE == AJUSTES_LTV_FIXAS, "ordem da TV ao vivo cobre as categorias fixas");
static int bcCatNaPos(int pos) {
  int o[AJUSTES_LTV_FIXAS];
  if (pos < 0 || pos >= BC_CAT_BASE) return pos;
  ajustes_ltv_ordem(o);
  return o[pos];
}
static int bcPosDaCat(int cat) {
  int o[AJUSTES_LTV_FIXAS], p;
  if (cat < 0 || cat >= BC_CAT_BASE) return cat;
  ajustes_ltv_ordem(o);
  for (p = 0; p < BC_CAT_BASE; p++) if (o[p] == cat) return p;
  return cat;
}

static int bcCatContagem(int idx) {
  if (idx == BC_CAT_TODOS) return nCanais;
  if (idx == BC_CAT_FAV) return nFavOrd;
  if (idx == BC_CAT_REC) return nRecOrd;
  if (idx == BC_CAT_JOGOS) {
    bcJogosAtualizarDisponiveis();
    return bcJogosDispN;
  }
  {
    int realK = bcCatIndiceReal(idx);
    if (realK >= 0) return catN[realK];
  }
  return 0;
}

static const char *bcCatNome(int idx) {
  if (idx == BC_CAT_TODOS) return i18n("Todos");
  if (idx == BC_CAT_FAV) return "\xe2\x98\x85 Favoritos";
  if (idx == BC_CAT_REC) return i18n("Recém assistidos");
  if (idx == BC_CAT_JOGOS) return "Jogos de hoje";
  {
    int realK = bcCatIndiceReal(idx);
    if (realK >= 0) return cats[realK].nome;
  }
  return "";
}

static int bcListaN(void) {
  if (bcCatSel == BC_CAT_JOGOS) return 0;
  return bcCatContagem(bcCatSel);
}

static GCanal *bcListaCanal(int idx) {
  if (idx < 0 || bcCatSel == BC_CAT_JOGOS) return NULL;
  if (bcCatSel == BC_CAT_TODOS) {
    if (idx >= nCanais) return NULL;
    bcGarantirOrdenacao();
    if (bcTodosOrd && bcCanOrdCap >= nCanais) return &canais[bcTodosOrd[idx]];
    return &canais[idx];
  }
  if (bcCatSel == BC_CAT_FAV) return idx < nFavOrd ? &canais[favOrd[idx]] : NULL;
  if (bcCatSel == BC_CAT_REC) return idx < nRecOrd ? &canais[recOrd[idx]] : NULL;
  {
    int realK = bcCatIndiceReal(bcCatSel);
    if (realK >= 0 && idx < catN[realK]) {
      int pos = catIni[realK] + idx;
      if (bcCatCanOrd && bcCanOrdCap >= nCanais && pos >= 0 && pos < nCanais) {
        return &canais[bcCatCanOrd[pos]];
      }
      return &canais[pos];
    }
  }
  return NULL;
}

static int bcJogosSportChips(int *outEsportes, int *outCounts) {
  int counts[BC_ESPORTE_MAX];
  int espN = bcEsportePubN();
  int w = 0;
  if (!bcJogosPubPronto && bcJogosPubN == 0) return 0;
  bcJogosAtualizarDisponiveis();
  if (espN > BC_ESPORTE_MAX) espN = BC_ESPORTE_MAX;
  for (int e = 0; e < espN; e++) counts[e] = 0;
  for (int i = 0; i < bcJogosDispN; i++) {
    int e = bcJogosPub[bcJogosDispIdx[i]].esporte;
    if (e >= 0 && e < espN) counts[e]++;
  }
  if (outEsportes) outEsportes[w] = -1;
  if (outCounts) outCounts[w] = bcJogosDispN;
  w++;
  for (int e = 0; e < espN; e++) {
    if (outEsportes) outEsportes[w] = e;
    if (outCounts) outCounts[w] = counts[e];
    w++;
  }
  return w;
}

static int bcJogosVisiveisN(void) {
  bcJogosAtualizarDisponiveis();
  if (bcSportFiltro < 0) return bcJogosDispN;
  int c = 0;
  for (int i = 0; i < bcJogosDispN; i++) {
    if (bcJogosPub[bcJogosDispIdx[i]].esporte == bcSportFiltro) c++;
  }
  return c;
}

static int bcJogosVisivelIdx(int visIdx) {
  bcJogosAtualizarDisponiveis();
  if (visIdx < 0) return -1;
  if (bcSportFiltro < 0) return visIdx < bcJogosDispN ? bcJogosDispIdx[visIdx] : -1;
  int seen = 0;
  for (int i = 0; i < bcJogosDispN; i++) {
    int absI = bcJogosDispIdx[i];
    if (bcJogosPub[absI].esporte == bcSportFiltro) {
      if (seen == visIdx) return absI;
      seen++;
    }
  }
  return -1;
}

static void bcAjustarFoco(void) {
  int tot = bcTotalCats(), n;
  if (bcCatSel >= tot) bcCatSel = 0;
  if (bcCatSel < 0) bcCatSel = 0;
  if (bcCatSel == BC_CAT_JOGOS) {
    int chipsN = bcJogosSportChips(NULL, NULL);
    if (bcSportFiltro >= bcEsportePubN()) bcSportFiltro = -1;
    if (chipsN <= 0) {
      bcSportChipFoco = 0;
      if (bcZona == 3) bcZona = 1;
    } else if (bcSportChipFoco >= chipsN) {
      bcSportChipFoco = chipsN - 1;
    }
    int vn = bcJogosVisiveisN();
    if (vn <= 0) {
      bcJogoSel = 0;
      bcJogoAberto = -1;
      bcJogoChipSel = -1;
    } else {
      if (bcJogoSel >= vn) bcJogoSel = vn - 1;
      if (bcJogoSel < 0) bcJogoSel = 0;
      if (bcJogoAberto >= vn) bcJogoAberto = -1;
      if (bcJogoAberto != bcJogoSel) bcJogoChipSel = -1;
      else if (bcJogoAberto >= 0) {
        int absIdx = bcJogosVisivelIdx(bcJogoAberto);
        int nc = absIdx >= 0 ? bcJogoChipsObter(absIdx, NULL) : 0;
        if (nc <= 0) bcJogoChipSel = -1;
        else if (bcJogoChipSel >= nc) bcJogoChipSel = nc - 1;
      }
    }
    return;
  }
  if (bcZona == 3) bcZona = 1;
  n = bcListaN();
  if (n <= 0) bcGridFoco = 0;
  else if (bcGridFoco >= n) bcGridFoco = n - 1;
  if (bcGridFoco < 0) bcGridFoco = 0;
}

static void bcSelecionarCat(int idx) {
  int tot = bcTotalCats();
  if (idx < 0) idx = 0;
  if (idx >= tot) idx = tot - 1;
  if (bcCatSel != idx) {
    bcCatSel = idx;
    bcGridFoco = 0;
    bcRolGrid = 0.0f;
    bcVelGrid = 0.0f;
    bcJogoSel = 0;
    bcJogoAberto = -1;
    bcJogoChipSel = -1;
    bcRolJogos = 0.0f;
    bcVelJogos = 0.0f;
    if (idx == BC_CAT_JOGOS) bcJogosIniciar(0);
  }
}
// Seleciona pela POSICAO na barra (setas, ponteiro), ja na ordem do perfil.
static void bcSelecionarPos(int pos) {
  int tot = bcTotalCats();
  if (pos >= tot) pos = tot - 1;
  if (pos < 0) pos = 0;
  bcSelecionarCat(bcCatNaPos(pos));
}
// Modo Simples: avanca/recua a categoria pela barra, PULANDO "Jogos de hoje"
// (a lista simples e so de canais). Da a volta nas pontas.
static void bcSimplesTrocarCat(int pos, int dir) {
  int tot = bcTotalCats();
  for (int passos = 0; passos < tot; passos++) {
    pos += dir;
    if (pos < 0) pos = tot - 1;
    else if (pos >= tot) pos = 0;
    if (bcCatNaPos(pos) != BC_CAT_JOGOS) { bcSelecionarPos(pos); return; }
  }
}
// AO ABRIR A TV AO VIVO: a categoria que o perfil pos em primeiro. So quando a
// primeira muda (primeira abertura, ou a pessoa trocou nos Ajustes): no resto
// do tempo a ultima categoria escolhida continua, como sempre foi.
static int bcPrimeiraAplicada = -1;
static void bcGradeEntrar(void) {
  int primeira = bcCatNaPos(0);
  if (primeira == bcPrimeiraAplicada) return;
  bcPrimeiraAplicada = primeira;
  bcSelecionarCat(primeira);
}

static void bcAlternarFavoritoAtual(void) {
  GCanal *c = bcListaCanal(bcGridFoco);
  if (!c) return;
  favAlternar(c);
  glem_aviso_curto(c->fav ? "\xe2\x98\x85 Adicionado aos Favoritos" : "Removido dos Favoritos");
  bcAjustarFoco();
}

// Botao "Modo": alterna Grade <-> Simples e salva no perfil (ajustes_ltv_modo).
static void bcAlternarModo(void) {
  int simples = !bcModoSimples();
  if (!simples) previewParar();   // saindo do Simples: fecha a previa (mini no guia)
  ajustes_ltv_modo_definir(simples);
  glem_aviso_curto(simples ? "Modo Simples (lista de canais)" : "Modo Grade");
  if (simples && bcCatSel == BC_CAT_JOGOS) bcSelecionarCat(BC_CAT_TODOS);
  bcZona = 1;
  bcAjustarFoco();
}

static int bcAreaDireitaTemItens(void) {
  return bcCatSel == BC_CAT_JOGOS ? (bcJogosVisiveisN() > 0) : (bcListaN() > 0);
}

static void bcJogoAbrirChip(int visIdx, int chipIdx) {
  const BcJogoChip *chips = NULL;
  int absIdx = bcJogosVisivelIdx(visIdx);
  int nc = absIdx >= 0 ? bcJogoChipsObter(absIdx, &chips) : 0;
  if (!chips || chipIdx < 0 || chipIdx >= nc) return;
  if (chips[chipIdx].canal) {
    guia_focar_id(chips[chipIdx].canal->id);
    pedirCanal(chips[chipIdx].canal);
    return;
  }
  bcJogoTermoBusca(chips[chipIdx].rotulo, buscaTexto, sizeof buscaTexto);
  buscaAbrir();
}

static void bcPonteiroSportFocar(int i, int b) {
  (void)b;
  int esp[BC_ESPORTE_MAX + 1];
  int cn = bcJogosSportChips(esp, NULL);
  if (i >= 0 && i < cn) {
    bcZona = 3;
    bcSportChipFoco = i;
  }
}
static void bcPonteiroSportAtivar(int i, int b) {
  (void)b;
  int esp[BC_ESPORTE_MAX + 1];
  int cn = bcJogosSportChips(esp, NULL);
  if (i >= 0 && i < cn) {
    bcZona = 3;
    bcSportChipFoco = i;
    bcSportFiltro = (bcSportFiltro == esp[i] && esp[i] >= 0) ? -1 : esp[i];
    bcJogoSel = 0; bcJogoAberto = -1; bcJogoChipSel = -1; bcRolJogos = 0.0f; bcVelJogos = 0.0f;
  }
}

static void bcPonteiroCatFocar(int i, int b) {
  (void)b;
  bcSelecionarPos(i);
  bcZona = 0;
}
static void bcPonteiroCatAtivar(int i, int b) {
  (void)b;
  bcSelecionarPos(i);
  bcZona = bcAreaDireitaTemItens() ? 1 : 0;
}

static void bcPonteiroTopoFocar(int i, int b) {
  (void)b;
  bcZona = 2;
  bcTopoFoco = i < 0 ? 0 : (i > 2 ? 2 : i);
}
static void bcPonteiroTopoAtivar(int i, int b) {
  (void)b;
  bcZona = 2;
  bcTopoFoco = i < 0 ? 0 : (i > 2 ? 2 : i);
  if (bcTopoFoco == 0) buscaAbrir();
  else if (bcTopoFoco == 2) bcAlternarModo();
  else if (bcCatSel == BC_CAT_JOGOS) {
    bcJogosIniciar(1);
    glem_aviso_curto("Atualizando jogos de hoje…");
  } else {
    guia_recarregar(0);
    glem_aviso_curto("Atualizando canais BestCine…");
  }
}

static void bcPonteiroJogoFocar(int i, int b) {
  (void)b;
  if (i < 0 || i >= bcJogosVisiveisN()) return;
  bcZona = 1;
  bcJogoSel = i;
  if (bcJogoAberto != i) bcJogoChipSel = -1;
}

static void bcPonteiroJogoAtivar(int i, int b) {
  (void)b;
  if (i < 0 || i >= bcJogosVisiveisN()) return;
  bcZona = 1;
  bcJogoSel = i;
  if (bcJogoAberto == i) {
    bcJogoAberto = -1;
    bcJogoChipSel = -1;
  } else {
    int absIdx = bcJogosVisivelIdx(i);
    bcJogoAberto = i;
    bcJogoChipSel = (absIdx >= 0 && bcJogoChipsObter(absIdx, NULL) > 0) ? 0 : -1;
  }
}

static void bcPonteiroJogoChipFocar(int packed, int b) {
  int j = packed / 32, c = packed % 32;
  int absIdx = bcJogosVisivelIdx(j);
  int nc = absIdx >= 0 ? bcJogoChipsObter(absIdx, NULL) : 0;
  (void)b;
  if (absIdx < 0 || c < 0 || c >= nc) return;
  bcZona = 1;
  bcJogoSel = j;
  bcJogoAberto = j;
  bcJogoChipSel = c;
}

static void bcPonteiroJogoChipAtivar(int packed, int b) {
  int j = packed / 32, c = packed % 32;
  (void)b;
  bcPonteiroJogoChipFocar(packed, b);
  bcJogoAbrirChip(j, c);
}

static void bcPonteiroCardFocar(int i, int b) {
  int n = bcListaN();
  (void)b;
  if (i < 0 || i >= n) return;
  bcZona = 1;
  bcGridFoco = i;
}
static void bcPonteiroCardAtivar(int i, int b) {
  int n = bcListaN();
  GCanal *c;
  (void)b;
  if (i < 0 || i >= n) return;
  bcZona = 1;
  bcGridFoco = i;
  c = bcListaCanal(i);
  if (c) {
    if (ponteiro_ok_longo()) bcAlternarFavoritoAtual();
    else pedirCanal(c);
  }
}

static void bcGradeAbrir(void) {
  bcOkDesde = 0;
  bcOkLongo = 0;
  bcJogosIniciar(0);
  bcJogosSincronizar();
  if (bcModoSimples() && bcCatSel == BC_CAT_JOGOS) bcSelecionarCat(BC_CAT_TODOS);
  bcAjustarFoco();
  if (bcModoSimples()) bcZona = 1;
  else bcZona = bcAreaDireitaTemItens() ? 1 : 0;
}

static float bcJogosYDe(int visIdx) {
  float y = 0.0f;
  int vn = bcJogosVisiveisN();
  for (int i = 0; i < visIdx && i < vn; i++) {
    y += (i == bcJogoAberto ? BC_JOGO_H_ABERTO : BC_JOGO_H_FECHADO) + BC_JOGO_GAP;
  }
  return y;
}

static void bcGradeAtualizar(float dt, Uint32 agora) {
  int tot = bcTotalCats();
  int n = bcListaN();
  bcJogosSincronizar();
  bcAjustarFoco();

  if (bcOkDesde && !bcOkLongo && segurar_venceu(agora, bcOkDesde, "guia-bc")) {
    bcOkLongo = 1;
    if (bcZona == 1 && bcCatSel != BC_CAT_JOGOS) bcAlternarFavoritoAtual();
  }

  if (bcModoSimples()) {
    int nn = bcListaN();
    float areaH = BC_S_LIST_BOT - BC_S_LIST_TOP;
    float passo = BC_S_ROW_H + BC_S_ROW_GAP;
    float totalH = (float)nn * passo;
    float alvo = (float)bcGridFoco * passo - areaH * 0.40f + BC_S_ROW_H * 0.5f;
    float maxR = totalH - areaH;
    if (maxR < 0.0f) maxR = 0.0f;
    if (alvo < 0.0f) alvo = 0.0f;
    if (alvo > maxR) alvo = maxR;
    bcRolLista = anim_mola2(&bcVelLista, bcRolLista, alvo, dt, NV_MOLA_SCROLL);
    return;
  }

  // Rolagem suave da sidebar de categorias
  {
    float areaH = BC_CAT_BOT - BC_CAT_TOP;
    float passo = BC_CAT_ROW + BC_CAT_GAP;
    float totalH = (float)tot * passo;
    float alvo = (float)bcPosDaCat(bcCatSel) * passo - areaH * 0.42f + BC_CAT_ROW * 0.5f;
    float maxR = totalH - areaH;
    if (maxR < 0.0f) maxR = 0.0f;
    if (alvo < 0.0f) alvo = 0.0f;
    if (alvo > maxR) alvo = maxR;
    bcRolCat = anim_mola2(&bcVelCat, bcRolCat, alvo, dt, NV_MOLA_SCROLL);
  }

  // Rolagem suave dos Jogos de hoje
  if (bcCatSel == BC_CAT_JOGOS) {
    int vn = bcJogosVisiveisN();
    float barH = bcJogosSportChips(NULL, NULL) > 0 ? 54.0f : 0.0f;
    float areaH = BC_GRID_BOT - (BC_GRID_TOP + barH);
    float totalH = bcJogosYDe(vn) + 40.0f;
    float selH = (bcJogoSel == bcJogoAberto) ? BC_JOGO_H_ABERTO : BC_JOGO_H_FECHADO;
    float alvo = bcJogosYDe(bcJogoSel) - areaH * 0.35f + selH * 0.5f;
    float maxR = totalH - areaH;
    if (maxR < 0.0f) maxR = 0.0f;
    if (alvo < 0.0f) alvo = 0.0f;
    if (alvo > maxR) alvo = maxR;
    bcRolJogos = anim_mola2(&bcVelJogos, bcRolJogos, alvo, dt, NV_MOLA_SCROLL);
    return;
  }

  // Rolagem suave da grade de 5 colunas
  {
    int linhas = (n + BC_COLS - 1) / BC_COLS;
    int lin = bcGridFoco / BC_COLS;
    float areaH = BC_GRID_BOT - BC_GRID_TOP;
    float passo = BC_CARD_H + BC_GAP_Y;
    float totalH = (float)linhas * passo;
    float alvo = (float)lin * passo - areaH * 0.30f;
    float maxR = totalH - areaH + 24.0f;
    if (maxR < 0.0f) maxR = 0.0f;
    if (alvo < 0.0f) alvo = 0.0f;
    if (alvo > maxR) alvo = maxR;
    bcRolGrid = anim_mola2(&bcVelGrid, bcRolGrid, alvo, dt, NV_MOLA_SCROLL);
  }
}

static int bcGradeEvento(const SDL_Event *e) {
  if (!bcGradeAtiva()) return 0;
  if (e->type == SDL_KEYUP) {
    SDL_Keycode k = e->key.keysym.sym;
    if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
      if (bcOkDesde && !bcOkLongo) {
        if (bcModoSimples()) {
          if (bcZona == 2) {
            if (bcTopoFoco == 0) buscaAbrir();
            else if (bcTopoFoco == 2) bcAlternarModo();
            else { guia_recarregar(0); glem_aviso_curto("Atualizando canais BestCine…"); }
          } else {
            GCanal *c = bcListaCanal(bcGridFoco);
            if (c) {
              if (!strcmp(c->id, player_id_canal()) &&
                  (player_mini_no_guia_ativo() || player_aberto()))
                pedirCanal(c);     // 2o OK no canal que ja esta na previa -> tela cheia
              else
                previewPedir(c);   // 1o OK (ou troca de canal) -> carrega na previa (1 conexao)
            }
          }
        } else if (bcZona == 1) {
          if (bcCatSel == BC_CAT_JOGOS) {
            int vn = bcJogosVisiveisN();
            if (bcJogoSel >= 0 && bcJogoSel < vn) {
              if (bcJogoAberto == bcJogoSel && bcJogoChipSel >= 0) {
                bcJogoAbrirChip(bcJogoSel, bcJogoChipSel);
              } else if (bcJogoAberto == bcJogoSel) {
                bcJogoAberto = -1;
                bcJogoChipSel = -1;
              } else {
                int absIdx = bcJogosVisivelIdx(bcJogoSel);
                bcJogoAberto = bcJogoSel;
                bcJogoChipSel = (absIdx >= 0 && bcJogoChipsObter(absIdx, NULL) > 0) ? 0 : -1;
              }
            }
          } else {
            GCanal *c = bcListaCanal(bcGridFoco);
            if (c) pedirCanal(c);
          }
        } else if (bcZona == 3) {
          bcPonteiroSportAtivar(bcSportChipFoco, 1);
        } else if (bcZona == 0) {
          if (bcAreaDireitaTemItens()) bcZona = 1;
        } else if (bcZona == 2) {
          if (bcTopoFoco == 0) buscaAbrir();
          else if (bcCatSel == BC_CAT_JOGOS) {
            bcJogosIniciar(1);
            glem_aviso_curto("Atualizando jogos de hoje…");
          } else {
            guia_recarregar(0);
            glem_aviso_curto("Atualizando canais BestCine…");
          }
        }
      }
      bcOkDesde = 0;
      bcOkLongo = 0;
    }
    return 1;
  }
  if (e->type != SDL_KEYDOWN) return 1;

  SDL_Keycode k = e->key.keysym.sym;
  if (k == SDLK_AC_BACK || k == SDLK_ESCAPE || k == SDLK_BACKSPACE ||
      k == SDLK_DELETE || e->key.keysym.scancode == NV_SCANCODE_BACK) {
    bcOkDesde = 0; bcOkLongo = 0;
    if (bcCatSel == BC_CAT_JOGOS && bcZona == 1 && bcJogoAberto >= 0) {
      bcJogoAberto = -1;
      bcJogoChipSel = -1;
      return 1;
    }
    sair();
    return 1;
  }

  if (k == SDLK_RETURN || k == SDLK_KP_ENTER) {
    if (!e->key.repeat) {
      bcOkDesde = SDL_GetTicks();
      if (!bcOkDesde) bcOkDesde = 1;
      bcOkLongo = 0;
    }
    return 1;
  }

  bcAjustarFoco();
  if (bcModoSimples()) {
    if (bcZona == 2) {
      if (k == SDLK_LEFT) { if (bcTopoFoco > 0) bcTopoFoco--; else bcZona = 1; }
      else if (k == SDLK_RIGHT) { if (bcTopoFoco < 2) bcTopoFoco++; }
      else if (k == SDLK_DOWN) bcZona = 1;
      return 1;
    }
    {
      int n = bcListaN();
      int pos = bcPosDaCat(bcCatSel);
      if (k == SDLK_LEFT) bcSimplesTrocarCat(pos, -1);
      else if (k == SDLK_RIGHT) bcSimplesTrocarCat(pos, +1);
      else if (k == SDLK_UP) { if (bcGridFoco > 0) bcGridFoco--; else { bcZona = 2; bcTopoFoco = 0; } }
      else if (k == SDLK_DOWN) { if (bcGridFoco + 1 < n) bcGridFoco++; }
      else if (k == SDLK_PAGEUP) { bcGridFoco -= 8; if (bcGridFoco < 0) bcGridFoco = 0; }
      else if (k == SDLK_PAGEDOWN) { bcGridFoco += 8; if (bcGridFoco >= n) bcGridFoco = n > 0 ? n - 1 : 0; }
    }
    return 1;
  }
  if (bcZona == 0) {
    int tot = bcTotalCats();
    int pos = bcPosDaCat(bcCatSel);
    if (k == SDLK_UP && pos > 0) bcSelecionarPos(pos - 1);
    else if (k == SDLK_DOWN && pos + 1 < tot) bcSelecionarPos(pos + 1);
    else if (k == SDLK_PAGEUP) bcSelecionarPos(pos - 8);
    else if (k == SDLK_PAGEDOWN) bcSelecionarPos(pos + 8);
    else if (k == SDLK_RIGHT) {
      if (bcAreaDireitaTemItens()) bcZona = 1;
      else if (bcCatSel == BC_CAT_JOGOS && bcJogosSportChips(NULL, NULL) > 0) bcZona = 3;
      else { bcZona = 2; bcTopoFoco = 0; }
    }
    return 1;
  }

  if (bcZona == 2) {
    if (k == SDLK_LEFT) {
      if (bcTopoFoco > 0) bcTopoFoco--;
      else bcZona = 0;
    } else if (k == SDLK_RIGHT) {
      if (bcTopoFoco < 2) bcTopoFoco++;
    } else if (k == SDLK_DOWN) {
      if (bcCatSel == BC_CAT_JOGOS && bcJogosSportChips(NULL, NULL) > 0) {
        bcZona = 3;
      } else if (bcAreaDireitaTemItens()) {
        bcZona = 1;
      } else {
        bcZona = 0;
      }
    }
    return 1;
  }

  if (bcZona == 3) {
    int chipsN = bcJogosSportChips(NULL, NULL);
    if (chipsN <= 0 || bcCatSel != BC_CAT_JOGOS) { bcZona = 1; return 1; }
    if (k == SDLK_LEFT) {
      if (bcSportChipFoco > 0) bcSportChipFoco--;
      else bcZona = 0;
    } else if (k == SDLK_RIGHT) {
      if (bcSportChipFoco + 1 < chipsN) bcSportChipFoco++;
    } else if (k == SDLK_UP) {
      bcZona = 2;
      bcTopoFoco = 0;
    } else if (k == SDLK_DOWN) {
      if (bcAreaDireitaTemItens()) bcZona = 1;
    }
    return 1;
  }

  if (bcCatSel == BC_CAT_JOGOS) {
    int vn = bcJogosVisiveisN();
    if (vn <= 0) { bcZona = 0; return 1; }
    int absSel = bcJogosVisivelIdx(bcJogoSel);
    int ncSel = absSel >= 0 ? bcJogoChipsObter(absSel, NULL) : 0;
    if (k == SDLK_LEFT) {
      if (bcJogoAberto == bcJogoSel && bcJogoChipSel > 0) bcJogoChipSel--;
      else bcZona = 0;
    } else if (k == SDLK_RIGHT) {
      if (bcJogoAberto == bcJogoSel && ncSel > 0) {
        if (bcJogoChipSel < 0) bcJogoChipSel = 0;
        else if (bcJogoChipSel + 1 < ncSel) bcJogoChipSel++;
      }
    } else if (k == SDLK_UP) {
      if (bcJogoAberto == bcJogoSel && bcJogoChipSel >= 0) {
        bcJogoChipSel = -1;
      } else if (bcJogoSel > 0) {
        bcJogoSel--;
        bcJogoChipSel = -1;
      } else if (bcJogosSportChips(NULL, NULL) > 0) {
        bcZona = 3;
      } else {
        bcZona = 2;
        bcTopoFoco = 0;
      }
    } else if (k == SDLK_DOWN) {
      if (bcJogoAberto == bcJogoSel && ncSel > 0 && bcJogoChipSel < 0) {
        bcJogoChipSel = 0;
      } else if (bcJogoSel + 1 < vn) {
        bcJogoSel++;
        bcJogoChipSel = -1;
      }
    } else if (k == SDLK_PAGEUP) {
      bcJogoSel -= 5;
      if (bcJogoSel < 0) bcJogoSel = 0;
      bcJogoChipSel = -1;
    } else if (k == SDLK_PAGEDOWN) {
      bcJogoSel += 5;
      if (bcJogoSel >= vn) bcJogoSel = vn - 1;
      bcJogoChipSel = -1;
    }
    return 1;
  }

  // bcZona == 1 (grade de canais em 5 colunas)
  {
    int n = bcListaN();
    if (n <= 0) { bcZona = 0; return 1; }
    int col = bcGridFoco % BC_COLS;
    if (k == SDLK_LEFT) {
      if (col > 0) bcGridFoco--;
      else bcZona = 0;
    } else if (k == SDLK_RIGHT) {
      if (bcGridFoco + 1 < n && col + 1 < BC_COLS) bcGridFoco++;
    } else if (k == SDLK_UP) {
      if (bcGridFoco >= BC_COLS) bcGridFoco -= BC_COLS;
      else { bcZona = 2; bcTopoFoco = 0; }
    } else if (k == SDLK_DOWN) {
      if (bcGridFoco + BC_COLS < n) bcGridFoco += BC_COLS;
      else if (bcGridFoco / BC_COLS < (n - 1) / BC_COLS) bcGridFoco = n - 1;
    } else if (k == SDLK_PAGEUP) {
      bcGridFoco -= BC_COLS * 3;
      if (bcGridFoco < 0) bcGridFoco = 0;
    } else if (k == SDLK_PAGEDOWN) {
      bcGridFoco += BC_COLS * 3;
      if (bcGridFoco >= n) bcGridFoco = n - 1;
    }
  }
  return 1;
}

static void bcDesenharJogos(float a) {
  int sportEsp[BC_ESPORTE_MAX + 1], sportCnt[BC_ESPORTE_MAX + 1];
  int chipsN = bcJogosSportChips(sportEsp, sportCnt);
  float listTop = BC_GRID_TOP + (chipsN > 0 ? 54.0f : 0.0f);
  int vn = bcJogosVisiveisN();

  if (chipsN > 0) {
    float cx = BC_MAIN_X;
    for (int ci = 0; ci < chipsN; ci++) {
      char rot[64];
      TxtLinha cl;
      float cw;
      GfxRect chip;
      int ativo = (sportEsp[ci] == bcSportFiltro);
      int foc = (bcZona == 3 && bcSportChipFoco == ci);
      if (sportEsp[ci] < 0) snprintf(rot, sizeof rot, "Todos (%d)", sportCnt[ci]);
      else snprintf(rot, sizeof rot, "%s (%d)", bcEsporteNome(sportEsp[ci]), sportCnt[ci]);
      cl = txt_linha_corta(TXT_CAPTION, rot,
                           ativo || foc ? 245 : 186, ativo || foc ? 247 : 198, ativo || foc ? 252 : 216, 255, 220.0f);
      cw = (float)cl.w + 28.0f;
      if (cx + cw > BC_MAIN_X + BC_MAIN_W) break;
      chip = (GfxRect){ cx, BC_GRID_TOP, cw, 40.0f };
      if (a > 0.99f) {
        ponteiro_alvo_faixa(chip.x, chip.y, chip.w, chip.h, BC_GRID_TOP - 4.0f, BC_GRID_TOP + 46.0f,
                            bcPonteiroSportFocar, bcPonteiroSportAtivar, ci, 0);
      }
      gfx_cor(chip, 0.5f,
              foc ? 0.118f : (ativo ? 0.090f : 0.063f),
              foc ? 0.420f : (ativo ? 0.250f : 0.086f),
              foc ? 1.0f   : (ativo ? 0.520f : 0.145f), a);
      if (foc) gfx_anel(chip, 0.5f, 2.5f, 1.0f, 1.0f, 1.0f, 0.92f * a);
      else if (ativo) gfx_anel(chip, 0.5f, 1.5f, 0.231f, 0.510f, 0.965f, 0.85f * a);
      else gfx_anel(chip, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.10f * a);
      txt_desenhar_alpha(cl, chip.x + 14.0f, chip.y + (chip.h - (float)cl.h) * 0.5f, a);
      cx += cw + 10.0f;
    }
  }

  gfx_recorte(BC_MAIN_X - 8.0f, listTop - 8.0f, BC_MAIN_W + 16.0f, BC_GRID_BOT - listTop + 16.0f);
  if (bcJogosPubCarregando && bcJogosPubN == 0) {
    TxtLinha l = txt_linha_corta(TXT_BODY, "Carregando jogos de hoje…", 160, 174, 192, 255, BC_MAIN_W - 80.0f);
    txt_desenhar_alpha(l, BC_MAIN_X + (BC_MAIN_W - (float)l.w) * 0.5f, listTop + 200.0f, a);
    gfx_sem_recorte();
    return;
  }
  if (bcJogosPubFalhou && bcJogosPubN == 0) {
    TxtLinha l = txt_linha_corta(TXT_BODY, "Não foi possível carregar os jogos de hoje. Pressione Atualizar.", 160, 174, 192, 255, BC_MAIN_W - 80.0f);
    txt_desenhar_alpha(l, BC_MAIN_X + (BC_MAIN_W - (float)l.w) * 0.5f, listTop + 200.0f, a);
    gfx_sem_recorte();
    return;
  }
  if (vn == 0) {
    char msg[128];
    if (bcJogosDispN == 0 || bcSportFiltro < 0) {
      snprintf(msg, sizeof msg, "Nenhum jogo com transmiss\xc3\xa3o dispon\xc3\xadvel nos seus canais agora.");
    } else {
      snprintf(msg, sizeof msg, "Nenhum evento de %s dispon\xc3\xadvel nos seus canais.", bcEsporteNome(bcSportFiltro));
    }
    TxtLinha l = txt_linha_corta(TXT_BODY, msg, 160, 174, 192, 255, BC_MAIN_W - 80.0f);
    txt_desenhar_alpha(l, BC_MAIN_X + (BC_MAIN_W - (float)l.w) * 0.5f, listTop + 200.0f, a);
    gfx_sem_recorte();
    return;
  }

  for (int j = 0; j < vn; j++) {
    int absIdx = bcJogosVisivelIdx(j);
    const BcJogo *m = absIdx >= 0 ? &bcJogosPub[absIdx] : NULL;
    if (!m) continue;
    int aberto = (j == bcJogoAberto);
    int focCard = (bcZona == 1 && j == bcJogoSel && (!aberto || bcJogoChipSel < 0));
    float h = aberto ? BC_JOGO_H_ABERTO : BC_JOGO_H_FECHADO;
    float y = listTop + bcJogosYDe(j) - bcRolJogos;
    GfxRect card = { BC_MAIN_X, y, BC_MAIN_W, h };

    if (y + h < listTop - 10.0f) continue;
    if (y > BC_GRID_BOT + 10.0f) break;

    if (a > 0.99f) {
      ponteiro_alvo_faixa(card.x, card.y, card.w, aberto ? BC_JOGO_H_FECHADO : h,
                          listTop, BC_GRID_BOT,
                          bcPonteiroJogoFocar, bcPonteiroJogoAtivar, j, 0);
    }

    gfx_cor(card, 16.0f / card.h,
            focCard || aberto ? 0.086f : 0.063f,
            focCard || aberto ? 0.133f : 0.086f,
            focCard || aberto ? 0.212f : 0.145f, a);
    if (focCard) {
      gfx_anel(card, 16.0f / card.h, 3.0f, 0.231f, 0.510f, 0.965f, a);
    } else if (m->estado == BC_JOGO_VIVO) {
      gfx_anel(card, 16.0f / card.h, 1.8f, 0.176f, 0.831f, 0.749f, 0.55f * a);
    } else {
      gfx_anel(card, 16.0f / card.h, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f * a);
    }

    // Cabecalho da liga + hora/status ao vivo
    {
      float lx = BC_MAIN_X + 22.0f;
      if (m->ligaLogo[0]) {
        guia_logo_desenhar(m->ligaLogo, m->liga,
                           (GfxRect){ lx, y + 14.0f, 26.0f, 26.0f }, 26.0f, 26.0f, 0.5f, a);
        lx += 36.0f;
      }
      {
        char ligaTit[112];
        if (!bcJogoEsporteEh(m, "futebol")) {
          snprintf(ligaTit, sizeof ligaTit, "%s \xc2\xb7 %s", bcEsporteNome(m->esporte), m->liga);
        } else {
          snprintf(ligaTit, sizeof ligaTit, "%s", m->liga);
        }
        TxtLinha lg = txt_linha_corta(TXT_CAPTION, ligaTit, 160, 178, 200, 255, 900.0f);
        txt_desenhar_alpha(lg, lx, y + 15.0f, a);
      }
      {
        char stBuf[40];
        int vivo = (m->estado == BC_JOGO_VIVO);
        int fim = (m->estado == BC_JOGO_FIM);
        if (vivo) snprintf(stBuf, sizeof stBuf, "\xe2\x97\x8f %s", m->status[0] ? m->status : "AO VIVO");
        else if (fim) snprintf(stBuf, sizeof stBuf, "%s", m->status[0] ? m->status : "FIM");
        else snprintf(stBuf, sizeof stBuf, "%s", m->hora);
        if (stBuf[0]) {
          TxtLinha st = txt_linha(TXT_CAPTION, stBuf,
                                  vivo ? 94 : (fim ? 148 : 244),
                                  vivo ? 234 : (fim ? 163 : 246),
                                  vivo ? 212 : (fim ? 184 : 252), 255);
          txt_desenhar_alpha(st, BC_MAIN_X + BC_MAIN_W - 24.0f - (float)st.w, y + 15.0f, a);
        }
      }
    }

    // Times (casa e visitante)
    for (int t = 0; t < 2; t++) {
      const char *tn = t == 0 ? m->casa : m->fora;
      const char *tl = t == 0 ? m->casaLogo : m->foraLogo;
      const char *tp = t == 0 ? m->casaPlacar : m->foraPlacar;
      float ty = y + 54.0f + (float)t * 42.0f;
      if (!tn[0]) continue;
      if (tl[0]) {
        guia_logo_desenhar(tl, tn, (GfxRect){ BC_MAIN_X + 22.0f, ty + 2.0f, 30.0f, 30.0f }, 30.0f, 30.0f, 0.5f, a);
      } else {
        gfx_cor((GfxRect){ BC_MAIN_X + 26.0f, ty + 6.0f, 22.0f, 22.0f }, 0.5f, 1.0f, 1.0f, 1.0f, 0.14f * a);
      }
      {
        TxtLinha nl = txt_linha_corta(TXT_BODY, tn, 244, 246, 250, 255, BC_MAIN_W - 180.0f);
        txt_desenhar_alpha(nl, BC_MAIN_X + 64.0f, ty + 2.0f, a);
      }
      if (tp[0]) {
        TxtLinha pl = txt_linha(TXT_HEADLINE, tp, 255, 255, 255, 255);
        txt_desenhar_alpha(pl, BC_MAIN_X + BC_MAIN_W - 28.0f - (float)pl.w, ty, a);
      }
    }

    // Area expandida: CONFIRMADO NO EPG / PASSA NA TV EM
    if (aberto) {
      const BcJogoChip *chips = NULL;
      int nChips = bcJogoChipsObter(absIdx, &chips);
      int temConfirmado = (nChips > 0 && chips && chips[0].confirmadoEpg);
      float divY = y + 146.0f;
      float chipY = y + 162.0f;
      float cx = BC_MAIN_X + 22.0f;
      gfx_cor((GfxRect){ BC_MAIN_X + 22.0f, divY, BC_MAIN_W - 44.0f, 1.0f }, 0.0f, 1.0f, 1.0f, 1.0f, 0.10f * a);
      {
        TxtLinha lb = txt_linha(TXT_MINI,
                                temConfirmado ? "\xe2\x9c\x93 CONFIRMADO NO EPG:" : "PASSA NA TV EM:",
                                temConfirmado ? 94 : 148,
                                temConfirmado ? 234 : 163,
                                temConfirmado ? 212 : 184, 255);
        txt_desenhar_alpha(lb, cx, chipY + 10.0f, a);
        cx += (float)lb.w + 16.0f;
      }
      if (nChips <= 0 || !chips) {
        TxtLinha vazio = txt_linha(TXT_MINI, "Transmiss\xc3\xa3o no Brasil n\xc3\xa3o confirmada na grade dos canais.", 148, 163, 184, 255);
        txt_desenhar_alpha(vazio, cx, chipY + 10.0f, a);
      } else {
        for (int c = 0; c < nChips; c++) {
          const BcJogoChip *ch = &chips[c];
          GCanal *hit = ch->canal;
          int focChip = (bcZona == 1 && j == bcJogoSel && bcJogoChipSel == c);
          char rot[112];
          TxtLinha cl;
          float cw;
          GfxRect chip;
          if (ch->confirmadoEpg) {
            snprintf(rot, sizeof rot, "\xe2\x9c\x93 \xe2\x96\xb6 %s", ch->rotulo);
          } else if (ch->conflitoEpg && ch->epgNota[0]) {
            snprintf(rot, sizeof rot, "! %s (EPG: %.22s)", ch->rotulo, ch->epgNota);
          } else {
            snprintf(rot, sizeof rot, "%s %s", hit ? "\xe2\x96\xb6" : "\xe2\x80\xa2", ch->rotulo);
          }
          cl = txt_linha_corta(TXT_CAPTION, rot,
                               ch->conflitoEpg ? 253 : (hit ? 153 : 226),
                               ch->conflitoEpg ? 230 : (hit ? 246 : 232),
                               ch->conflitoEpg ? 138 : (hit ? 228 : 240),
                               255, 320.0f);
          cw = (float)cl.w + 28.0f;
          if (cx + cw > BC_MAIN_X + BC_MAIN_W - 20.0f) break;
          chip = (GfxRect){ cx, chipY, cw, 40.0f };
          if (a > 0.99f) {
            ponteiro_alvo_faixa(chip.x, chip.y, chip.w, chip.h, BC_GRID_TOP, BC_GRID_BOT,
                                bcPonteiroJogoChipFocar, bcPonteiroJogoChipAtivar, j * 32 + c, 0);
          }
          gfx_cor(chip, 0.5f,
                  focChip ? 0.118f : (ch->conflitoEpg ? 0.227f : (hit ? 0.059f : 1.0f)),
                  focChip ? 0.420f : (ch->conflitoEpg ? 0.165f : (hit ? 0.208f : 1.0f)),
                  focChip ? 1.0f   : (ch->conflitoEpg ? 0.078f : (hit ? 0.251f : 1.0f)),
                  (focChip || hit || ch->conflitoEpg) ? a : (0.08f * a));
          if (focChip) {
            gfx_anel(chip, 0.5f, 2.5f, 1.0f, 1.0f, 1.0f, 0.95f * a);
          } else if (ch->conflitoEpg) {
            gfx_anel(chip, 0.5f, 1.2f, 0.961f, 0.620f, 0.043f, 0.65f * a);
          } else if (ch->confirmadoEpg) {
            gfx_anel(chip, 0.5f, 1.5f, 0.176f, 0.831f, 0.749f, 0.85f * a);
          } else if (hit) {
            gfx_anel(chip, 0.5f, 1.2f, 0.176f, 0.831f, 0.749f, 0.65f * a);
          } else {
            gfx_anel(chip, 0.5f, 1.0f, 1.0f, 1.0f, 1.0f, 0.14f * a);
          }
          txt_desenhar_alpha(cl, chip.x + 14.0f, chip.y + (chip.h - (float)cl.h) * 0.5f, a);
          cx += cw + 10.0f;
        }
      }
    }
  }

  // Rodape da fonte abaixo do ultimo card visivel
  {
    float fy = listTop + bcJogosYDe(vn) - bcRolJogos + 4.0f;
    if (fy >= listTop && fy < BC_GRID_BOT - 24.0f) {
      const char *fonteTxt = (bcJogosPubFonte == BC_JOGOS_FONTE_SERVIDOR)
        ? "Jogos e canais: BestCine (FutebolnaTV, ESPN e grade ao vivo)."
        : (bcJogosPubFonte == BC_JOGOS_FONTE_HIBRIDO)
          ? "Jogos e canais: FutebolnaTV e ESPN."
          : (bcJogosPubFonte == BC_JOGOS_FONTE_ESPN) ? "Placares e eventos: ESPN." : "Jogos e canais: FutebolnaTV.";
      TxtLinha ft = txt_linha(TXT_MINI, fonteTxt, 148, 163, 184, 255);
      txt_desenhar_alpha(ft, BC_MAIN_X + 6.0f, fy, a);
    }
  }
  gfx_sem_recorte();
}

// Botoes do topo (Buscar / Atualizar / Modo), identicos nos dois modos.
static void bcTopoBotoes(float a) {
  float dir = BC_MAIN_X + BC_MAIN_W;
  GfxRect bm = { dir - 150.0f, BC_TOP_Y + 10.0f, 150.0f, 52.0f };
  GfxRect b2 = { dir - 150.0f - 16.0f - 188.0f, BC_TOP_Y + 10.0f, 188.0f, 52.0f };
  GfxRect b1 = { b2.x - 16.0f - 170.0f, BC_TOP_Y + 10.0f, 170.0f, 52.0f };
  int f1 = (bcZona == 2 && bcTopoFoco == 0);
  int f2 = (bcZona == 2 && bcTopoFoco == 1);
  int fm = (bcZona == 2 && bcTopoFoco == 2);
  if (a > 0.99f) {
    ponteiro_alvo_faixa(b1.x, b1.y, b1.w, b1.h, 0.0f, NV_TELA_H,
                        bcPonteiroTopoFocar, bcPonteiroTopoAtivar, 0, 0);
    ponteiro_alvo_faixa(b2.x, b2.y, b2.w, b2.h, 0.0f, NV_TELA_H,
                        bcPonteiroTopoFocar, bcPonteiroTopoAtivar, 1, 0);
    ponteiro_alvo_faixa(bm.x, bm.y, bm.w, bm.h, 0.0f, NV_TELA_H,
                        bcPonteiroTopoFocar, bcPonteiroTopoAtivar, 2, 0);
  }
  gfx_cor(b1, 14.0f / b1.h, f1 ? 0.118f : 0.082f, f1 ? 0.420f : 0.106f, f1 ? 1.0f : 0.165f, a);
  gfx_anel(b1, 14.0f / b1.h, f1 ? 2.5f : 1.2f, 1.0f, 1.0f, 1.0f, (f1 ? 0.90f : 0.12f) * a);
  gfx_icone((GfxRect){ b1.x + 20.0f, b1.y + 14.0f, 24.0f, 24.0f }, "aj_search", 0.95f, 0.96f, 1.0f, a);
  { TxtLinha l = txt_linha(TXT_CAPTION, "Buscar", 245, 247, 250, 255);
    txt_desenhar_alpha(l, b1.x + 54.0f, b1.y + (b1.h - (float)l.h) * 0.5f, a); }
  gfx_cor(b2, 14.0f / b2.h, f2 ? 0.118f : 0.082f, f2 ? 0.420f : 0.106f, f2 ? 1.0f : 0.165f, a);
  gfx_anel(b2, 14.0f / b2.h, f2 ? 2.5f : 1.2f, 1.0f, 1.0f, 1.0f, (f2 ? 0.90f : 0.12f) * a);
  gfx_icone((GfxRect){ b2.x + 20.0f, b2.y + 14.0f, 24.0f, 24.0f }, "aj_rotate-cw", 0.95f, 0.96f, 1.0f, a);
  { TxtLinha l = txt_linha(TXT_CAPTION, "Atualizar", 245, 247, 250, 255);
    txt_desenhar_alpha(l, b2.x + 54.0f, b2.y + (b2.h - (float)l.h) * 0.5f, a); }
  gfx_cor(bm, 14.0f / bm.h, fm ? 0.118f : 0.082f, fm ? 0.420f : 0.106f, fm ? 1.0f : 0.165f, a);
  gfx_anel(bm, 14.0f / bm.h, fm ? 2.5f : 1.2f, 1.0f, 1.0f, 1.0f, (fm ? 0.90f : 0.12f) * a);
  { TxtLinha l = txt_linha(TXT_CAPTION, "Modo", 245, 247, 250, 255);
    txt_desenhar_alpha(l, bm.x + (bm.w - (float)l.w) * 0.5f, bm.y + (bm.h - (float)l.h) * 0.5f, a); }
}

// Titulo do programa "agora" do canal (EPG XMLTV ou grade do servidor BestCine).
// Pode devolver buf (preenchido) ou um ponteiro para a descricao do canal.
static const char *bcProgAgora(GCanal *c, time_t agoraT, char *buf, size_t cap) {
  int epgIdx;
  EpgProg ep;
  const char *descBc;
  if (!c) return "";
  epgIdx = epgDo(c);
  if (epgIdx >= 0 && epg_agora(epgIdx, agoraT - fusoDe(c), &ep) && ep.titulo && ep.titulo[0])
    return ep.titulo;
  descBc = bcDescProgramacao(c);
  if (descBc) {
    char hi[12], hf[12];
    float pr;
    if (bcExtrairEpgBarra(descBc, agoraT, buf, cap, hi, sizeof hi, hf, sizeof hf, &pr))
      return buf;
    { const char *nl = strpbrk(descBc, "\r\n");
      if (nl) { size_t k = (size_t)(nl - descBc); if (k >= cap) k = cap - 1; memcpy(buf, descBc, k); buf[k] = 0; return buf; } }
    return descBc;
  }
  return (c->cat >= 0 && c->cat < nCats) ? cats[c->cat].nome : "Ao vivo";
}

// MODO SIMPLES: lista de canais a esquerda (com seletor de categoria no topo) +
// painel do canal a direita (previa de video sob demanda — OK carrega, OK de
// novo abre em tela cheia).
static void bcSimplesDesenhar(float a, Uint32 agora) {
  time_t agoraT = time(NULL);
  int n;
  GCanal *sel;

  bcJogosSincronizar();
  if (bcCatSel == BC_CAT_JOGOS) bcSelecionarCat(BC_CAT_TODOS);
  bcAjustarFoco();
  n = bcListaN();

  gfx_cor((GfxRect){ 0.0f, 0.0f, NV_TELA_W, NV_TELA_H }, 0.0f, 0.035f, 0.047f, 0.078f, 1.0f);

  // Cabecalho
  {
    TxtLinha tit = txt_linha(TXT_ILHA_TITULO, "TV ao Vivo", 245, 247, 250, 255);
    char sub[64];
    TxtLinha st;
    txt_desenhar_alpha(tit, BC_S_LIST_X, BC_TOP_Y + 2.0f, a);
    if (estado == G_BAIXANDO && nCanais == 0) snprintf(sub, sizeof sub, "Carregando canais…");
    else snprintf(sub, sizeof sub, "%d canais", nCanais);
    st = txt_linha(TXT_CAPTION, sub, 148, 163, 184, 255);
    txt_desenhar_alpha(st, BC_S_LIST_X, BC_TOP_Y + 46.0f, a);
  }
  bcTopoBotoes(a);

  // Chip de categoria (seletor horizontal com setas)
  {
    GfxRect chip = { BC_S_LIST_X, BC_S_CHIP_Y, BC_S_LIST_W, BC_S_CHIP_H };
    TxtLinha nome, ae, ad;
    char cab[80];
    gfx_cor(chip, 12.0f / chip.h, 0.075f, 0.098f, 0.153f, 0.96f * a);
    gfx_anel(chip, 12.0f / chip.h, 1.2f, 1.0f, 1.0f, 1.0f, 0.12f * a);
    ae = txt_linha(TXT_HEADLINE, "\xe2\x97\x80", 150, 170, 205, 255);
    ad = txt_linha(TXT_HEADLINE, "\xe2\x96\xb6", 150, 170, 205, 255);
    txt_desenhar_alpha(ae, chip.x + 20.0f, chip.y + (chip.h - (float)ae.h) * 0.5f, a);
    txt_desenhar_alpha(ad, chip.x + chip.w - 20.0f - (float)ad.w, chip.y + (chip.h - (float)ad.h) * 0.5f, a);
    snprintf(cab, sizeof cab, "%s  (%d)", bcCatNome(bcCatSel), bcCatContagem(bcCatSel));
    nome = txt_linha_corta(TXT_HEADLINE, cab, 245, 247, 252, 255, chip.w - 120.0f);
    txt_desenhar_alpha(nome, chip.x + (chip.w - (float)nome.w) * 0.5f, chip.y + (chip.h - (float)nome.h) * 0.5f, a);
  }

  // Lista de canais
  gfx_recorte(BC_S_LIST_X - 8.0f, BC_S_LIST_TOP - 8.0f, BC_S_LIST_W + 16.0f, (BC_S_LIST_BOT - BC_S_LIST_TOP) + 16.0f);
  if (n == 0) {
    const char *msg = (estado == G_BAIXANDO) ? "Carregando canais BestCine…"
      : (bcCatSel == BC_CAT_FAV) ? "Nenhum canal favorito ainda."
      : (bcCatSel == BC_CAT_REC) ? "Nenhum canal assistido recentemente."
      : "Nenhum canal nesta categoria.";
    TxtLinha l = txt_linha_corta(TXT_BODY, msg, 160, 174, 192, 255, BC_S_LIST_W - 40.0f);
    txt_desenhar_alpha(l, BC_S_LIST_X + 18.0f, BC_S_LIST_TOP + 36.0f, a);
  } else {
    float passo = BC_S_ROW_H + BC_S_ROW_GAP;
    for (int i = 0; i < n; i++) {
      float y = BC_S_LIST_TOP + (float)i * passo - bcRolLista;
      GfxRect r = { BC_S_LIST_X, y, BC_S_LIST_W, BC_S_ROW_H };
      GCanal *c = bcListaCanal(i);
      int foc = (bcZona == 1 && i == bcGridFoco);
      char buf[180];
      const char *prog;
      if (!c) continue;
      if (y + BC_S_ROW_H < BC_S_LIST_TOP - 10.0f) continue;
      if (y > BC_S_LIST_BOT + 10.0f) break;
      if (a > 0.99f)
        ponteiro_alvo_faixa(r.x, r.y, r.w, r.h, BC_S_LIST_TOP, BC_S_LIST_BOT,
                            bcPonteiroCardFocar, bcPonteiroCardAtivar, i, 0);
      if (foc) {
        gfx_cor(r, 12.0f / r.h, 0.118f, 0.420f, 1.0f, 0.90f * a);
        gfx_anel(r, 12.0f / r.h, 2.5f, 1.0f, 1.0f, 1.0f, 0.90f * a);
      } else {
        gfx_cor(r, 12.0f / r.h, 1.0f, 1.0f, 1.0f, 0.03f * a);
      }
      guia_logo_desenhar(logoDe(c), c->nome,
                         (GfxRect){ r.x + 14.0f, r.y + 12.0f, 84.0f, BC_S_ROW_H - 24.0f },
                         84.0f, BC_S_ROW_H - 24.0f, 0.5f, a);
      {
        TxtLinha nm = txt_linha_corta(TXT_BODY, c->nome,
                                      foc ? 255 : 236, foc ? 255 : 241, foc ? 255 : 248, 255, r.w - 150.0f);
        txt_desenhar_alpha(nm, r.x + 112.0f, r.y + 14.0f, a);
      }
      prog = bcProgAgora(c, agoraT, buf, sizeof buf);
      if (prog && prog[0]) {
        TxtLinha pr = txt_linha_corta(TXT_MINI, prog, foc ? 210 : 165, foc ? 222 : 180, foc ? 240 : 202, 255, r.w - 150.0f);
        txt_desenhar_alpha(pr, r.x + 112.0f, r.y + 44.0f, a);
      }
      if (c->fav) {
        TxtLinha stf = txt_linha(TXT_CAPTION, "\xe2\x98\x85", 250, 204, 21, 255);
        txt_desenhar_alpha(stf, r.x + r.w - 30.0f, r.y + 14.0f, a);
      }
    }
  }
  gfx_sem_recorte();

  // Painel do canal (direita): o VIDEO da previa quando ha sessao "mini no
  // guia" (OK carregou o canal), senao o logo do canal. O painel reflete o
  // canal DA PREVIA se houver sessao; senao, o canal em foco na lista (o que
  // o OK vai carregar). Navegar a lista nao abre stream — so o OK abre.
  {
    GfxRect pv;
    GCanal *pvc = (player_mini_no_guia_ativo() && previewId[0]) ? canalPorId(previewId) : NULL;
    int temVideo;
    float raio;
    bcSimplesPvRect(&pv);
    raio = 16.0f / pv.h;
    sel = pvc ? pvc : ((n > 0) ? bcListaCanal(bcGridFoco) : NULL);
    temVideo = (pvc && sel == pvc &&
                !player_janela_animando(NULL, NULL, NULL, NULL) &&
                video_pronto() && !player_carregando());
    if (temVideo) {
      gfx_furo_raio(pv, raio);   // abre o buraco: o video (plano nativo) aparece atras do GL
      guia_selo_ao_vivo(pv.x + 24.0f, pv.y + pv.h - 56.0f, a);
    } else {
      gfx_cor(pv, raio, 0.043f, 0.063f, 0.106f, 0.92f * a);
      gfx_anel(pv, raio, 1.2f, 1.0f, 1.0f, 1.0f, 0.10f * a);
      if (sel)
        guia_logo_desenhar(logoDe(sel), sel->nome,
                           (GfxRect){ pv.x + pv.w * 0.5f - 200.0f, pv.y + pv.h * 0.5f - 110.0f, 400.0f, 220.0f },
                           400.0f, 200.0f, 1.0f, a);
      if (pvc && sel == pvc) {   // pediu a previa, mas o quadro ainda nao chegou
        TxtLinha ld = txt_linha(TXT_CAPTION, "Carregando canal\xe2\x80\xa6", 190, 202, 222, 255);
        txt_desenhar_alpha(ld, pv.x + 24.0f, pv.y + pv.h - 48.0f, a);
      }
    }
    if (sel) {
      char buf[180];
      const char *prog;
      float ty = pv.y + pv.h + 22.0f;
      TxtLinha nm = txt_linha_corta(TXT_ILHA_TITULO, sel->nome, 245, 247, 252, 255, pv.w);
      txt_desenhar_alpha(nm, pv.x, ty, a);
      prog = bcProgAgora(sel, agoraT, buf, sizeof buf);
      if (prog && prog[0]) {
        TxtLinha pr = txt_linha_corta(TXT_BODY, prog, 170, 186, 210, 255, pv.w);
        txt_desenhar_alpha(pr, pv.x, ty + 46.0f, a);
      }
      {
        const char *d = temVideo
          ? "OK Tela cheia  \xc2\xb7  Segurar OK \xe2\x98\x85 Favoritar"
          : "OK Ver aqui  \xc2\xb7  OK de novo: tela cheia";
        TxtLinha dic = txt_linha(TXT_CAPTION, d, 148, 163, 184, 255);
        txt_desenhar_alpha(dic, pv.x, ty + 96.0f, a);
      }
    } else {
      TxtLinha l = txt_linha(TXT_BODY, "Selecione um canal e pressione OK.", 160, 174, 192, 255);
      txt_desenhar_alpha(l, pv.x, pv.y + pv.h + 22.0f, a);
    }
  }

  // Rodape contextual
  {
    const char *dicaStr = (bcZona == 2)
      ? "\xe2\x97\x80\xe2\x96\xb6 Entre os bot\xc3\xb5" "es  \xc2\xb7  OK Acionar  \xc2\xb7  \xe2\x96\xbc Voltar \xc3\xa0 lista  \xc2\xb7  Voltar Sair"
      : "OK Ver no painel  \xc2\xb7  OK de novo Tela cheia  \xc2\xb7  Segurar OK \xe2\x98\x85 Favorito  \xc2\xb7  \xe2\x97\x80\xe2\x96\xb6 Categorias  \xc2\xb7  \xe2\x96\xb2 Buscar / Atualizar / Modo  \xc2\xb7  Voltar Sair";
    TxtLinha dica = txt_linha(TXT_MINI, dicaStr, 148, 163, 184, 255);
    txt_desenhar_alpha(dica, BC_S_LIST_X, 1028.0f, 0.88f * a);
  }

  (void)agora;
  buscaDesenhar(agora);
}

static void bcGradeDesenhar(float a, Uint32 agora) {
  if (bcModoSimples()) { bcSimplesDesenhar(a, agora); return; }
  time_t agoraT = time(NULL);
  int tot = bcTotalCats();
  int n = bcListaN();
  int i;
  bcJogosSincronizar();
  bcAjustarFoco();

  // Fundo escuro BestCine (#090C14)
  gfx_cor((GfxRect){ 0.0f, 0.0f, NV_TELA_W, NV_TELA_H }, 0.0f, 0.035f, 0.047f, 0.078f, 1.0f);

  // ---------------- SIDEBAR ESQUERDA DE CATEGORIAS ----------------
  {
    GfxRect side = { BC_SIDE_X, BC_SIDE_Y, BC_SIDE_W, BC_SIDE_H };
    gfx_cor(side, 18.0f / side.h, 0.055f, 0.075f, 0.122f, 0.96f * a);
    gfx_anel(side, 18.0f / side.h, 1.5f, 1.0f, 1.0f, 1.0f, 0.08f * a);

    // Cabecalho da sidebar
    {
      GfxRect icoBox = { side.x + 20.0f, side.y + 20.0f, 44.0f, 44.0f };
      TxtLinha tit = txt_linha(TXT_HEADLINE, "TV ao Vivo", 244, 246, 250, 255);
      char sub[64];
      TxtLinha st;
      gfx_cor(icoBox, 12.0f / icoBox.h, 0.118f, 0.420f, 1.0f, 0.22f * a);
      gfx_icone((GfxRect){ icoBox.x + 9.0f, icoBox.y + 9.0f, 26.0f, 26.0f },
                "aj_tv-minimal-play", 0.35f, 0.65f, 1.0f, a);
      txt_desenhar_alpha(tit, icoBox.x + 56.0f, icoBox.y - 2.0f, a);
      if (estado == G_BAIXANDO && nCanais == 0) snprintf(sub, sizeof sub, "Carregando canais…");
      else snprintf(sub, sizeof sub, "%d canais", nCanais);
      st = txt_linha(TXT_MINI, sub, 148, 163, 184, 255);
      txt_desenhar_alpha(st, icoBox.x + 56.0f, icoBox.y + 30.0f, a);
    }

    // Lista rolavel de categorias
    gfx_recorte(side.x + 8.0f, BC_CAT_TOP, side.w - 16.0f, BC_CAT_BOT - BC_CAT_TOP);
    for (i = 0; i < tot; i++) {
      float passo = BC_CAT_ROW + BC_CAT_GAP;
      float y = BC_CAT_TOP + (float)i * passo - bcRolCat;
      GfxRect r = { side.x + 14.0f, y, side.w - 28.0f, BC_CAT_ROW };
      int c = bcCatNaPos(i);   // linha i da barra, categoria c
      int sel = (c == bcCatSel);
      int foc = (sel && bcZona == 0);
      char cnt[16];
      TxtLinha tc, tn;
      if (y + BC_CAT_ROW < BC_CAT_TOP - 8.0f) continue;
      if (y > BC_CAT_BOT + 8.0f) break;
      if (a > 0.99f)
        ponteiro_alvo_faixa(r.x, r.y, r.w, r.h, BC_CAT_TOP, BC_CAT_BOT,
                            bcPonteiroCatFocar, bcPonteiroCatAtivar, i, 0);
      if (sel) {
        gfx_cor(r, 12.0f / r.h, 0.118f, 0.420f, 1.0f, (foc ? 1.0f : 0.80f) * a);
        if (foc) gfx_anel(r, 12.0f / r.h, 2.5f, 1.0f, 1.0f, 1.0f, 0.90f * a);
      } else {
        gfx_cor(r, 12.0f / r.h, 1.0f, 1.0f, 1.0f, 0.03f * a);
      }
      if (c != BC_CAT_JOGOS || bcJogosPubPronto) {
        snprintf(cnt, sizeof cnt, "%d", bcCatContagem(c));
        tc = txt_linha(TXT_MINI, cnt, sel ? 235 : 138, sel ? 242 : 152, sel ? 255 : 172, 255);
        txt_desenhar_alpha(tc, r.x + r.w - 16.0f - (float)tc.w, r.y + (r.h - (float)tc.h) * 0.5f, a);
      } else {
        tc = (TxtLinha){ 0 };
      }
      {
        float nx = r.x + 16.0f;
        float maxW = r.w - 38.0f - (float)tc.w;
        if (c == BC_CAT_REC) {
          gfx_icone((GfxRect){ nx, r.y + (r.h - 20.0f) * 0.5f, 20.0f, 20.0f },
                    "aj_clock", sel ? 1.0f : 0.45f, sel ? 1.0f : 0.78f, sel ? 1.0f : 1.0f, a);
          nx += 28.0f;
          maxW -= 28.0f;
        } else if (c == BC_CAT_JOGOS) {
          gfx_icone((GfxRect){ nx, r.y + (r.h - 20.0f) * 0.5f, 20.0f, 20.0f },
                    "aj_calendar", sel ? 1.0f : 0.36f, sel ? 1.0f : 0.85f, sel ? 1.0f : 0.78f, a);
          nx += 28.0f;
          maxW -= 28.0f;
        }
        tn = txt_linha_corta(TXT_CAPTION, bcCatNome(c),
                             sel ? 255 : (c == BC_CAT_FAV ? 250 : (c == BC_CAT_REC ? 147 : (c == BC_CAT_JOGOS ? 153 : 210))),
                             sel ? 255 : (c == BC_CAT_FAV ? 204 : (c == BC_CAT_REC ? 197 : (c == BC_CAT_JOGOS ? 246 : 218))),
                             sel ? 255 : (c == BC_CAT_FAV ? 21  : (c == BC_CAT_REC ? 253 : (c == BC_CAT_JOGOS ? 228 : 230))),
                             255, maxW);
        txt_desenhar_alpha(tn, nx, r.y + (r.h - (float)tn.h) * 0.5f, a);
      }
    }
    gfx_sem_recorte();
  }

  // ---------------- CABECALHO DA AREA DIREITA ----------------
  {
    char sub[120];
    TxtLinha tit = txt_linha_corta(TXT_ILHA_TITULO, bcCatNome(bcCatSel), 245, 247, 250, 255, 860.0f);
    TxtLinha st;
    txt_desenhar_alpha(tit, BC_MAIN_X, BC_TOP_Y + 2.0f, a);
    if (bcCatSel == BC_CAT_JOGOS) {
      bcJogosAtualizarDisponiveis();
      if (bcJogosPubCarregando && bcJogosPubN == 0)
        snprintf(sub, sizeof sub, "Carregando jogos de hoje…");
      else
        snprintf(sub, sizeof sub, bcJogosDispN == 1 ? "1 jogo" : "%d jogos", bcJogosDispN);
    } else if (estado == G_BAIXANDO && nCanais > 0)
      snprintf(sub, sizeof sub, "%d canais disponíveis · atualizando…", n);
    else if (estado == G_BAIXANDO)
      snprintf(sub, sizeof sub, "Carregando canais BestCine…");
    else
      snprintf(sub, sizeof sub, "%d canais disponíveis", n);
    st = txt_linha(TXT_CAPTION, sub, 148, 163, 184, 255);
    txt_desenhar_alpha(st, BC_MAIN_X, BC_TOP_Y + 46.0f, a);

    // Botoes Buscar / Atualizar / Modo no canto superior direito
    bcTopoBotoes(a);
  }

  // ---------------- GRADE 5 COLUNAS DE CANAIS OU JOGOS DE HOJE ----------------
  if (bcCatSel == BC_CAT_JOGOS) {
    bcDesenharJogos(a);
  } else {
  gfx_recorte(BC_MAIN_X - 8.0f, BC_GRID_TOP - 8.0f, BC_MAIN_W + 16.0f, BC_GRID_BOT - BC_GRID_TOP + 16.0f);
  if (n == 0) {
    const char *msg = (estado == G_BAIXANDO)
      ? "Carregando canais BestCine…"
      : (bcCatSel == BC_CAT_FAV)
        ? "Nenhum canal favorito ainda. Segure OK sobre qualquer canal para adicionar aos Favoritos."
        : (bcCatSel == BC_CAT_REC)
          ? "Nenhum canal assistido recentemente. Os 10 últimos canais assistidos aparecem aqui."
          : "Nenhum canal disponível nesta categoria.";
    TxtLinha l = txt_linha_corta(TXT_BODY, msg, 160, 174, 192, 255, BC_MAIN_W - 80.0f);
    txt_desenhar_alpha(l, BC_MAIN_X + (BC_MAIN_W - (float)l.w) * 0.5f, BC_GRID_TOP + 220.0f, a);
  } else {
    float passoY = BC_CARD_H + BC_GAP_Y;
    int linIni = (int)((bcRolGrid - passoY) / passoY);
    int linFim = (int)((bcRolGrid + (BC_GRID_BOT - BC_GRID_TOP) + passoY) / passoY);
    int totalLin = (n + BC_COLS - 1) / BC_COLS;
    if (linIni < 0) linIni = 0;
    if (linFim >= totalLin) linFim = totalLin - 1;

    for (int lin = linIni; lin <= linFim; lin++) {
      for (int col = 0; col < BC_COLS; col++) {
        int idx = lin * BC_COLS + col;
        GCanal *c;
        float x, y;
        GfxRect card, logoBox;
        int foc;
        const char *prog = NULL;
        EpgProg ep;
        int epgIdx;

        if (idx >= n) break;
        c = bcListaCanal(idx);
        if (!c) continue;
        x = BC_MAIN_X + (float)col * (BC_CARD_W + BC_GAP_X);
        y = BC_GRID_TOP + (float)lin * passoY - bcRolGrid;
        if (y + BC_CARD_H < BC_GRID_TOP - 10.0f || y > BC_GRID_BOT + 10.0f) continue;

        card = (GfxRect){ x, y, BC_CARD_W, BC_CARD_H };
        foc = (bcZona == 1 && idx == bcGridFoco);
        if (a > 0.99f) {
          ponteiro_alvo_faixa(card.x, card.y, card.w, card.h, BC_GRID_TOP, BC_GRID_BOT,
                              bcPonteiroCardFocar, bcPonteiroCardAtivar, idx, 0);
          ponteiro_alvo_segurar(bcPonteiroCardFocar);
        }

        // Superficie do card (azul marinho escuro BestCine)
        gfx_cor(card, 16.0f / card.h,
                foc ? 0.098f : 0.067f,
                foc ? 0.145f : 0.094f,
                foc ? 0.235f : 0.153f, a);
        // Area superior mais sutil para destaque do logo
        logoBox = (GfxRect){ x + 12.0f, y + 10.0f, BC_CARD_W - 24.0f, 102.0f };
        gfx_cor(logoBox, 12.0f / logoBox.h, 0.043f, 0.063f, 0.106f, 0.72f * a);

        // Borda de foco azul vibrante BestCine
        if (foc)
          gfx_anel(card, 16.0f / card.h, 3.5f, 0.231f, 0.510f, 0.965f, a);
        else
          gfx_anel(card, 16.0f / card.h, 1.0f, 1.0f, 1.0f, 1.0f, 0.07f * a);

        // Logo grande do canal centralizado
        guia_logo_desenhar(logoDe(c), c->nome, logoBox, 196.0f, 80.0f, 1.0f, a);

        // Estrela de favorito no canto superior direito
        {
          TxtLinha st = txt_linha(TXT_CAPTION, c->fav ? "\xe2\x98\x85" : "\xe2\x98\x86",
                                  c->fav ? 250 : 120, c->fav ? 204 : 132, c->fav ? 21 : 154, 255);
          txt_desenhar_alpha(st, x + BC_CARD_W - 30.0f, y + 10.0f, (c->fav ? 1.0f : 0.55f) * a);
        }

        // Nome do canal
        {
          TxtLinha nm = txt_linha_corta(TXT_CAPTION, c->nome, 245, 247, 252, 255, BC_CARD_W - 28.0f);
          txt_desenhar_alpha(nm, x + 14.0f, y + 119.0f, a);
        }

        // Programacao ao vivo + barra de progresso EPG (XMLTV ou servidor BestCine)
        {
          char titBuf[180], hIni[12], hFim[12];
          float epgProg = 0.0f;
          int temBarra = 0;

          epgIdx = epgDo(c);
          if (epgIdx >= 0 && epg_agora(epgIdx, agoraT - fusoDe(c), &ep) && ep.titulo && ep.titulo[0]) {
            prog = ep.titulo;
            if (ep.fim > ep.ini) {
              fmtHora(ep.ini, hIni, sizeof hIni);
              fmtHora(ep.fim, hFim, sizeof hFim);
              epgProg = anim_clamp((float)((agoraT - fusoDe(c)) - ep.ini) / (float)(ep.fim - ep.ini), 0.02f, 1.0f);
              temBarra = 1;
            }
          } else {
            const char *descBc = bcDescProgramacao(c);
            if (descBc && bcExtrairEpgBarra(descBc, agoraT, titBuf, sizeof titBuf,
                                            hIni, sizeof hIni, hFim, sizeof hFim, &epgProg)) {
              prog = titBuf;
              temBarra = 1;
            } else if (descBc) {
              const char *nl = strpbrk(descBc, "\r\n");
              if (nl) {
                size_t k = (size_t)(nl - descBc);
                if (k >= sizeof titBuf) k = sizeof titBuf - 1;
                memcpy(titBuf, descBc, k);
                titBuf[k] = 0;
                prog = titBuf;
              } else {
                prog = descBc;
              }
            } else {
              prog = NULL;
            }
          }
          if (!prog || !prog[0])
            prog = (c->cat >= 0 && c->cat < nCats) ? cats[c->cat].nome : "Ao vivo";

          if (temBarra) {
            TxtLinha pr = txt_linha_corta(TXT_MINI, prog, 186, 198, 218, 255, BC_CARD_W - 28.0f);
            TxtLinha tIni = txt_linha(TXT_MINI, hIni, 148, 163, 184, 255);
            TxtLinha tFim = txt_linha(TXT_MINI, hFim, 148, 163, 184, 255);
            float barY = y + 180.0f;
            float bx = x + 14.0f + (float)tIni.w + 8.0f;
            float rx = x + BC_CARD_W - 14.0f - (float)tFim.w;
            float bw = (rx - 8.0f) - bx;
            float bh = 5.0f;
            float by = barY + ((float)tIni.h - bh) * 0.5f;

            txt_desenhar_alpha(pr, x + 14.0f, y + 151.0f, a);
            txt_desenhar_alpha(tIni, x + 14.0f, barY, a);
            txt_desenhar_alpha(tFim, rx, barY, a);
            if (bw > 14.0f) {
              float fw = bw * epgProg;
              if (fw < bh) fw = bh;
              if (fw > bw) fw = bw;
              gfx_cor((GfxRect){ bx, by, bw, bh }, 0.5f, 1.0f, 1.0f, 1.0f, 0.16f * a);
              gfx_cor((GfxRect){ bx, by, fw, bh }, 0.5f, 0.937f, 0.267f, 0.267f, a);
            }
          } else {
            // Sem horario de EPG: pontinho vermelho AO VIVO + texto limpo
            gfx_cor((GfxRect){ x + 14.0f, y + 165.0f, 9.0f, 9.0f }, 0.5f, 0.937f, 0.267f, 0.267f, a);
            {
              TxtLinha pr = txt_linha_corta(TXT_MINI, prog, 165, 180, 202, 255, BC_CARD_W - 42.0f);
              txt_desenhar_alpha(pr, x + 30.0f, y + 158.0f, a);
            }
          }
        }
      }
    }
  }
  gfx_sem_recorte();
  }

  // ---------------- RODAPE DE DICAS ----------------
  {
    const char *dicaStr = (bcCatSel == BC_CAT_JOGOS)
      ? "OK Expandir / Assistir  \xc2\xb7  \xe2\x97\x80\xe2\x96\xb6 Trocar canal  \xc2\xb7  \xe2\x97\x80 Categorias  \xc2\xb7  \xe2\x96\xb2 Buscar / Atualizar  \xc2\xb7  Voltar Sair"
      : "OK Assistir  \xc2\xb7  Segurar OK \xe2\x98\x85 Favorito  \xc2\xb7  \xe2\x97\x80 Categorias  \xc2\xb7  \xe2\x96\xb2 Buscar / Atualizar  \xc2\xb7  Voltar Sair";
    TxtLinha dica = txt_linha(TXT_MINI, dicaStr, 148, 163, 184, 255);
    txt_desenhar_alpha(dica, BC_MAIN_X, 1028.0f, 0.88f * a);
  }

  (void)agora;
  buscaDesenhar(agora);
}

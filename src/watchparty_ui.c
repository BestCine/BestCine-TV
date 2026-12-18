#include "watchparty_ui.h"
#include "watchparty.h"
#include "gfx.h"
#include "text.h"
#include "tex_cache.h"
#include "anim.h"
#include "layout.h"
#include "ajustes.h"
#include "menu.h"
#include "teclado.h"
#include "idioma.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* =========================================================================
 * Utilitarios compartilhados de cor, texto e teclas
 * ========================================================================= */

static int ehOk(SDL_Keycode k) {
  return k == SDLK_RETURN || k == SDLK_KP_ENTER;
}

static int ehVoltar(SDL_Keycode k) {
  return k == SDLK_AC_BACK || k == SDLK_ESCAPE || k == SDLK_BACKSPACE || k == SDLK_DELETE;
}

static void corHex(const char *hex, float *r, float *g, float *b) {
  unsigned v = 0;
  *r = 0.22f; *g = 0.51f; *b = 0.96f;
  if (!hex || hex[0] != '#' || strlen(hex) < 7) return;
  if (sscanf(hex + 1, "%6x", &v) != 1) return;
  *r = ((v >> 16) & 255) / 255.0f;
  *g = ((v >> 8) & 255) / 255.0f;
  *b = (v & 255) / 255.0f;
}

static void inicialUtf8(const char *nome, char *dst, size_t tam) {
  if (!dst || tam < 2) return;
  if (!nome || !nome[0]) { dst[0] = '?'; dst[1] = 0; return; }
  unsigned char c = (unsigned char)nome[0];
  size_t len = 1;
  if (c >= 0xF0) len = 4;
  else if (c >= 0xE0) len = 3;
  else if (c >= 0xC0) len = 2;
  if (len >= tam) len = tam - 1;
  if (len == 1) {
    dst[0] = (char)toupper(c);
    dst[1] = 0;
  } else {
    memcpy(dst, nome, len);
    dst[len] = 0;
  }
}

static void desenharBotao(GfxRect r, const char *rotulo, const char *icone,
                          int foco, int primario, int perigo, float alfa) {
  float ar, ag, ab;
  float raio = 0.5f;
  int tinta = 240;

  ajustes_acento(&ar, &ag, &ab);
  if (perigo) { ar = 0.88f; ag = 0.25f; ab = 0.27f; }

  if (foco) {
    gfx_cor(r, raio, ar, ag, ab, 0.96f * alfa);
    if (!perigo) tinta = ajustes_tinta_foco();
    else tinta = 255;
  } else if (primario) {
    gfx_cor(r, raio, perigo ? 0.32f : 0.14f, perigo ? 0.11f : 0.17f, perigo ? 0.12f : 0.24f, 0.92f * alfa);
    gfx_anel(r, raio, 1.5f, perigo ? 0.88f : 1.0f, perigo ? 0.30f : 1.0f, perigo ? 0.30f : 1.0f, 0.20f * alfa);
  } else {
    gfx_cor(r, raio, 0.10f, 0.12f, 0.17f, 0.85f * alfa);
    gfx_anel(r, raio, 1.5f, 1.0f, 1.0f, 1.0f, 0.16f * alfa);
  }

  float icW = (icone && icone[0]) ? 22.0f : 0.0f;
  float gap = (icone && icone[0] && rotulo && rotulo[0]) ? 10.0f : 0.0f;
  float maxTxt = r.w - 32.0f - icW - gap;
  if (maxTxt < 20.0f) maxTxt = 20.0f;
  TxtLinha tl = txt_linha_corta(TXT_G21B, rotulo ? rotulo : "", tinta, tinta, tinta, 255, maxTxt);
  float totalW = icW + gap + (float)tl.w;
  float x0 = r.x + (r.w - totalW) * 0.5f;
  if (icone && icone[0]) {
    float tc = tinta / 255.0f;
    gfx_icone((GfxRect){ x0, r.y + (r.h - icW) * 0.5f, icW, icW }, icone, tc, tc, tc, alfa);
    x0 += icW + gap;
  }
  txt_desenhar_alpha(tl, x0, r.y + (r.h - (float)tl.h) * 0.5f, alfa);
}

static void desenharBadge(float x, float y, const char *texto,
                          float bgR, float bgG, float bgB, float bgA,
                          int txR, int txG, int txB, float alfa, float *outW) {
  TxtLinha tl = txt_linha(TXT_G16B, texto, txR, txG, txB, 255);
  float w = (float)tl.w + 22.0f;
  float h = 30.0f;
  GfxRect r = { x, y, w, h };
  gfx_cor(r, 0.5f, bgR, bgG, bgB, bgA * alfa);
  txt_desenhar_alpha(tl, x + 11.0f, y + (h - (float)tl.h) * 0.5f, alfa);
  if (outW) *outW = w;
}

static const char *traduzirStatusMembro(const char *st) {
  if (!st || !st[0]) return "Pronto";
  if (strcmp(st, "ready") == 0)     return "Pronto";
  if (strcmp(st, "buffering") == 0) return "Carregando...";
  if (strcmp(st, "loading") == 0)   return "Abrindo...";
  if (strcmp(st, "browsing") == 0)  return "Navegando";
  return st;
}

/* =========================================================================
 * C. Toast / Overlay leve sobre o Player
 * ========================================================================= */

static char   toastTexto[192] = "";
static Uint32 toastAteMs      = 0;

void wpui_mostrar_aviso(const char *msg, Uint32 agora) {
  if (!msg || !msg[0]) return;
  snprintf(toastTexto, sizeof(toastTexto), "%s", msg);
  toastAteMs = agora + 4200u;
}

void wpui_desenhar_sobre_player(Uint32 agora) {
  char novoAviso[192];
  if (wp_retirar_aviso(novoAviso, sizeof(novoAviso))) {
    wpui_mostrar_aviso(novoAviso, agora);
  }

  /* Toast temporario no topo central */
  if (toastTexto[0] && agora < toastAteMs) {
    float rest = (float)(toastAteMs - agora);
    float alfa = rest < 450.0f ? (rest / 450.0f) : 1.0f;
    if (alfa > 1.0f) alfa = 1.0f;
    TxtLinha tl = txt_linha_corta(TXT_G21B, toastTexto, 245, 248, 255, 255, 900.0f);
    float w = (float)tl.w + 64.0f;
    float h = 52.0f;
    float x = (NV_TELA_W - w) * 0.5f;
    float y = 34.0f;
    float ar, ag, ab;
    ajustes_acento(&ar, &ag, &ab);
    gfx_cor((GfxRect){ x, y, w, h }, 0.5f, 0.05f, 0.07f, 0.11f, 0.90f * alfa);
    gfx_anel((GfxRect){ x, y, w, h }, 0.5f, 1.5f, ar, ag, ab, 0.65f * alfa);
    gfx_cor((GfxRect){ x + 18.0f, y + (h - 10.0f) * 0.5f, 10.0f, 10.0f }, 0.5f, ar, ag, ab, alfa);
    txt_desenhar_alpha(tl, x + 38.0f, y + (h - (float)tl.h) * 0.5f, alfa);
  }

  /* Pill discreta no canto superior direito quando em sala e gaveta fechada */
  if (!wp_em_sala() || wpui_painel_visivel()) return;

  WpEstado st;
  wp_obter_estado(&st);
  if (!st.ativo) return;

  char lbl[64];
  if (!st.conectado) {
    snprintf(lbl, sizeof(lbl), "Party · Reconectando...");
  } else {
    snprintf(lbl, sizeof(lbl), "Party · %d", st.nMembros > 0 ? st.nMembros : 1);
  }

  TxtLinha tl = txt_linha(TXT_G18M, lbl, 236, 240, 248, 255);
  float badgeW = 0.0f;
  char badgeTxt[16] = "";
  TxtLinha bl = { 0 };
  if (st.naoLidas > 0) {
    snprintf(badgeTxt, sizeof(badgeTxt), "+%d", st.naoLidas > 99 ? 99 : st.naoLidas);
    bl = txt_linha(TXT_G16B, badgeTxt, 255, 255, 255, 255);
    badgeW = (float)bl.w + 22.0f;
  }

  float w = 16.0f + 22.0f + 10.0f + (float)tl.w + (badgeW > 0.0f ? (10.0f + badgeW) : 0.0f) + 18.0f;
  float h = 44.0f;
  float x = NV_TELA_W - w - 38.0f;
  float y = 34.0f;
  float ar, ag, ab;
  ajustes_acento(&ar, &ag, &ab);

  gfx_cor((GfxRect){ x, y, w, h }, 0.5f, 0.05f, 0.07f, 0.11f, 0.78f);
  gfx_anel((GfxRect){ x, y, w, h }, 0.5f, 1.5f, 1.0f, 1.0f, 1.0f, 0.16f);
  gfx_icone((GfxRect){ x + 16.0f, y + (h - 22.0f) * 0.5f, 22.0f, 22.0f }, "pl_users",
            st.conectado ? ar : 0.96f, st.conectado ? ag : 0.70f, st.conectado ? ab : 0.22f, 1.0f);
  txt_desenhar_alpha(tl, x + 48.0f, y + (h - (float)tl.h) * 0.5f, 0.95f);

  if (badgeW > 0.0f) {
    float bx = x + 48.0f + (float)tl.w + 10.0f;
    float by = y + (h - 26.0f) * 0.5f;
    gfx_cor((GfxRect){ bx, by, badgeW, 26.0f }, 0.5f, ar, ag, ab, 0.95f);
    txt_desenhar_alpha(bl, bx + 11.0f, by + (26.0f - (float)bl.h) * 0.5f, 1.0f);
  }
}

/* =========================================================================
 * A. Tela completa "Party" (TELA_WATCHPARTY)
 * ========================================================================= */

enum {
  WPT_ZONA_TOPO   = 0,  /* 0=Entrar com codigo, 1=Atualizar */
  WPT_ZONA_BANNER = 1,  /* 0=Voltar ao player, 1=Sair/Encerrar */
  WPT_ZONA_FILTRO = 2,  /* 0=Todas, 1=TV ao vivo, 2=Filmes e Series */
  WPT_ZONA_GRADE  = 3   /* Grid de 3 colunas */
};

enum {
  WPT_FILTRO_TODAS = 0,
  WPT_FILTRO_TV    = 1,
  WPT_FILTRO_VOD   = 2
};

static int   telaZona         = WPT_ZONA_TOPO;
static int   telaTopoIdx      = 0;
static int   telaBannerIdx    = 0;
static int   telaFiltro       = WPT_FILTRO_TODAS;
static int   telaFiltroFoco   = 0;
static int   telaGradeIdx     = 0;
static float telaScroll       = 0.0f;
static int   telaQuerSair     = 0;
static int   telaSaiuEsq      = 0;
static int   telaPediuVoltar  = 0;
static int   telaTecladoModo  = 0; /* 0=nenhum, 1=codigo */
static Uint32 telaUltRefresh  = 0;
static int   telaAutoRefreshN = 0;

static WpPublicRoom telaSalas[WP_MAX_PUBLICAS];
static int          telaNSalas = 0;

static void telaFiltrarSalas(WpPublicRoom *out, int *outN, int *cntTodas, int *cntTv, int *cntVod) {
  WpPublicRoom todas[WP_MAX_PUBLICAS];
  int total = wp_obter_publicas(todas, WP_MAX_PUBLICAS);
  int n = 0, tv = 0, vod = 0;
  for (int i = 0; i < total; i++) {
    int ehTv = wp_media_eh_tv(&todas[i].media);
    if (ehTv) tv++; else vod++;
    if (telaFiltro == WPT_FILTRO_TV && !ehTv) continue;
    if (telaFiltro == WPT_FILTRO_VOD && ehTv) continue;
    if (out && n < WP_MAX_PUBLICAS) out[n++] = todas[i];
  }
  if (outN) *outN = n;
  if (cntTodas) *cntTodas = total;
  if (cntTv) *cntTv = tv;
  if (cntVod) *cntVod = vod;
}

static void telaAbrirTecladoCodigo(void) {
  telaTecladoModo = 1;
  teclado_contexto("SESSÃO EM GRUPO");
  teclado_abrir_com("Código da sala", "Digite o código de 6 letras ou números",
                    WP_COD_TAM, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", "");
}

void wpui_tela_abrir(void) {
  telaQuerSair = 0;
  telaSaiuEsq = 0;
  telaPediuVoltar = 0;
  telaTecladoModo = 0;
  telaScroll = 0.0f;
  telaGradeIdx = 0;
  telaZona = wp_em_sala() ? WPT_ZONA_BANNER : WPT_ZONA_TOPO;
  telaTopoIdx = 0;
  telaBannerIdx = 0;
  wp_atualizar_status();
  if (wp_publicas_ja_carregou()) wp_carregar_publicas_silencioso();
  else wp_carregar_publicas();
  telaUltRefresh = SDL_GetTicks();
  telaAutoRefreshN = 0;
}

int wpui_tela_quer_sair(void) {
  int v = telaQuerSair;
  telaQuerSair = 0;
  return v;
}

int wpui_tela_saiu_esquerda(void) {
  int v = telaSaiuEsq;
  telaSaiuEsq = 0;
  return v;
}

int wpui_tela_teclado_ativo(void) {
  return telaTecladoModo != 0 && teclado_aberto();
}

int wpui_tela_pediu_voltar_sala(void) {
  int v = telaPediuVoltar;
  telaPediuVoltar = 0;
  return v;
}

void wpui_tela_evento(const SDL_Event *e) {
  if (!e) return;

  if (telaTecladoModo && teclado_aberto()) {
    teclado_evento(e);
    return;
  }

  if (e->type != SDL_KEYDOWN) return;
  SDL_Keycode k = e->key.keysym.sym;

  if (ehVoltar(k)) {
    telaQuerSair = 1;
    return;
  }

  WpEstado st;
  wp_obter_estado(&st);
  telaFiltrarSalas(telaSalas, &telaNSalas, NULL, NULL, NULL);
  if (telaNSalas > 0 && telaGradeIdx >= telaNSalas) telaGradeIdx = telaNSalas - 1;
  if (telaNSalas == 0) telaGradeIdx = 0;

  if (telaZona == WPT_ZONA_TOPO) {
    if (k == SDLK_LEFT) {
      if (telaTopoIdx > 0) telaTopoIdx--;
      else telaSaiuEsq = 1;
    } else if (k == SDLK_RIGHT) {
      if (telaTopoIdx < 1) telaTopoIdx++;
    } else if (k == SDLK_DOWN) {
      if (st.ativo) telaZona = WPT_ZONA_BANNER;
      else telaZona = WPT_ZONA_FILTRO;
    } else if (ehOk(k)) {
      if (telaTopoIdx == 0) {
        telaAbrirTecladoCodigo();
      } else {
        wp_atualizar_status();
        wp_carregar_publicas();
        telaUltRefresh = SDL_GetTicks();
        telaAutoRefreshN = 0;
        wpui_mostrar_aviso("Atualizando salas públicas...", SDL_GetTicks());
      }
    }
    return;
  }

  if (telaZona == WPT_ZONA_BANNER) {
    if (!st.ativo) { telaZona = WPT_ZONA_FILTRO; return; }
    if (k == SDLK_LEFT) {
      if (telaBannerIdx > 0) telaBannerIdx--;
      else telaSaiuEsq = 1;
    } else if (k == SDLK_RIGHT) {
      if (telaBannerIdx < 1) telaBannerIdx++;
    } else if (k == SDLK_UP) {
      telaZona = WPT_ZONA_TOPO;
    } else if (k == SDLK_DOWN) {
      telaZona = WPT_ZONA_FILTRO;
    } else if (ehOk(k)) {
      if (telaBannerIdx == 0) {
        telaPediuVoltar = 1;
      } else {
        if (st.ehHost) wp_encerrar_sala();
        else wp_sair();
        telaZona = WPT_ZONA_TOPO;
      }
    }
    return;
  }

  if (telaZona == WPT_ZONA_FILTRO) {
    if (k == SDLK_LEFT) {
      if (telaFiltroFoco > 0) telaFiltroFoco--;
      else telaSaiuEsq = 1;
    } else if (k == SDLK_RIGHT) {
      if (telaFiltroFoco < 2) telaFiltroFoco++;
    } else if (k == SDLK_UP) {
      telaZona = st.ativo ? WPT_ZONA_BANNER : WPT_ZONA_TOPO;
    } else if (k == SDLK_DOWN) {
      if (telaNSalas > 0) {
        telaZona = WPT_ZONA_GRADE;
        if (telaGradeIdx >= telaNSalas) telaGradeIdx = 0;
      }
    } else if (ehOk(k)) {
      telaFiltro = telaFiltroFoco;
      telaGradeIdx = 0;
      telaScroll = 0.0f;
    }
    return;
  }

  if (telaZona == WPT_ZONA_GRADE) {
    const int cols = 3;
    if (telaNSalas <= 0) { telaZona = WPT_ZONA_FILTRO; return; }
    int row = telaGradeIdx / cols;
    int col = telaGradeIdx % cols;
    if (k == SDLK_LEFT) {
      if (col > 0) telaGradeIdx--;
      else telaSaiuEsq = 1;
    } else if (k == SDLK_RIGHT) {
      if (col + 1 < cols && telaGradeIdx + 1 < telaNSalas) telaGradeIdx++;
    } else if (k == SDLK_UP) {
      if (row > 0) telaGradeIdx -= cols;
      else telaZona = WPT_ZONA_FILTRO;
    } else if (k == SDLK_DOWN) {
      int prox = telaGradeIdx + cols;
      if (prox < telaNSalas) telaGradeIdx = prox;
      else if ((row + 1) * cols < telaNSalas) telaGradeIdx = telaNSalas - 1;
    } else if (ehOk(k)) {
      const WpPublicRoom *rm = &telaSalas[telaGradeIdx];
      if (rm->isFull) {
        wpui_mostrar_aviso("Esta sala atingiu o limite de participantes.", SDL_GetTicks());
      } else if (!rm->canJoin) {
        wpui_mostrar_aviso("Esta sala exibe conteúdo exclusivo para Apoiadores.", SDL_GetTicks());
      } else {
        wp_entrar(rm->code);
      }
    }
  }
}

void wpui_tela_atualizar(float dt, Uint32 agora) {
  if (telaTecladoModo) {
    if (teclado_aberto()) {
      teclado_atualizar(dt, agora);
    }
    int res = teclado_resultado();
    if (res == TECLADO_PRONTO) {
      char cod[16];
      wp_normalizar_codigo(teclado_texto(), cod, sizeof(cod));
      telaTecladoModo = 0;
      if (strlen(cod) == WP_COD_TAM) {
        wp_entrar(cod);
      } else {
        wpui_mostrar_aviso("Digite um código válido com 6 caracteres.", agora);
      }
    } else if (res == TECLADO_CANCELOU) {
      telaTecladoModo = 0;
    } else if (!teclado_aberto()) {
      telaTecladoModo = 0;
    }
  }

  /* Auto-refresh silencioso e economico a cada 45s (max ~10 min parado na aba, sem piscar a tela) */
  if (telaAutoRefreshN < 13 && agora - telaUltRefresh >= 45000u && !wp_publicas_carregando()) {
    telaUltRefresh = agora;
    telaAutoRefreshN++;
    wp_carregar_publicas_silencioso();
  }

  /* Rolagem suave da grade */
  float alvoScroll = 0.0f;
  if (telaZona == WPT_ZONA_GRADE && telaNSalas > 0) {
    int row = telaGradeIdx / 3;
    float rowH = 248.0f;
    float yCard = row * rowH;
    if (yCard > 240.0f) alvoScroll = yCard - 120.0f;
  }
  telaScroll = anim_mola(telaScroll, alvoScroll, dt, 12.0f);
}

void wpui_tela_desenhar(Uint32 agora) {
  WpEstado st;
  wp_obter_estado(&st);

  int cntTodas = 0, cntTv = 0, cntVod = 0;
  telaFiltrarSalas(telaSalas, &telaNSalas, &cntTodas, &cntTv, &cntVod);
  if (telaNSalas > 0 && telaGradeIdx >= telaNSalas) telaGradeIdx = telaNSalas - 1;

  float x0 = ajustes_rail_largura_fixa() + 72.0f;
  float xDir = NV_TELA_W - 72.0f;
  float larg = xDir - x0;
  float y = 58.0f;
  float ar, ag, ab;
  ajustes_acento(&ar, &ag, &ab);

  /* Fundo escuro limpo */
  gfx_cor((GfxRect){ 0, 0, NV_TELA_W, NV_TELA_H }, 0.0f, 0.045f, 0.052f, 0.072f, 1.0f);
  gfx_luz_canto((GfxRect){ 0, 0, NV_TELA_W, NV_TELA_H }, 0.0f,
                x0 + 220.0f, -120.0f, 920.0f, ar, ag, ab, 0.10f);

  /* Cabecalho */
  if (!menu_pilula_titulo()) {
    TxtLinha tit = txt_linha(TXT_ILHA_TITULO, i18n("Party"), 246, 248, 252, 255);
    txt_desenhar(tit, x0, y);
  }
  TxtLinha sub = txt_linha_corta(TXT_ILHA_SUB,
                                 "Salas públicas ativas e entrada por código no BestCine",
                                 165, 174, 192, 255, larg - 520.0f);
  txt_desenhar(sub, x0, y + 50.0f);

  /* Botoes do topo direito */
  float bAtW = 196.0f, bCodW = 278.0f, bH = 56.0f;
  GfxRect rAt  = { xDir - bAtW, y + 8.0f, bAtW, bH };
  GfxRect rCod = { rAt.x - 16.0f - bCodW, y + 8.0f, bCodW, bH };
  desenharBotao(rCod, "Entrar com código", "pl_users",
                telaZona == WPT_ZONA_TOPO && telaTopoIdx == 0, 1, 0, 1.0f);
  desenharBotao(rAt, wp_publicas_carregando() ? "Atualizando..." : "Atualizar", NULL,
                telaZona == WPT_ZONA_TOPO && telaTopoIdx == 1, 0, 0, 1.0f);

  y += 108.0f;

  /* Banner de erro da API, se houver */
  if (st.erro[0]) {
    GfxRect er = { x0, y, larg, 54.0f };
    gfx_cor(er, 0.28f, 0.36f, 0.11f, 0.13f, 0.92f);
    gfx_anel(er, 0.28f, 1.5f, 0.92f, 0.32f, 0.34f, 0.65f);
    TxtLinha et = txt_linha_corta(TXT_G21B, st.erro, 255, 214, 214, 255, larg - 44.0f);
    txt_desenhar(et, er.x + 22.0f, er.y + (er.h - (float)et.h) * 0.5f);
    y += 68.0f;
  }

  /* Banner de sala ativa, se ja conectado */
  if (st.ativo) {
    char codFmt[16], info[220];
    wp_formatar_codigo(st.code, codFmt, sizeof(codFmt));
    snprintf(info, sizeof(info), "Você está na sala %s · %d/%d pessoas · %s",
             codFmt, st.nMembros > 0 ? st.nMembros : 1, st.maxMembers > 0 ? st.maxMembers : 10,
             st.media.title[0] ? st.media.title : "Sessão ativa");
    GfxRect br = { x0, y, larg, 86.0f };
    gfx_cor(br, 0.24f, 0.08f, 0.12f, 0.20f, 0.94f);
    gfx_anel(br, 0.24f, 2.0f, ar, ag, ab, 0.55f);
    gfx_icone((GfxRect){ br.x + 24.0f, br.y + 25.0f, 36.0f, 36.0f }, "pl_users", ar, ag, ab, 1.0f);
    TxtLinha bt = txt_linha_corta(TXT_ILHA_NOME, info, 246, 249, 255, 255, larg - 560.0f);
    txt_desenhar(bt, br.x + 76.0f, br.y + 18.0f);
    TxtLinha bs = txt_linha(TXT_ILHA_SUB, st.isPublic ? "Sala pública" : "Sala privada", 162, 182, 215, 255);
    txt_desenhar(bs, br.x + 76.0f, br.y + 49.0f);

    GfxRect rSair   = { br.x + br.w - 208.0f - 20.0f, br.y + 16.0f, 208.0f, 54.0f };
    GfxRect rVoltar = { rSair.x - 14.0f - 232.0f, br.y + 16.0f, 232.0f, 54.0f };
    desenharBotao(rVoltar, "Voltar ao player", NULL,
                  telaZona == WPT_ZONA_BANNER && telaBannerIdx == 0, 1, 0, 1.0f);
    desenharBotao(rSair, st.ehHost ? "Encerrar sala" : "Sair da sala", NULL,
                  telaZona == WPT_ZONA_BANNER && telaBannerIdx == 1, 1, 1, 1.0f);
    y += 104.0f;
  }

  /* Pilulas de filtro */
  char f0[48], f1[48], f2[48];
  snprintf(f0, sizeof(f0), "Todas (%d)", cntTodas);
  snprintf(f1, sizeof(f1), "TV ao vivo (%d)", cntTv);
  snprintf(f2, sizeof(f2), "Filmes e Séries (%d)", cntVod);
  const char *flabels[3] = { f0, f1, f2 };
  float fx = x0;
  for (int i = 0; i < 3; i++) {
    int focado = (telaZona == WPT_ZONA_FILTRO && telaFiltroFoco == i);
    int ativo  = (telaFiltro == i);
    TxtLinha tl = txt_linha(TXT_G20B, flabels[i], 255, 255, 255, 255);
    float fw = (float)tl.w + 42.0f;
    GfxRect fr = { fx, y, fw, 46.0f };
    int tinta = 225;
    if (focado) {
      gfx_cor(fr, 0.5f, ar, ag, ab, 0.96f);
      tinta = ajustes_tinta_foco();
    } else if (ativo) {
      gfx_cor(fr, 0.5f, ar, ag, ab, 0.24f);
      gfx_anel(fr, 0.5f, 1.5f, ar, ag, ab, 0.72f);
      tinta = 246;
    } else {
      gfx_cor(fr, 0.5f, 0.11f, 0.13f, 0.18f, 0.85f);
      gfx_anel(fr, 0.5f, 1.2f, 1.0f, 1.0f, 1.0f, 0.12f);
      tinta = 185;
    }
    TxtLinha fl = txt_linha(TXT_G20B, flabels[i], tinta, tinta, tinta, 255);
    txt_desenhar(fl, fr.x + 21.0f, fr.y + (fr.h - (float)fl.h) * 0.5f);
    fx += fw + 14.0f;
  }

  y += 66.0f;

  /* Area da grade com recorte */
  float areaH = NV_TELA_H - y - 34.0f;
  if (telaNSalas <= 0) {
    GfxRect vz = { x0, y + 18.0f, larg, 286.0f };
    gfx_cor(vz, 0.14f, 0.06f, 0.09f, 0.15f, 0.94f);
    gfx_anel(vz, 0.14f, 1.5f, ar, ag, ab, 0.24f);
    GfxRect circ = { vz.x + (vz.w - 86.0f) * 0.5f, vz.y + 34.0f, 86.0f, 86.0f };
    gfx_cor(circ, 0.5f, ar, ag, ab, 0.18f);
    gfx_anel(circ, 0.5f, 1.5f, ar, ag, ab, 0.35f);
    gfx_icone((GfxRect){ circ.x + 21.0f, circ.y + 21.0f, 44.0f, 44.0f },
              "pl_users", ar, ag, ab, 0.95f);
    const char *t1 = (!wp_publicas_ja_carregou() && wp_publicas_carregando())
      ? "Carregando salas públicas..."
      : "Nenhuma sala pública ativa no momento";
    const char *t2 = "Use \"Entrar com código\" acima ou abra qualquer canal, filme ou série e toque no botão Party no player para criar a sua.";
    TxtLinha l1 = txt_linha(TXT_ILHA_NOME, t1, 244, 247, 255, 255);
    txt_desenhar(l1, vz.x + (vz.w - (float)l1.w) * 0.5f, vz.y + 138.0f);
    TxtLinha l2 = txt_linha_corta(TXT_ILHA_SUB, t2, 168, 178, 198, 255, vz.w - 100.0f);
    txt_desenhar(l2, vz.x + (vz.w - (float)l2.w) * 0.5f, vz.y + 184.0f);
  } else {
    gfx_recorte(x0 - 12.0f, y - 6.0f, larg + 24.0f, areaH + 12.0f);
    const int cols = 3;
    float gapX = 22.0f, gapY = 22.0f;
    float cardW = (larg - gapX * (cols - 1)) / (float)cols;
    float cardH = 226.0f;

    for (int i = 0; i < telaNSalas; i++) {
      const WpPublicRoom *rm = &telaSalas[i];
      int row = i / cols;
      int col = i % cols;
      float cx = x0 + col * (cardW + gapX);
      float cy = y + row * (cardH + gapY) - telaScroll;
      if (cy + cardH < y - 30.0f || cy > NV_TELA_H + 30.0f) continue;

      int focado = (telaZona == WPT_ZONA_GRADE && telaGradeIdx == i);
      GfxRect cr = { cx, cy, cardW, cardH };
      gfx_cor(cr, 0.10f, focado ? 0.13f : 0.09f, focado ? 0.16f : 0.11f, focado ? 0.24f : 0.16f, 0.95f);
      if (focado) {
        gfx_anel(cr, 0.10f, 3.0f, ar, ag, ab, 0.96f);
      } else {
        gfx_anel(cr, 0.10f, 1.5f, 1.0f, 1.0f, 1.0f, 0.10f);
      }

      /* Poster / Logo a esquerda */
      GfxRect imgR = { cx + 18.0f, cy + 18.0f, 118.0f, cardH - 36.0f };
      const char *artUrl = rm->media.poster[0] ? rm->media.poster :
                           (rm->media.logo[0] ? rm->media.logo : rm->media.background);
      GLuint tex = (artUrl && artUrl[0]) ? tex_obter_larg(artUrl, 160.0f) : 0;
      gfx_cor(imgR, 0.10f, 0.06f, 0.08f, 0.12f, 1.0f);
      if (tex) {
        gfx_tex_aspect_atual = imgR.w / imgR.h;
        gfx_rect(imgR, tex, GFX_CARD, 0, 0, 0, 12.0f / imgR.h, 0, 0, 0, 1.0f);
        gfx_tex_aspect_atual = 0.0f;
      } else {
        float hr, hg, hb;
        corHex(rm->hostAvatarColor, &hr, &hg, &hb);
        gfx_cor(imgR, 0.10f, hr * 0.35f, hg * 0.35f, hb * 0.35f, 0.90f);
        gfx_icone((GfxRect){ imgR.x + (imgR.w - 44.0f) * 0.5f, imgR.y + (imgR.h - 44.0f) * 0.5f, 44.0f, 44.0f },
                  "pl_users", 0.92f, 0.95f, 1.0f, 0.85f);
      }

      float tx = imgR.x + imgR.w + 18.0f;
      float tw = cx + cardW - tx - 18.0f;

      /* Badges no topo do card */
      int ehTv = wp_media_eh_tv(&rm->media);
      float bx = tx, bw = 0.0f;
      if (ehTv) {
        desenharBadge(bx, cy + 18.0f, "AO VIVO", 0.84f, 0.18f, 0.22f, 0.95f, 255, 255, 255, 1.0f, &bw);
      } else if (strcmp(rm->media.type, "series") == 0) {
        desenharBadge(bx, cy + 18.0f, "SÉRIE", ar, ag, ab, 0.28f, 238, 244, 255, 1.0f, &bw);
      } else {
        desenharBadge(bx, cy + 18.0f, "FILME", ar, ag, ab, 0.28f, 238, 244, 255, 1.0f, &bw);
      }
      bx += bw + 8.0f;

      char vagas[24];
      snprintf(vagas, sizeof(vagas), "%d/%d", rm->memberCount, rm->maxMembers > 0 ? rm->maxMembers : 10);
      desenharBadge(bx, cy + 18.0f, vagas, 0.16f, 0.19f, 0.26f, 0.95f, 224, 230, 242, 1.0f, &bw);
      bx += bw + 8.0f;

      if (!rm->canJoin) {
        desenharBadge(bx, cy + 18.0f, "Apoiador", 0.86f, 0.58f, 0.14f, 0.30f, 255, 212, 128, 1.0f, NULL);
      }

      /* Titulo: "Party de <host>" */
      char partyDe[96];
      snprintf(partyDe, sizeof(partyDe), "Party de %s", rm->hostName[0] ? rm->hostName : "Usuário");
      TxtLinha lHost = txt_linha_corta(TXT_ILHA_NOME, partyDe, 248, 250, 255, 255, tw);
      txt_desenhar(lHost, tx, cy + 60.0f);

      /* Titulo da midia */
      char midiaLbl[200];
      if (!ehTv && rm->media.season > 0 && rm->media.episode > 0) {
        snprintf(midiaLbl, sizeof(midiaLbl), "%s · T%dE%d",
                 rm->media.title[0] ? rm->media.title : "Série",
                 rm->media.season, rm->media.episode);
      } else if (ehTv && rm->media.tvGroup[0]) {
        snprintf(midiaLbl, sizeof(midiaLbl), "%s · %s",
                 rm->media.title[0] ? rm->media.title : "Canal ao vivo", rm->media.tvGroup);
      } else {
        snprintf(midiaLbl, sizeof(midiaLbl), "%s",
                 rm->media.title[0] ? rm->media.title : (ehTv ? "Canal ao vivo" : "Vídeo"));
      }
      TxtLinha lMid = txt_linha_corta(TXT_ILHA_SUB, midiaLbl, 186, 196, 216, 255, tw);
      txt_desenhar(lMid, tx, cy + 96.0f);

      /* Rodape do card (CTA) */
      GfxRect cta = { tx, cy + cardH - 54.0f, tw, 38.0f };
      if (rm->isFull) {
        desenharBotao(cta, "Sala lotada", NULL, 0, 0, 0, 0.72f);
      } else if (!rm->canJoin) {
        desenharBotao(cta, "Exclusivo Apoiador", NULL, 0, 0, 0, 0.78f);
      } else {
        desenharBotao(cta, "Entrar na sala", NULL, focado, 1, 0, 1.0f);
      }
    }
    gfx_sem_recorte();
  }

  /* Toast por cima da tela Party tambem */
  if (toastTexto[0] && agora < toastAteMs) {
    float rest = (float)(toastAteMs - agora);
    float alfa = rest < 450.0f ? (rest / 450.0f) : 1.0f;
    TxtLinha tl = txt_linha_corta(TXT_G21B, toastTexto, 245, 248, 255, 255, 900.0f);
    float tw = (float)tl.w + 56.0f;
    GfxRect tr = { (NV_TELA_W - tw) * 0.5f, NV_TELA_H - 92.0f, tw, 50.0f };
    gfx_cor(tr, 0.5f, 0.06f, 0.08f, 0.13f, 0.94f * alfa);
    gfx_anel(tr, 0.5f, 1.5f, ar, ag, ab, 0.70f * alfa);
    txt_desenhar_alpha(tl, tr.x + 28.0f, tr.y + (tr.h - (float)tl.h) * 0.5f, alfa);
  }

  if (telaTecladoModo && teclado_aberto()) {
    teclado_desenhar(agora);
  }
}

/* =========================================================================
 * B. Gaveta lateral direita dentro do Player (VOD e TV ao vivo)
 * ========================================================================= */

#define WPP_LARGURA 520.0f

enum {
  WPP_ABA_SESSAO = 0,
  WPP_ABA_CHAT   = 1
};

enum {
  WPP_TEC_NENHUM = 0,
  WPP_TEC_CODIGO = 1,
  WPP_TEC_CHAT   = 2
};

enum {
  WPP_ACAO_MUDAR_MIDIA = 1,
  WPP_ACAO_SINCRONIZAR,
  WPP_ACAO_PUBLICA,
  WPP_ACAO_HOST_ONLY,
  WPP_ACAO_MEMBRO,
  WPP_ACAO_SAIR,
  WPP_ACAO_ENCERRAR
};

typedef struct {
  int  tipo;
  int  membroIdx;
  char rotulo[96];
  char detalhe[96];
  int  perigo;
} WppItem;

static const char *const QUICK_REPLIES[6] = {
  "Boa!", "Pausa aí!", "Voltei!", "Hahaha", "Bora!", "Digitar..."
};

static int     pnAberto       = 0;
static float   pnSlide        = 0.0f;
static int     pnAba          = WPP_ABA_SESSAO;
static int     pnFocoAbas     = 0;   /* 1 quando foco esta nas abas Sessao/Chat */
static int     pnItemFoco     = 0;   /* foco na lista da aba Sessao ou tela inicial */
static int     pnQuickFoco    = 0;   /* 0..5 nas respostas rapidas do Chat */
static int     pnCriarPublica = 0;   /* default Privada (0) */
static int     pnTecladoModo  = WPP_TEC_NENHUM;
static WpMedia pnCtxMidia;
static double  pnCtxPosSec    = 0.0;
static int     pnCtxPausado   = 0;

static int pnMontarItensSessao(const WpEstado *st, WppItem *itens, int max) {
  int n = 0;
  int ehTv = wp_media_eh_tv(&st->media);

  /* Se o video/canal atual do player for diferente do da sala e usuario for host */
  char keySala[192], keyAtual[192];
  wp_media_key(&st->media, keySala, sizeof(keySala));
  wp_media_key(&pnCtxMidia, keyAtual, sizeof(keyAtual));
  if (st->ehHost && pnCtxMidia.metaId[0] && strcmp(keySala, keyAtual) != 0 && n < max) {
    itens[n].tipo = WPP_ACAO_MUDAR_MIDIA;
    itens[n].membroIdx = -1;
    itens[n].perigo = 0;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), "Mudar sala para este vídeo");
    snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), "%s", pnCtxMidia.title[0] ? pnCtxMidia.title : "");
    n++;
  }

  /* Botao Sincronizar (apenas para filmes/series) */
  if (!ehTv && n < max) {
    itens[n].tipo = WPP_ACAO_SINCRONIZAR;
    itens[n].membroIdx = -1;
    itens[n].perigo = 0;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), st->ehHost ? "Sincronizar sala" : "Sincronizar agora");
    snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), st->ehHost ? "Envia sua posição para todos" : "Ajusta seu player ao anfitrião");
    n++;
  }

  /* Controles do Anfitriao */
  if (st->ehHost && n < max) {
    itens[n].tipo = WPP_ACAO_PUBLICA;
    itens[n].membroIdx = -1;
    itens[n].perigo = 0;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), "Sala pública: %s", st->isPublic ? "Sim" : "Não");
    snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), st->isPublic ? "Visível na aba Party" : "Somente por código");
    n++;
  }
  if (st->ehHost && !ehTv && n < max) {
    itens[n].tipo = WPP_ACAO_HOST_ONLY;
    itens[n].membroIdx = -1;
    itens[n].perigo = 0;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), "Apenas anfitrião controla: %s", st->hostOnly ? "Sim" : "Não");
    snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), st->hostOnly ? "Convidados seguem você" : "Todos podem pausar/avançar");
    n++;
  }

  /* Membros */
  for (int i = 0; i < st->nMembros && n < max; i++) {
    const WpMember *m = &st->membros[i];
    int ehMembroHost = (strcmp(m->id, st->hostMemberId) == 0);
    int ehVoce       = (strcmp(m->id, st->memberId) == 0);
    itens[n].tipo = WPP_ACAO_MEMBRO;
    itens[n].membroIdx = i;
    itens[n].perigo = 0;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), "%s%s",
             m->displayName[0] ? m->displayName : "Usuário",
             ehVoce ? " (Você)" : "");
    if (ehMembroHost) {
      snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), "Anfitrião · %s", traduzirStatusMembro(m->status));
    } else if (st->ehHost && !ehVoce) {
      snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), "%s · OK: Remover", traduzirStatusMembro(m->status));
    } else {
      snprintf(itens[n].detalhe, sizeof(itens[n].detalhe), "%s", traduzirStatusMembro(m->status));
    }
    n++;
  }

  /* Sair / Encerrar */
  if (n < max) {
    itens[n].tipo = WPP_ACAO_SAIR;
    itens[n].membroIdx = -1;
    itens[n].perigo = !st->ehHost;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), "Sair da sessão");
    itens[n].detalhe[0] = 0;
    n++;
  }
  if (st->ehHost && n < max) {
    itens[n].tipo = WPP_ACAO_ENCERRAR;
    itens[n].membroIdx = -1;
    itens[n].perigo = 1;
    snprintf(itens[n].rotulo, sizeof(itens[n].rotulo), "Encerrar para todos");
    itens[n].detalhe[0] = 0;
    n++;
  }
  return n;
}

void wpui_painel_abrir(const WpMedia *midiaAtual, double posAtualSec, int pausadoAtual) {
  if (midiaAtual) pnCtxMidia = *midiaAtual;
  else memset(&pnCtxMidia, 0, sizeof(pnCtxMidia));
  pnCtxPosSec = posAtualSec >= 0.0 ? posAtualSec : 0.0;
  pnCtxPausado = pausadoAtual ? 1 : 0;
  pnAberto = 1;
  pnFocoAbas = 0;
  pnItemFoco = 0;
  pnQuickFoco = 0;
  pnTecladoModo = WPP_TEC_NENHUM;
  if (!wp_em_sala()) {
    pnAba = WPP_ABA_SESSAO;
    wp_atualizar_status();
  }
  wp_marcar_chat_lido(pnAberto && pnAba == WPP_ABA_CHAT);
}

void wpui_painel_fechar(void) {
  pnAberto = 0;
  pnTecladoModo = WPP_TEC_NENHUM;
  wp_marcar_chat_lido(0);
}

int wpui_painel_aberto(void) {
  return pnAberto;
}

int wpui_painel_visivel(void) {
  return pnAberto || pnSlide > 0.01f;
}

float wpui_painel_largura_ocupada(void) {
  return pnAberto ? WPP_LARGURA : 0.0f;
}

void wpui_painel_atualizar_contexto(const WpMedia *midiaAtual, double posAtualSec, int pausadoAtual) {
  if (midiaAtual) pnCtxMidia = *midiaAtual;
  pnCtxPosSec = posAtualSec >= 0.0 ? posAtualSec : 0.0;
  pnCtxPausado = pausadoAtual ? 1 : 0;
}

static void pnAbrirTecladoCodigo(void) {
  pnTecladoModo = WPP_TEC_CODIGO;
  teclado_contexto("SESSÃO EM GRUPO");
  teclado_abrir_com("Código da sala", "Digite o código de 6 letras ou números",
                    WP_COD_TAM, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789", "");
}

static void pnAbrirTecladoChat(void) {
  pnTecladoModo = WPP_TEC_CHAT;
  teclado_contexto("CHAT DA SESSÃO");
  teclado_abrir_com("Enviar mensagem", "Digite sua mensagem para os participantes",
                    180,
                    "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !?.,:-_()/@#$%&*+='\"",
                    "");
  teclado_aceitar_utf8(1);
}

void wpui_painel_evento(const SDL_Event *e) {
  if (!pnAberto || !e) return;

  if (pnTecladoModo != WPP_TEC_NENHUM && teclado_aberto()) {
    teclado_evento(e);
    return;
  }

  if (e->type != SDL_KEYDOWN) return;
  SDL_Keycode k = e->key.keysym.sym;

  if (ehVoltar(k)) {
    wpui_painel_fechar();
    return;
  }

  WpEstado st;
  wp_obter_estado(&st);

  /* --- Estado 1: Fora de sala (Criar ou Entrar) --- */
  if (!st.ativo) {
    /* 0=Visibilidade, 1=Iniciar sessao, 2=Entrar com codigo, 3=Fechar */
    if (k == SDLK_UP) {
      if (pnItemFoco > 0) pnItemFoco--;
    } else if (k == SDLK_DOWN) {
      if (pnItemFoco < 3) pnItemFoco++;
    } else if ((k == SDLK_LEFT || k == SDLK_RIGHT) && pnItemFoco == 0) {
      pnCriarPublica = !pnCriarPublica;
    } else if (ehOk(k)) {
      if (pnItemFoco == 0) {
        pnCriarPublica = !pnCriarPublica;
      } else if (pnItemFoco == 1) {
        if (!st.podeCriar) {
          wpui_mostrar_aviso("Criar sessão em grupo é exclusivo para Apoiadores.", SDL_GetTicks());
        } else if (!pnCtxMidia.metaId[0]) {
          wpui_mostrar_aviso("Abra um vídeo ou canal antes de iniciar a sessão.", SDL_GetTicks());
        } else {
          wp_criar(&pnCtxMidia, (long long)(pnCtxPosSec * 1000.0), pnCtxPausado, pnCriarPublica);
        }
      } else if (pnItemFoco == 2) {
        pnAbrirTecladoCodigo();
      } else if (pnItemFoco == 3) {
        wpui_painel_fechar();
      }
    }
    return;
  }

  /* --- Estado 2: Em sala (Abas Sessao / Chat) --- */
  if (pnFocoAbas) {
    if (k == SDLK_LEFT || k == SDLK_RIGHT) {
      pnAba = (pnAba == WPP_ABA_SESSAO) ? WPP_ABA_CHAT : WPP_ABA_SESSAO;
      wp_marcar_chat_lido(pnAba == WPP_ABA_CHAT);
    } else if (k == SDLK_DOWN || ehOk(k)) {
      pnFocoAbas = 0;
      pnItemFoco = 0;
      pnQuickFoco = 0;
      wp_marcar_chat_lido(pnAba == WPP_ABA_CHAT);
    }
    return;
  }

  if (pnAba == WPP_ABA_SESSAO) {
    WppItem itens[WP_MAX_MEMBROS + 8];
    int nItens = pnMontarItensSessao(&st, itens, WP_MAX_MEMBROS + 8);
    if (pnItemFoco >= nItens) pnItemFoco = nItens > 0 ? nItens - 1 : 0;

    if (k == SDLK_UP) {
      if (pnItemFoco > 0) pnItemFoco--;
      else pnFocoAbas = 1;
    } else if (k == SDLK_DOWN) {
      if (pnItemFoco + 1 < nItens) pnItemFoco++;
    } else if (k == SDLK_RIGHT) {
      pnAba = WPP_ABA_CHAT;
      pnFocoAbas = 0;
      pnQuickFoco = 0;
      wp_marcar_chat_lido(1);
    } else if (ehOk(k) && nItens > 0) {
      const WppItem *it = &itens[pnItemFoco];
      switch (it->tipo) {
        case WPP_ACAO_MUDAR_MIDIA:
          wp_publicar_midia(&pnCtxMidia, (long long)(pnCtxPosSec * 1000.0));
          break;
        case WPP_ACAO_SINCRONIZAR:
          wp_sincronizar_agora(pnCtxPausado, (long long)(pnCtxPosSec * 1000.0), 1.0f);
          break;
        case WPP_ACAO_PUBLICA:
          wp_definir_publica(!st.isPublic);
          break;
        case WPP_ACAO_HOST_ONLY:
          wp_definir_host_only(!st.hostOnly);
          break;
        case WPP_ACAO_MEMBRO:
          if (st.ehHost && it->membroIdx >= 0 && it->membroIdx < st.nMembros) {
            const WpMember *m = &st.membros[it->membroIdx];
            if (strcmp(m->id, st.memberId) != 0) {
              wp_remover_membro(m->id);
            }
          }
          break;
        case WPP_ACAO_SAIR:
          wp_sair();
          wpui_painel_fechar();
          break;
        case WPP_ACAO_ENCERRAR:
          wp_encerrar_sala();
          wpui_painel_fechar();
          break;
      }
    }
    return;
  }

  /* Aba Chat: grade 2x3 de respostas rapidas + Digitar... */
  if (pnAba == WPP_ABA_CHAT) {
    int row = pnQuickFoco / 3;
    int col = pnQuickFoco % 3;
    if (k == SDLK_LEFT) {
      if (col > 0) pnQuickFoco--;
      else {
        pnAba = WPP_ABA_SESSAO;
        wp_marcar_chat_lido(0);
      }
    } else if (k == SDLK_RIGHT) {
      if (col < 2) pnQuickFoco++;
    } else if (k == SDLK_UP) {
      if (row > 0) pnQuickFoco -= 3;
      else pnFocoAbas = 1;
    } else if (k == SDLK_DOWN) {
      if (row < 1) pnQuickFoco += 3;
    } else if (ehOk(k)) {
      if (pnQuickFoco == 5) {
        pnAbrirTecladoChat();
      } else {
        wp_enviar_chat(QUICK_REPLIES[pnQuickFoco]);
      }
    }
  }
}

void wpui_painel_atualizar(float dt, Uint32 agora) {
  float alvo = pnAberto ? 1.0f : 0.0f;
  pnSlide = anim_mola(pnSlide, alvo, dt, 14.0f);
  if (!pnAberto && pnSlide < 0.005f) pnSlide = 0.0f;

  if (pnTecladoModo != WPP_TEC_NENHUM) {
    if (teclado_aberto()) {
      teclado_atualizar(dt, agora);
    }
    int res = teclado_resultado();
    if (res == TECLADO_PRONTO) {
      int modo = pnTecladoModo;
      pnTecladoModo = WPP_TEC_NENHUM;
      if (modo == WPP_TEC_CODIGO) {
        char cod[16];
        wp_normalizar_codigo(teclado_texto(), cod, sizeof(cod));
        if (strlen(cod) == WP_COD_TAM) wp_entrar(cod);
        else wpui_mostrar_aviso("Digite um código válido com 6 caracteres.", agora);
      } else if (modo == WPP_TEC_CHAT) {
        const char *txt = teclado_texto();
        if (txt && txt[0]) wp_enviar_chat(txt);
      }
    } else if (res == TECLADO_CANCELOU || !teclado_aberto()) {
      pnTecladoModo = WPP_TEC_NENHUM;
    }
  }
}

void wpui_painel_desenhar(Uint32 agora) {
  if (!wpui_painel_visivel()) return;

  float alfa = pnSlide > 1.0f ? 1.0f : pnSlide;
  float x = NV_TELA_W - WPP_LARGURA * pnSlide;
  float pad = 26.0f;
  float innerW = WPP_LARGURA - pad * 2.0f;
  float ar, ag, ab;
  ajustes_acento(&ar, &ag, &ab);

  WpEstado st;
  wp_obter_estado(&st);

  /* Fundo da gaveta lateral */
  GfxRect bg = { x, 0.0f, WPP_LARGURA, NV_TELA_H };
  gfx_cor(bg, 0.0f, 0.055f, 0.068f, 0.098f, 0.95f * alfa);
  gfx_cor((GfxRect){ x, 0.0f, 1.5f, NV_TELA_H }, 0.0f, 1.0f, 1.0f, 1.0f, 0.14f * alfa);

  float y = 34.0f;

  /* Cabecalho da gaveta */
  gfx_icone((GfxRect){ x + pad, y + 4.0f, 30.0f, 30.0f }, "pl_users", ar, ag, ab, alfa);
  TxtLinha tit = txt_linha(TXT_ILHA_TITULO, "Sessão em grupo", 246, 249, 255, 255);
  txt_desenhar_alpha(tit, x + pad + 42.0f, y - 4.0f, alfa);
  y += 50.0f;

  if (st.erro[0]) {
    GfxRect er = { x + pad, y, innerW, 48.0f };
    gfx_cor(er, 0.25f, 0.36f, 0.11f, 0.13f, 0.92f * alfa);
    TxtLinha et = txt_linha_corta(TXT_G18M, st.erro, 255, 214, 214, 255, innerW - 24.0f);
    txt_desenhar_alpha(et, er.x + 12.0f, er.y + (er.h - (float)et.h) * 0.5f, alfa);
    y += 58.0f;
  }

  /* =====================================================================
   * MODO 1: FORA DE SALA
   * ===================================================================== */
  if (!st.ativo) {
    TxtLinha desc = txt_linha_corta(TXT_ILHA_SUB,
                                    pnCtxMidia.title[0] ? pnCtxMidia.title : "Assista sincronizado com amigos",
                                    178, 188, 208, 255, innerW);
    txt_desenhar_alpha(desc, x + pad, y, alfa);
    y += 42.0f;

    /* Card explicativo */
    GfxRect card = { x + pad, y, innerW, 134.0f };
    gfx_cor(card, 0.12f, 0.09f, 0.11f, 0.16f, 0.92f * alfa);
    gfx_anel(card, 0.12f, 1.5f, 1.0f, 1.0f, 1.0f, 0.10f * alfa);
    txt_bloco_corta(TXT_G18R,
                    "Crie uma sala para assistir junto com sincronização automática e chat em tempo real, ou entre usando o código de um amigo.",
                    205, 214, 232, card.x + 18.0f, card.y + 18.0f, innerW - 36.0f, 26.0f, alfa, 4);
    y += 152.0f;

    /* Item 0: Privada / Publica */
    char visLbl[80];
    snprintf(visLbl, sizeof(visLbl), "Visibilidade: %s", pnCriarPublica ? "Pública" : "Privada");
    desenharBotao((GfxRect){ x + pad, y, innerW, 56.0f }, visLbl, NULL,
                  pnItemFoco == 0, 0, 0, alfa);
    y += 66.0f;

    if (pnCriarPublica) {
      GfxRect av = { x + pad, y, innerW, 82.0f };
      gfx_cor(av, 0.18f, 0.34f, 0.23f, 0.06f, 0.85f * alfa);
      gfx_anel(av, 0.18f, 1.5f, 0.96f, 0.72f, 0.22f, 0.60f * alfa);
      txt_bloco_corta(TXT_G16B,
                      "Qualquer pessoa no BestCine poderá ver seu nome de exibição, o título atual e entrar pela aba Party.",
                      255, 224, 152, av.x + 16.0f, av.y + 12.0f, innerW - 32.0f, 22.0f, alfa, 3);
      y += 94.0f;
    }

    /* Item 1: Iniciar sessao */
    desenharBotao((GfxRect){ x + pad, y, innerW, 60.0f },
                  st.ocupado ? "Criando sessão..." : "Iniciar sessão em grupo",
                  "pl_users", pnItemFoco == 1, 1, 0, alfa);
    y += 70.0f;
    if (!st.podeCriar) {
      TxtLinha ap = txt_linha_corta(TXT_G16B, "Apenas Apoiadores podem criar salas. Todos podem entrar.",
                                    255, 206, 120, 255, innerW);
      txt_desenhar_alpha(ap, x + pad + 4.0f, y - 4.0f, alfa);
      y += 28.0f;
    }

    /* Item 2: Entrar com codigo */
    desenharBotao((GfxRect){ x + pad, y, innerW, 56.0f },
                  "Entrar com código", NULL, pnItemFoco == 2, 0, 0, alfa);
    y += 68.0f;

    /* Item 3: Fechar */
    desenharBotao((GfxRect){ x + pad, y, innerW, 52.0f },
                  "Fechar", NULL, pnItemFoco == 3, 0, 0, alfa);

    if (pnTecladoModo != WPP_TEC_NENHUM && teclado_aberto()) {
      teclado_desenhar(agora);
    }
    return;
  }

  /* =====================================================================
   * MODO 2: EM SALA (ABAS SESSAO / CHAT)
   * ===================================================================== */
  /* Status de conexao */
  {
    float dotR = st.conectado ? 0.24f : 0.96f;
    float dotG = st.conectado ? 0.82f : 0.68f;
    float dotB = st.conectado ? 0.45f : 0.20f;
    gfx_cor((GfxRect){ x + pad, y + 6.0f, 10.0f, 10.0f }, 0.5f, dotR, dotG, dotB, alfa);
    char subTxt[128];
    snprintf(subTxt, sizeof(subTxt), "%s · %d/%d participantes",
             st.conectado ? "Conectado" : "Reconectando...",
             st.nMembros > 0 ? st.nMembros : 1,
             st.maxMembers > 0 ? st.maxMembers : 10);
    TxtLinha sl = txt_linha_corta(TXT_G18M, subTxt, 178, 190, 212, 255, innerW - 22.0f);
    txt_desenhar_alpha(sl, x + pad + 18.0f, y, alfa);
    y += 36.0f;
  }

  /* Seletor de Abas: Sessao | Chat */
  {
    float tabW = (innerW - 10.0f) * 0.5f;
    GfxRect rTab0 = { x + pad, y, tabW, 48.0f };
    GfxRect rTab1 = { x + pad + tabW + 10.0f, y, tabW, 48.0f };
    char chatLbl[32];
    if (st.naoLidas > 0) snprintf(chatLbl, sizeof(chatLbl), "Chat (%d)", st.naoLidas);
    else snprintf(chatLbl, sizeof(chatLbl), "Chat");

    for (int t = 0; t < 2; t++) {
      GfxRect tr = (t == 0) ? rTab0 : rTab1;
      int sel = (pnAba == t);
      int foc = (pnFocoAbas && sel);
      int tinta = 210;
      if (foc) {
        gfx_cor(tr, 0.5f, ar, ag, ab, 0.95f * alfa);
        tinta = ajustes_tinta_foco();
      } else if (sel) {
        gfx_cor(tr, 0.5f, 0.16f, 0.20f, 0.29f, 0.96f * alfa);
        gfx_anel(tr, 0.5f, 1.5f, ar, ag, ab, 0.65f * alfa);
        tinta = 248;
      } else {
        gfx_cor(tr, 0.5f, 0.09f, 0.11f, 0.16f, 0.85f * alfa);
        tinta = 172;
      }
      TxtLinha tl = txt_linha(TXT_G20B, t == 0 ? "Sessão" : chatLbl, tinta, tinta, tinta, 255);
      txt_desenhar_alpha(tl, tr.x + (tr.w - (float)tl.w) * 0.5f, tr.y + (tr.h - (float)tl.h) * 0.5f, alfa);
    }
    y += 64.0f;
  }

  /* --- ABA 0: SESSAO --- */
  if (pnAba == WPP_ABA_SESSAO) {
    /* Bloco do codigo em 6 quadrados */
    GfxRect codCard = { x + pad, y, innerW, 128.0f };
    gfx_cor(codCard, 0.12f, 0.09f, 0.12f, 0.18f, 0.92f * alfa);
    gfx_anel(codCard, 0.12f, 1.5f, 1.0f, 1.0f, 1.0f, 0.10f * alfa);

    float slotGap = 10.0f;
    float slotW = (innerW - 36.0f - slotGap * 5.0f) / 6.0f;
    for (int i = 0; i < 6; i++) {
      GfxRect sr = { codCard.x + 18.0f + i * (slotW + slotGap), codCard.y + 18.0f, slotW, 64.0f };
      gfx_cor(sr, 0.18f, 0.06f, 0.08f, 0.13f, 0.96f * alfa);
      gfx_anel(sr, 0.18f, 1.5f, ar, ag, ab, 0.45f * alfa);
      char ch[2] = { st.code[i] ? st.code[i] : '-', 0 };
      TxtLinha cl = txt_linha(TXT_ILHA_TITULO, ch, 248, 250, 255, 255);
      txt_desenhar_alpha(cl, sr.x + (sr.w - (float)cl.w) * 0.5f, sr.y + (sr.h - (float)cl.h) * 0.5f, alfa);
    }
    TxtLinha linkHint = txt_linha_corta(TXT_G16B, "Convide pelo código ou bestcine.github.io/party",
                                        165, 178, 200, 255, innerW - 36.0f);
    txt_desenhar_alpha(linkHint, codCard.x + (codCard.w - (float)linkHint.w) * 0.5f, codCard.y + 94.0f, alfa);
    y += 144.0f;

    /* Lista rolavel de acoes e membros */
    WppItem itens[WP_MAX_MEMBROS + 8];
    int nItens = pnMontarItensSessao(&st, itens, WP_MAX_MEMBROS + 8);
    if (pnItemFoco >= nItens) pnItemFoco = nItens > 0 ? nItens - 1 : 0;

    float listH = NV_TELA_H - y - 24.0f;
    float itemH = 62.0f, itemGap = 10.0f;
    float scrollY = 0.0f;
    float focoY = pnItemFoco * (itemH + itemGap);
    if (focoY + itemH > listH) scrollY = focoY + itemH - listH;

    gfx_recorte(x + pad - 4.0f, y - 4.0f, innerW + 8.0f, listH + 8.0f);
    for (int i = 0; i < nItens; i++) {
      const WppItem *it = &itens[i];
      float iy = y + i * (itemH + itemGap) - scrollY;
      if (iy + itemH < y - 20.0f || iy > NV_TELA_H) continue;

      int foc = (!pnFocoAbas && pnItemFoco == i);
      GfxRect ir = { x + pad, iy, innerW, itemH };
      float cr = ar, cg = ag, cb = ab;
      if (it->perigo) { cr = 0.86f; cg = 0.24f; cb = 0.26f; }

      int tinta = 240, tintaSub = 166;
      if (foc) {
        gfx_cor(ir, 0.22f, cr, cg, cb, 0.94f * alfa);
        tinta = it->perigo ? 255 : ajustes_tinta_foco();
        tintaSub = it->perigo ? 235 : ajustes_tinta_foco2();
      } else {
        gfx_cor(ir, 0.22f, it->perigo ? 0.26f : 0.10f, it->perigo ? 0.10f : 0.12f, it->perigo ? 0.11f : 0.17f, 0.88f * alfa);
        gfx_anel(ir, 0.22f, 1.2f, it->perigo ? 0.86f : 1.0f, it->perigo ? 0.28f : 1.0f, it->perigo ? 0.30f : 1.0f, 0.14f * alfa);
      }

      float tx = ir.x + 18.0f;
      if (it->tipo == WPP_ACAO_MEMBRO && it->membroIdx >= 0 && it->membroIdx < st.nMembros) {
        const WpMember *m = &st.membros[it->membroIdx];
        float mr, mg, mb;
        corHex(m->avatarColor, &mr, &mg, &mb);
        GfxRect av = { ir.x + 14.0f, ir.y + (ir.h - 38.0f) * 0.5f, 38.0f, 38.0f };
        gfx_cor(av, 0.5f, mr, mg, mb, alfa);
        char ini[6];
        inicialUtf8(m->displayName, ini, sizeof(ini));
        TxtLinha il = txt_linha(TXT_G18M, ini, 255, 255, 255, 255);
        txt_desenhar_alpha(il, av.x + (av.w - (float)il.w) * 0.5f, av.y + (av.h - (float)il.h) * 0.5f, alfa);
        tx = av.x + av.w + 14.0f;
      }

      float maxTw = ir.x + ir.w - tx - 16.0f;
      if (it->detalhe[0]) {
        TxtLinha l1 = txt_linha_corta(TXT_G20B, it->rotulo, tinta, tinta, tinta, 255, maxTw);
        TxtLinha l2 = txt_linha_corta(TXT_G16B, it->detalhe, tintaSub, tintaSub, tintaSub, 255, maxTw);
        txt_desenhar_alpha(l1, tx, ir.y + 10.0f, alfa);
        txt_desenhar_alpha(l2, tx, ir.y + 36.0f, alfa);
      } else {
        TxtLinha l1 = txt_linha_corta(TXT_G21B, it->rotulo, tinta, tinta, tinta, 255, maxTw);
        txt_desenhar_alpha(l1, tx, ir.y + (ir.h - (float)l1.h) * 0.5f, alfa);
      }
    }
    gfx_sem_recorte();
  }

  /* --- ABA 1: CHAT --- */
  if (pnAba == WPP_ABA_CHAT) {
    float quickAreaH = 148.0f;
    float chatH = NV_TELA_H - y - quickAreaH - 28.0f;
    GfxRect chatBox = { x + pad, y, innerW, chatH };
    gfx_cor(chatBox, 0.06f, 0.04f, 0.05f, 0.08f, 0.85f * alfa);
    gfx_anel(chatBox, 0.06f, 1.2f, 1.0f, 1.0f, 1.0f, 0.08f * alfa);

    if (st.nChat <= 0) {
      TxtLinha vz = txt_linha(TXT_ILHA_SUB, "Nenhuma mensagem ainda", 154, 166, 188, 255);
      txt_desenhar_alpha(vz, chatBox.x + (chatBox.w - (float)vz.w) * 0.5f,
                         chatBox.y + (chatBox.h - (float)vz.h) * 0.5f, alfa);
    } else {
      gfx_recorte(chatBox.x + 8.0f, chatBox.y + 8.0f, chatBox.w - 16.0f, chatBox.h - 16.0f);
      /* Desenha de baixo para cima para manter sempre as mensagens mais recentes visiveis */
      float curY = chatBox.y + chatBox.h - 14.0f;
      for (int i = st.nChat - 1; i >= 0; i--) {
        const WpChatMsg *cm = &st.chat[i];
        if (cm->system) {
          float maxW = innerW - 44.0f;
          TxtLinha sl = txt_linha_corta(TXT_G16B, cm->body, 178, 192, 214, 255, maxW - 24.0f);
          float pillW = (float)sl.w + 24.0f;
          if (pillW > maxW) pillW = maxW;
          float pillH = 30.0f;
          curY -= pillH;
          if (curY + pillH < chatBox.y) break;
          GfxRect sr = { chatBox.x + (chatBox.w - pillW) * 0.5f, curY, pillW, pillH };
          gfx_cor(sr, 0.50f, 0.12f, 0.15f, 0.21f, 0.72f * alfa);
          gfx_anel(sr, 0.50f, 1.0f, 1.0f, 1.0f, 1.0f, 0.08f * alfa);
          txt_desenhar_alpha(sl, sr.x + (sr.w - (float)sl.w) * 0.5f,
                             sr.y + (sr.h - (float)sl.h) * 0.5f, alfa);
          curY -= 8.0f;
          continue;
        }
        float bubbleW = innerW - 72.0f;
        float bodyH = txt_bloco_corta(TXT_G18R, cm->body, 240, 244, 252, 0, 0, bubbleW - 24.0f, 24.0f, 0.0f, 5);
        if (bodyH < 24.0f) bodyH = 24.0f;
        float boxH = (cm->mine ? 16.0f : 38.0f) + bodyH + 10.0f;
        curY -= boxH;
        if (curY + boxH < chatBox.y) break;

        float bx = cm->mine ? (chatBox.x + chatBox.w - bubbleW - 14.0f) : (chatBox.x + 14.0f);
        GfxRect br = { bx, curY, bubbleW, boxH };
        if (cm->mine) {
          gfx_cor(br, 0.16f, ar, ag, ab, 0.30f * alfa);
          gfx_anel(br, 0.16f, 1.2f, ar, ag, ab, 0.65f * alfa);
        } else {
          gfx_cor(br, 0.16f, 0.11f, 0.14f, 0.20f, 0.94f * alfa);
        }

        float ty = br.y + 10.0f;
        if (!cm->mine) {
          float mr, mg, mb;
          corHex(cm->avatarColor, &mr, &mg, &mb);
          TxtLinha nl = txt_linha_corta(TXT_G16B, cm->name[0] ? cm->name : "Usuário",
                                        (int)(mr * 255), (int)(mg * 255), (int)(mb * 255), 255, bubbleW - 24.0f);
          txt_desenhar_alpha(nl, br.x + 12.0f, ty, alfa);
          ty += 22.0f;
        }
        txt_bloco_corta(TXT_G18R, cm->body, 242, 246, 252,
                        br.x + 12.0f, ty, bubbleW - 24.0f, 24.0f, alfa, 5);
        curY -= 10.0f;
      }
      gfx_sem_recorte();
    }

    /* Respostas rapidas de TV (2 linhas x 3 botoes) */
    float qy = chatBox.y + chatBox.h + 16.0f;
    float qGap = 10.0f;
    float qw = (innerW - qGap * 2.0f) / 3.0f;
    float qh = 54.0f;
    for (int i = 0; i < 6; i++) {
      int r = i / 3, c = i % 3;
      GfxRect qr = { x + pad + c * (qw + qGap), qy + r * (qh + qGap), qw, qh };
      int foc = (!pnFocoAbas && pnQuickFoco == i);
      desenharBotao(qr, QUICK_REPLIES[i], NULL, foc, i == 5, 0, alfa);
    }
  }

  if (pnTecladoModo != WPP_TEC_NENHUM && teclado_aberto()) {
    teclado_desenhar(agora);
  }
}

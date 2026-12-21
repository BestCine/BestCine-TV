// PNGs da TV ao vivo BestCine com a "Ordem das categorias da TV ao vivo"
// (tvAoVivoOrdemLocal) e "Favoritos primeiro em Todos" (tvAoVivoFavTodosLocal),
// sem rede: os canais sao semeados pelo caminho de verdade (staging ->
// adotarStaging), como em tests/guia_shot.c. Nao entra na suite.
//   bash tests/tvaovivo_ordem_shot.sh /tmp/nv-tvaovivo-ordem
#include "badges.h"
#include "nvtmp.h"
#include "aovivo.h"
#include "../src/guia.c"
#include "guialembrete.h"
#include "gfx.h"
#include "text.h"
#include "tex_cache.h"
#include "ordemlista.h"
#include <SDL2/SDL_image.h>
#include <assert.h>

typedef struct { const char *grupo, *nome; int numero; } ShotCanal;
static void semear(void) {
  static const ShotCanal C[] = {
    { "Abertos", "Band", 13 }, { "Abertos", "Cultura", 2 }, { "Abertos", "Globo RJ", 4 },
    { "Abertos", "Record", 7 }, { "Abertos", "SBT", 11 },
    { "Esportes", "ESPN", 101 }, { "Esportes", "GE TV", 102 }, { "Esportes", "Premiere Clubes", 103 },
    { "Esportes", "SporTV", 104 },
    { "Filmes", "AXN", 201 }, { "Filmes", "HBO", 202 }, { "Filmes", "Megapix", 203 },
    { "Filmes", "Telecine Action", 204 }, { "Filmes", "Warner", 205 },
    { "Infantil", "Cartoon Network", 301 }, { "Infantil", "Discovery Kids", 302 }, { "Infantil", "Gloob", 303 },
    { "Noticias", "CNN Brasil", 401 }, { "Noticias", "GloboNews", 402 },
  };
  int i, n = (int)(sizeof C / sizeof C[0]);
  stagingZerar();
  sTeto = 30000;
  for (i = 0; i < n; i++) {
    int fl = sFonte(LTV_ADDON, "BestCine", "BestCine", "");
    char id[32];
    GCru c;
    snprintf(id, sizeof id, "c%d", i);
    memset(&c, 0, sizeof c);
    c.id = id; c.nome = C[i].nome; c.logo = ""; c.desc = "";
    c.grupo = C[i].grupo; c.numero = C[i].numero;
    c.epgId = c.tvgNome = c.url = c.ua = c.ref = "";
    sGrupoInfo(fl, C[i].grupo, 1);
    sCanalAdd(fl, &c);
    sLtvF[fl].total++;
  }
  favLido = 1;
  adotarStaging();
  estado = G_PRONTO;
  // Favoritos pelo caminho de verdade (favAlternar): SporTV, HBO e GloboNews,
  // no meio e no fim do alfabeto.
  for (i = 0; i < nCanais; i++)
    if (!strcmp(canais[i].nome, "SporTV") || !strcmp(canais[i].nome, "HBO") ||
        !strcmp(canais[i].nome, "GloboNews")) favAlternar(&canais[i]);
}

static void config(int ordem, int favTodos) {
  char nome[600];
  const char *dir = getenv("NUVIO_DADOS");
  FILE *f;
  snprintf(nome, sizeof nome, "%s/ajustes.txt", dir);
  f = fopen(nome, "w"); assert(f);
  // V_LIGA: 0 = Ligado, 1 = Desligado.
  fprintf(f, "idioma 0\nvidroLocal 0\ntvAoVivoOrdemLocal %d\ntvAoVivoFavTodosLocal %d\n", ordem, favTodos ? 0 : 1);
  fclose(f);
  ajustes_dir(dir);
}

static void captura(const char *saida, const char *nome, SDL_Window *win) {
  char path[900];
  int i, y;
  for (i = 0; i < 90; i++) {
    SDL_PumpEvents(); txt_novo_quadro(); tex_novo_quadro(); tex_bombear(6); gfx_novo_quadro();
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f); glClear(GL_COLOR_BUFFER_BIT);
    // Sem guia_atualizar: a carga esqueceria a fonte semeada (nao ha addon no ar).
    guia_desenhar(SDL_GetTicks());
    if (i == 89) {
      unsigned char *pix = malloc(1920 * 1080 * 4);
      SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 1920, 1080, 32, SDL_PIXELFORMAT_RGBA32);
      assert(pix && s);
      glReadPixels(0, 0, 1920, 1080, GL_RGBA, GL_UNSIGNED_BYTE, pix);
      for (y = 0; y < 1080; y++) memcpy((char *)s->pixels + y * s->pitch, pix + (1079 - y) * 1920 * 4, 1920 * 4);
      snprintf(path, sizeof path, "%s/%s.png", saida, nome);
      assert(IMG_SavePNG(s, path) == 0);
      SDL_FreeSurface(s); free(pix);
      puts(path);
    }
    SDL_GL_SwapWindow(win);
  }
}

// Abre a TV ao vivo como o app faz (guia_abrir: bcGradeEntrar + bcGradeAbrir),
// com o foco na barra de categorias.
static void abrir(void) {
  aberta = 1; overlay = 0; entrada = 1.0f;
  bcGradeEntrar();
  bcGradeAbrir();
  bcZona = 0;
}

int main(int argc, char **argv) {
  const char *saida = argc > 1 ? argv[1] : "/tmp/nv-tvaovivo-ordem";
  int favPrimeiro[4] = { BC_CAT_FAV, BC_CAT_TODOS, BC_CAT_REC, BC_CAT_JOGOS };
  int cod = ordemlista_codificar(favPrimeiro, 4);
  SDL_Window *w;
  GCanal *c;
  assert(cod > 0);
  assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
  IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
#ifndef __APPLE__
  // Fora do Mac o nucleo fala o dialeto GLES2 da TV (gl_compat.h): contexto ES 2.0.
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
#endif
  w = SDL_CreateWindow("tv ao vivo", 0, 0, 1920, 1080, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  assert(w && SDL_GL_CreateContext(w));
  glViewport(0, 0, 1920, 1080); gfx_tamanho_alvo(1920, 1080);
  config(0, 0);
  assert(gfx_iniciar() && txt_iniciar("deploy/app", 1));
  tex_iniciar(64); gfx_icones_dir("deploy/app/art"); badges_carregar("deploy/app/art");
  semear();
  assert(nCanais == 19 && nFavOrd == 3);

  // 1. Fabrica: Todos em cima e aberto, lista em ordem alfabetica.
  abrir();
  assert(bcCatSel == BC_CAT_TODOS && bcCatNaPos(0) == BC_CAT_TODOS);
  c = bcListaCanal(0); assert(c && !strcmp(c->nome, "AXN"));
  captura(saida, "1-tvaovivo-padrao", w);

  // 2. Favoritos primeiro na barra: abre direto em Favoritos.
  config(cod, 1);
  abrir();
  assert(bcCatNaPos(0) == BC_CAT_FAV && bcCatSel == BC_CAT_FAV);
  assert(bcPosDaCat(BC_CAT_TODOS) == 1);
  captura(saida, "2-tvaovivo-favoritos-primeiro", w);

  // 3. Em Todos, os favoritos no topo (cada grupo em ordem alfabetica).
  bcSelecionarCat(BC_CAT_TODOS);
  c = bcListaCanal(0); assert(c && !strcmp(c->nome, "GloboNews"));
  c = bcListaCanal(1); assert(c && !strcmp(c->nome, "HBO"));
  c = bcListaCanal(2); assert(c && !strcmp(c->nome, "SporTV"));
  c = bcListaCanal(3); assert(c && !strcmp(c->nome, "AXN"));
  captura(saida, "3-tvaovivo-todos-favoritos-no-topo", w);

  // As setas andam pela ordem nova: de Todos (posicao 1), cima vai a Favoritos.
  { SDL_Event e = {0}; e.type = SDL_KEYDOWN; e.key.keysym.sym = SDLK_UP;
    bcZona = 0; bcGradeEvento(&e); assert(bcCatSel == BC_CAT_FAV); }
  SDL_Quit();
  return 0;
}

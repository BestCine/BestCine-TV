// PNGs da "Ordem do menu" (menuOrdemLocal): a rail classica, a barra
// Dinamica e a barra do topo, cada uma na ordem de fabrica e com o Guia TV
// primeiro. Nao entra na suite (precisa de janela GL e de olho humano).
//   bash tests/menu_ordem_shot.sh /tmp/nv-menuordem
#define home_streaming_barra stub_barra
#define col_folder stub_folder
#include "../src/menu.c"
#include "dados.h"
#include "tex_cache.h"
#include "gl_compat.h"
#include "ordemlista.h"
#include <SDL2/SDL_image.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#define W 1920
#define H 1080
int stub_barra(const int **p) { if (p) *p = NULL; return 0; }
const ColFolder *stub_folder(int i) { static ColFolder f; (void)i; return &f; }

static void quadro(Uint32 now) {
  txt_novo_quadro(); tex_novo_quadro(); gfx_novo_quadro();
  glClearColor(0.22f, 0.28f, 0.38f, 1.0f);
  glClear(GL_COLOR_BUFFER_BIT);
  tex_bombear(32);
  menu_atualizar(1.0f / 60, now);
  menu_desenhar(now);
}

static void salvar(const char *out, const char *nome) {
  char path[1024];
  int j;
  unsigned char *px = malloc((size_t)W * H * 4);
  SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_RGBA32);
  assert(px && s);
  glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px);
  for (j = 0; j < H; j++) memcpy((char *)s->pixels + j * s->pitch, px + (size_t)(H - 1 - j) * W * 4, W * 4);
  snprintf(path, sizeof path, "%s/%s.png", out, nome);
  assert(IMG_SavePNG(s, path) == 0);
  puts(path);
  SDL_FreeSurface(s); free(px);
}

static void tecla(SDL_Keycode k) {
  SDL_Event e = {0};
  e.type = SDL_KEYDOWN; e.key.keysym.sym = k; menu_evento(&e);
}

// Escreve o ajustes.txt da TV e relê.
static void config(const char *layout, int ordem) {
  char linha[64];
  FILE *f = fopen(getenv("NUVIO_AJ"), "w");
  assert(f);
  fputs(layout, f);
  fputs("vidroLocal 0\nidioma 0\n", f);
  snprintf(linha, sizeof linha, "menuOrdemLocal %d\n", ordem);
  fputs(linha, f);
  fclose(f);
  ajustes_dir(getenv("NUVIO_DADOS"));
}

static void foto(const char *out, const char *nome, Uint32 t0) {
  int j;
  menu_iniciar(); menu_abrir();
  for (j = 0; j < 90; j++) quadro(t0 + 16 * j);
  salvar(out, nome);
}

int main(int argc, char **argv) {
  const char *out = argc > 1 ? argv[1] : "/tmp/nv-menuordem";
  // Guia TV primeiro, o resto na ordem do enum.
  int guia[MENU_N] = { MENU_GUIA, MENU_INICIO, MENU_FILMES, MENU_EXPLORAR, MENU_WATCHPARTY, MENU_BUSCAR,
                       MENU_BIBLIOTECA, MENU_AGENDA, MENU_PERFIL, MENU_AJUSTES };
  int cod = ajustes_menu_codificar(guia), o[MENU_N], j;
  char path[1024];
  assert(cod > 0);
  SDL_SetHint("SDL_MAC_BACKGROUND_APP", "1");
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
  SDL_Window *win = SDL_CreateWindow("m", 0, 0, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  assert(win && SDL_GL_CreateContext(win));
  glViewport(0, 0, W, H); gfx_tamanho_alvo(W, H);
  if (!gfx_iniciar()) { printf("gfx_iniciar falhou: GL %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER)); return 1; }
  if (!txt_iniciar("deploy/app", 1)) { printf("txt_iniciar falhou\n"); return 1; }
  dados_iniciar("deploy/app/art");
  snprintf(path, sizeof path, "%s/ajustes.txt", getenv("NUVIO_DADOS"));
  setenv("NUVIO_AJ", path, 1);
  tex_iniciar(64); gfx_icones_dir("deploy/app/art");
  gfx_escala_ui_definir(1.0f);
  layout_modo_definir(0);

  // Rail classica.
  config("homeLayoutLocal 0\nmodernSidebar 0\n", 0);
  assert(!ajustes_menu_ordem(o, MENU_N));
  foto(out, "1-classica-padrao", 1000);
  config("homeLayoutLocal 0\nmodernSidebar 0\n", cod);
  assert(ajustes_menu_ordem(o, MENU_N) && o[0] == MENU_GUIA);
  foto(out, "2-classica-guia-primeiro", 3000);
  // As setas seguem a ordem nova: do Guia (topo), baixo vai ao Inicio.
  linha = MENU_GUIA; tecla(SDLK_DOWN); assert(linha == MENU_INICIO);
  tecla(SDLK_UP); tecla(SDLK_UP); assert(linha == MENU_GUIA);

  // Dinamica (barra da Apple TV).
  config("homeLayoutLocal 2\n", 0);
  assert(tvAtivo());
  foto(out, "3-dinamica-padrao", 5000);
  config("homeLayoutLocal 2\n", cod);
  foto(out, "4-dinamica-guia-primeiro", 7000);

  // Barra do topo: a Busca continua no fim.
  config("homeLayoutLocal 0\nmodernSidebar 0\nmenuTopoLocal 1\n", 0);
  assert(ajustes_menu_topo());
  { int lista[MENU_N], n = topoLista(lista); assert(n > 1 && lista[n - 1] == MENU_BUSCAR); }   // de fabrica: a lupa no fim
  foto(out, "5-topo-padrao", 9000);
  config("homeLayoutLocal 0\nmodernSidebar 0\nmenuTopoLocal 1\n", cod);
  {
    int lista[MENU_N], n = topoLista(lista);
    assert(n > 1 && lista[0] == MENU_GUIA && lista[n - 1] == MENU_AJUSTES);   // ordem propria: a lupa vai junto
  }
  foto(out, "6-topo-guia-primeiro", 11000);
  // A Busca (a lupa) tambem entra na ordem: aqui, a primeira da pilula.
  { int busca[MENU_N] = { MENU_BUSCAR, MENU_INICIO, MENU_FILMES, MENU_EXPLORAR, MENU_GUIA, MENU_WATCHPARTY,
                          MENU_BIBLIOTECA, MENU_AGENDA, MENU_PERFIL, MENU_AJUSTES };
    int lista[MENU_N], n;
    config("homeLayoutLocal 0\nmodernSidebar 0\nmenuTopoLocal 1\n", ajustes_menu_codificar(busca));
    n = topoLista(lista); assert(n > 1 && lista[0] == MENU_BUSCAR);
    foto(out, "12-topo-busca-primeiro", 12000); }

  // Conteudo do Inicio = Guia TV: o Inicio abre o guia, "Filmes e series" entra
  // logo depois dele e o item Guia TV sai da barra.
  config("homeLayoutLocal 0\nmodernSidebar 0\nmenuTopoLocal 0\ninicioConteudoLocal 1\n", 0);
  assert(ajustes_inicio_destino() == MENU_GUIA && mostra(MENU_FILMES) && !mostra(MENU_GUIA));
  foto(out, "9-classica-inicio-guia", 13000);
  menu_definir_destino(MENU_GUIA); assert(menu_destino() == MENU_INICIO);   // na tela do guia, o Inicio aceso
  config("homeLayoutLocal 2\nmenuTopoLocal 0\ninicioConteudoLocal 1\n", 0);
  foto(out, "10-dinamica-inicio-guia", 15000);
  config("homeLayoutLocal 0\nmodernSidebar 0\nmenuTopoLocal 1\ninicioConteudoLocal 1\n", 0);
  foto(out, "13-topo-inicio-guia", 16000);
  config("homeLayoutLocal 0\nmodernSidebar 0\ninicioConteudoLocal 0\n", 0);
  assert(!mostra(MENU_FILMES) && mostra(MENU_GUIA));
  menu_definir_destino(MENU_FILMES); assert(menu_destino() == MENU_INICIO);   // de fabrica, Filmes e o proprio Inicio
  for (j = 0; j < 1; j++) SDL_Quit();
  return 0;
}

// PNGs das folhas "Ordem do menu" e "Ordem das categorias da TV ao
// vivo" nos Ajustes, com uma ordem ja escolhida. Nao entra na suite.
//   bash tests/ajustes_ordem_shot.sh /tmp/nv-ajustes-ordem
#include "../src/ajustes.c"
#include "gl_compat.h"
#include <SDL2/SDL_image.h>
#include <assert.h>

#define W 1920
#define H 1080

static void captura(const char *saida, const char *nome) {
  char path[900];
  int i, y;
  for (i = 0; i < 60; i++) {
    SDL_PumpEvents(); txt_novo_quadro(); tex_novo_quadro(); tex_bombear(6); gfx_novo_quadro();
    ajustes_atualizar(1.0f / 60.0f, SDL_GetTicks());
    glClearColor(0.025f, 0.025f, 0.03f, 1.0f); glClear(GL_COLOR_BUFFER_BIT);
    ajustes_desenhar(SDL_GetTicks());
  }
  {
    unsigned char *pix = malloc((size_t)W * H * 4);
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_RGBA32);
    assert(pix && s);
    glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, pix);
    for (y = 0; y < H; y++) memcpy((char *)s->pixels + y * s->pitch, pix + (size_t)(H - 1 - y) * W * 4, W * 4);
    snprintf(path, sizeof path, "%s/%s.png", saida, nome);
    assert(IMG_SavePNG(s, path) == 0);
    SDL_FreeSurface(s); free(pix);
    puts(path);
  }
}

int main(int argc, char **argv) {
  const char *saida = argc > 1 ? argv[1] : "/tmp/nv-ajustes-ordem";
  const char *dir = getenv("NUVIO_DADOS");
  int guia[MENU_N] = { MENU_GUIA, MENU_INICIO, MENU_FILMES, MENU_BIBLIOTECA, MENU_EXPLORAR, MENU_WATCHPARTY,
                       MENU_BUSCAR, MENU_AGENDA, MENU_PERFIL, MENU_AJUSTES };
  int fav[AJUSTES_LTV_FIXAS] = { 1, 0, 3, 2 };   // Favoritos, Todos, Jogos de hoje, Recem assistidos
  SDL_Window *w;
  assert(dir && *dir);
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
  w = SDL_CreateWindow("ajustes ordem", 0, 0, W, H, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
  assert(w && SDL_GL_CreateContext(w));
  glViewport(0, 0, W, H); gfx_tamanho_alvo(W, H);
  dados_iniciar(dir);
  ajustes_dir(dir);
  assert(gfx_iniciar() && txt_iniciar("deploy/app", 1));
  tex_iniciar(64); gfx_icones_dir("deploy/app/art"); ajustes_recursos("deploy/app/art");

  valor[AJ_MENU_ORDEM] = ajustes_menu_codificar(guia);
  valor[AJ_LTV_ORDEM] = ordemlista_codificar(fav, AJUSTES_LTV_FIXAS);
  assert(valor[AJ_MENU_ORDEM] > 0 && valor[AJ_LTV_ORDEM] > 0);

  frAberta = 9; frFoco = 2; frCol = 0; frMontar();
  assert(!strcmp(frNome[0], i18n("Guia TV")));
  captura(saida, "7-ajustes-ordem-barra-lateral");
  frAberta = 10; frFoco = 1; frCol = 1; frMontar();
  assert(strstr(frNome[0], "Favoritos"));
  captura(saida, "8-ajustes-ordem-tv-ao-vivo");
  // Com o Guia TV no Inicio: a folha diz quem o Inicio abre.
  valor[AJ_MENU_ORDEM] = 0; valor[AJ_INICIO_CONTEUDO] = 1;
  frAberta = 9; frFoco = 4; frCol = 0; frMontar();
  assert(!strcmp(frApoio[3], "Aberto pelo Início"));
  captura(saida, "11-ajustes-ordem-inicio-guia");
  frAberta = 0;
  SDL_Quit();
  return 0;
}

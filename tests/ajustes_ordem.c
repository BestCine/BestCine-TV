// ORDEM DO MENU e das categorias da TV ao vivo, e "Favoritos primeiro
// em Todos": as tres opcoes moram no valor[] por perfil desta TV. O que nao
// pode quebrar: quem nunca mexeu fica na ordem de fabrica, a ordem viaja com o
// perfil (e nunca com a conta), e a folha de ordem move e volta ao Padrao.
// Um codigo podre no arquivo vira a ordem de fabrica (ordemlista_decodificar).
#include "../src/ajustes.c"
#include <assert.h>
#include <unistd.h>

static void escopo(void) {
  assert(!strcmp(CHAVE[AJ_MENU_ORDEM], "menuOrdemLocal"));
  assert(!strcmp(CHAVE[AJ_LTV_ORDEM], "tvAoVivoOrdemLocal"));
  assert(!strcmp(CHAVE[AJ_LTV_FAV_TODOS], "tvAoVivoFavTodosLocal"));
  assert(!strcmp(CHAVE[AJ_INICIO_CONTEUDO], "inicioConteudoLocal"));
  // Gosto da pessoa, nesta TV: perfil local, nunca no blob da conta.
  assert(ajustes_escopo(AJ_MENU_ORDEM) == ESC_PERFIL_LOCAL);
  assert(ajustes_escopo(AJ_LTV_ORDEM) == ESC_PERFIL_LOCAL);
  assert(ajustes_escopo(AJ_LTV_FAV_TODOS) == ESC_PERFIL_LOCAL);
  assert(ajustes_escopo(AJ_INICIO_CONTEUDO) == ESC_PERFIL_LOCAL);
  assert(ajustes_escopo(AJ_MENU_ORDEM_EDITAR) == ESC_NENHUM);
  assert(ajustes_escopo(AJ_LTV_ORDEM_EDITAR) == ESC_NENHUM);
  // A faixa do numero cobre todas as ordens, e so elas.
  assert(OPCOES[AJ_MENU_ORDEM].min == 0 && OPCOES[AJ_MENU_ORDEM].max == ordemlista_total(MENU_N) - 1);
  assert(OPCOES[AJ_LTV_ORDEM].min == 0 && OPCOES[AJ_LTV_ORDEM].max == ordemlista_total(AJUSTES_LTV_FIXAS) - 1);
}

static void fabrica(void) {
  int o[MENU_N], l[AJUSTES_LTV_FIXAS], i;
  assert(valorPadrao[AJ_MENU_ORDEM] == 0 && valorPadrao[AJ_LTV_ORDEM] == 0);
  assert(valorPadrao[AJ_LTV_FAV_TODOS] == 1 && !ajustes_ltv_fav_todos());   // desligado de fabrica
  valor[AJ_MENU_ORDEM] = 0;
  // 0 = nunca mexeu: cada layout fica com a sua ordem (devolve 0) e a lista e a
  // de fabrica: a do enum, com Filmes e series logo depois do Inicio.
  assert(ajustes_menu_ordem(o, MENU_N) == 0);
  assert(o[0] == MENU_INICIO && o[1] == MENU_FILMES && o[2] == MENU_EXPLORAR && o[MENU_N - 1] == MENU_AJUSTES);
  assert(ajustes_menu_codificar(o) == 0);
  assert(valorPadrao[AJ_INICIO_CONTEUDO] == 0 && ajustes_inicio_destino() == MENU_INICIO);
  assert(ajustes_menu_ordem(o, MENU_N - 1) == 0);
  valor[AJ_LTV_ORDEM] = 0;
  ajustes_ltv_ordem(l);
  for (i = 0; i < AJUSTES_LTV_FIXAS; i++) assert(l[i] == i);
  assert(!strcmp(textoValor(AJ_MENU_ORDEM_EDITAR), i18n("Padrão")));
}

// A folha: OK na seta de subir do Guia TV (linha 4) leva ele para cima do
// Explorar; tres vezes, ele fica no topo. "Padrao" zera.
static void folhaMenu(void) {
  int o[MENU_N];
  valor[AJ_MENU_ORDEM] = 0;
  frAberta = 9; frFoco = 0; frCol = 0;
  frMontar();
  assert(frN == MENU_N);
  assert(!strcmp(frNome[1], i18n("Filmes e séries")) && !strcmp(frNome[3], i18n("Guia TV")));
  frFoco = 1 + 3; frCol = 0;
  frEventoOrdem(SDLK_RETURN);
  frEventoOrdem(SDLK_RETURN);
  frEventoOrdem(SDLK_RETURN);
  assert(frFoco == 1);
  assert(ajustes_menu_ordem(o, MENU_N) == 1);
  assert(o[0] == MENU_GUIA && o[1] == MENU_INICIO && o[2] == MENU_FILMES && o[3] == MENU_EXPLORAR);
  assert(ajustes_menu_codificar(o) == valor[AJ_MENU_ORDEM]);
  assert(!strcmp(textoValor(AJ_MENU_ORDEM_EDITAR), i18n("Personalizada")));
  // Na ponta, subir de novo nao faz nada.
  frEventoOrdem(SDLK_RETURN);
  assert(ajustes_menu_ordem(o, MENU_N) == 1 && o[0] == MENU_GUIA);
  // Voltar ao Padrao.
  frFoco = 0;
  frEventoOrdem(SDLK_RETURN);
  assert(valor[AJ_MENU_ORDEM] == 0 && ajustes_menu_ordem(o, MENU_N) == 0);
  frEventoOrdem(SDLK_ESCAPE);
  assert(frAberta == 0);
}

// "Conteudo do Inicio": o destino do Inicio e o que a folha diz de cada item.
static void inicioConteudo(void) {
  int o[MENU_N], i, pg = -1, pf = -1;
  valor[AJ_MENU_ORDEM] = 0;
  valor[AJ_INICIO_CONTEUDO] = 1;
  assert(ajustes_inicio_destino() == MENU_GUIA);
  assert(!strcmp(textoValor(AJ_INICIO_CONTEUDO), i18n("Guia TV")));
  frAberta = 9; frFoco = frCol = 0; frMontar();
  ajustes_menu_ordem(o, MENU_N);
  for (i = 0; i < MENU_N; i++) { if (o[i] == MENU_GUIA) pg = i; if (o[i] == MENU_FILMES) pf = i; }
  assert(pg >= 0 && pf >= 0);
  assert(!strcmp(frApoio[pg], "Aberto pelo Início") && !frApoio[pf][0]);
  frAberta = 0;
  valor[AJ_INICIO_CONTEUDO] = 0;
  frAberta = 9; frMontar();
  assert(!strcmp(frApoio[pf], "Aparece quando o Início mostra outra tela"));
  frAberta = 0;
  valor[AJ_INICIO_CONTEUDO] = 99;   // arquivo podre: a Home
  assert(ajustes_inicio_destino() == MENU_INICIO);
  valor[AJ_INICIO_CONTEUDO] = 0;
}

static void folhaTvAoVivo(void) {
  int l[AJUSTES_LTV_FIXAS];
  valor[AJ_LTV_ORDEM] = 0;
  frAberta = 10; frFoco = 0; frCol = 0;
  frMontar();
  assert(frN == AJUSTES_LTV_FIXAS);
  // Favoritos (posicao 1) sobe para cima de Todos.
  frFoco = 2; frCol = 0;
  frEventoOrdem(SDLK_RETURN);
  ajustes_ltv_ordem(l);
  assert(l[0] == 1 && l[1] == 0 && l[2] == 2 && l[3] == 3);
  frMontar();
  assert(strstr(frNome[0], "Favoritos"));
  // Descer o ultimo nao faz nada.
  frFoco = AJUSTES_LTV_FIXAS; frCol = 1;
  frEventoOrdem(SDLK_RETURN);
  ajustes_ltv_ordem(l);
  assert(l[0] == 1 && l[3] == 3);
  frEventoOrdem(SDLK_ESCAPE);
}

// A ordem e do perfil: guarda com o perfil 1, outro perfil tem a sua, e um
// codigo podre no valor volta a fabrica.
static void porPerfil(void) {
  int l[AJUSTES_LTV_FIXAS];
  valor[AJ_LTV_ORDEM] = ordemlista_mover(0, AJUSTES_LTV_FIXAS, 1, -1);
  valor[AJ_LTV_FAV_TODOS] = 0;
  ajustes_perfil_guardar(1);
  valor[AJ_LTV_ORDEM] = 0;
  valor[AJ_LTV_FAV_TODOS] = 1;
  ajustes_perfil_guardar(2);
  assert(ajustes_perfil_restaurar(1) == 1);
  ajustes_ltv_ordem(l);
  assert(l[0] == 1 && ajustes_ltv_fav_todos());
  assert(ajustes_perfil_restaurar(2) == 1);
  ajustes_ltv_ordem(l);
  assert(l[0] == 0 && !ajustes_ltv_fav_todos());
  valor[AJ_LTV_ORDEM] = 999;
  ajustes_ltv_ordem(l);
  assert(l[0] == 0 && l[1] == 1 && l[2] == 2 && l[3] == 3);
  valor[AJ_LTV_ORDEM] = 0;
}

int main(void) {
  char dir[] = "/tmp/nuvio-aj-ordem-XXXXXX";
  assert(mkdtemp(dir));
  setenv("NUVIO_DADOS", dir, 1);
  dados_iniciar(dir);
  ajustes_dir(dir);
  escopo();
  fabrica();
  folhaMenu();
  inicioConteudo();
  folhaTvAoVivo();
  porPerfil();
  puts("ajustes_ordem: tudo ok");
  return 0;
}

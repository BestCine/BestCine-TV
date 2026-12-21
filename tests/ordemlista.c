// Ordem de lista curta em codigo de Lehmer (ordemlista.h): a ordem da barra
// lateral e das categorias da TV ao vivo mora num int por perfil.
//
// O que nao pode quebrar: 0 e a ordem de fabrica (quem nunca mexeu nao muda),
// todo codigo valido volta igual depois de ida e volta, e lixo no arquivo
// (codigo fora da faixa) vira a ordem de fabrica, nunca uma lista com buracos.
#include <stdio.h>
#include <string.h>
#include "ordemlista.h"

static int falhas;

static void confere(const char *o_que, int obtido, int esperado) {
  int ok = obtido == esperado;
  printf("  %-56s %s (obtido %d, esperado %d)\n", o_que, ok ? "ok    " : "FALHOU", obtido, esperado);
  if (!ok) falhas++;
}

static int identidade(const int *o, int n) {
  int i;
  for (i = 0; i < n; i++) if (o[i] != i) return 0;
  return 1;
}

int main(void) {
  int o[ORDEMLISTA_MAX], n, c, ruins = 0;

  confere("9 itens: 9! codigos", ordemlista_total(9), 362880);
  confere("4 itens: 4! codigos", ordemlista_total(4), 24);
  confere("0 itens nao existe", ordemlista_total(0), 0);
  confere("acima do maximo nao existe", ordemlista_total(ORDEMLISTA_MAX + 1), 0);

  // 0 e a ordem de fabrica.
  confere("codigo 0 e valido", ordemlista_decodificar(0, 9, o), 1);
  confere("codigo 0 = identidade", identidade(o, 9), 1);
  confere("identidade codifica 0", ordemlista_codificar(o, 9), 0);

  // Ida e volta em TODOS os codigos de 1 a 7 itens (5913 casos) e permutacao valida.
  for (n = 1; n <= 7; n++)
    for (c = 0; c < ordemlista_total(n); c++) {
      int visto[ORDEMLISTA_MAX] = { 0 }, i;
      ordemlista_decodificar(c, n, o);
      for (i = 0; i < n; i++) { if (o[i] < 0 || o[i] >= n || visto[o[i]]) ruins++; else visto[o[i]] = 1; }
      if (ordemlista_codificar(o, n) != c) ruins++;
    }
  confere("ida e volta de todos os codigos (1..7 itens)", ruins, 0);

  // Lixo vira fabrica.
  confere("codigo negativo e invalido", ordemlista_decodificar(-5, 9, o), 0);
  confere("codigo negativo -> identidade", identidade(o, 9), 1);
  confere("codigo >= n! e invalido", ordemlista_decodificar(24, 4, o), 0);
  confere("codigo >= n! -> identidade", identidade(o, 4), 1);
  { int rep[3] = { 0, 0, 1 }, fora[3] = { 0, 1, 3 };
    confere("repetido nao codifica", ordemlista_codificar(rep, 3), -1);
    confere("fora da faixa nao codifica", ordemlista_codificar(fora, 3), -1); }

  // Mover: o primeiro desce, o ultimo sobe; nas pontas nada muda.
  c = ordemlista_mover(0, 4, 3, -1);           // 0 1 3 2
  ordemlista_decodificar(c, 4, o);
  confere("subir o ultimo: posicao 2 = item 3", o[2], 3);
  confere("subir o ultimo: posicao 3 = item 2", o[3], 2);
  confere("subir o primeiro nao muda", ordemlista_mover(c, 4, 0, -1), c);
  confere("descer o ultimo nao muda", ordemlista_mover(c, 4, 3, 1), c);
  confere("passo maior que 1 nao muda", ordemlista_mover(c, 4, 1, 2), c);
  // Levar o item 3 ao topo em tres passos e trazer de volta: volta ao 0.
  c = 0;
  c = ordemlista_mover(c, 4, 3, -1); c = ordemlista_mover(c, 4, 2, -1); c = ordemlista_mover(c, 4, 1, -1);
  confere("item 3 no topo", ordemlista_posicao(c, 4, 3), 0);
  confere("item 0 na posicao 1", ordemlista_posicao(c, 4, 0), 1);
  c = ordemlista_mover(c, 4, 0, 1); c = ordemlista_mover(c, 4, 1, 1); c = ordemlista_mover(c, 4, 2, 1);
  confere("de volta a fabrica", c, 0);
  confere("posicao de item inexistente", ordemlista_posicao(0, 4, 4), -1);

  // O maior codigo de 9 itens e a ordem invertida.
  ordemlista_decodificar(362879, 9, o);
  confere("ultimo codigo: primeiro item e o 8", o[0], 8);
  confere("ultimo codigo: ultimo item e o 0", o[8], 0);

  if (falhas) { printf("ordemlista: %d falha(s)\n", falhas); return 1; }
  printf("ordemlista: ok\n");
  return 0;
}

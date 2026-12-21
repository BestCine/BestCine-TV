// ORDEM DE UMA LISTA CURTA guardada num unico int (codigo de Lehmer).
//
// Os ajustes so guardam inteiros por perfil (valor[], ajustes-p<N>.txt), e a
// ordem da barra lateral ou das categorias da TV ao vivo e uma permutacao de
// poucos itens. O codigo de Lehmer cabe num int (9! = 362880) e o 0 e sempre a
// ordem de fabrica: quem nunca mexeu continua no padrao, sem migracao.
//
// SO CABECALHO, de proposito: ajustes.c, menu.c e guia.c usam, e muitos testes
// linkam uma lista explicita de fontes. Um .c novo obrigaria todos a mudar.
#ifndef ORDEMLISTA_H
#define ORDEMLISTA_H

#define ORDEMLISTA_MAX 10   // 10! - 1 ainda cabe com folga num int de 32 bits

// Quantos codigos existem para n itens (n!). 0 se n fora de 1..ORDEMLISTA_MAX.
static inline int ordemlista_total(int n) {
  int t = 1, i;
  if (n < 1 || n > ORDEMLISTA_MAX) return 0;
  for (i = 2; i <= n; i++) t *= i;
  return t;
}

// Escreve em `ordem` (n posicoes) a permutacao do `codigo`: ordem[pos] = item.
// Codigo invalido (negativo ou >= n!) vira a ordem de fabrica. 1 se valido.
static inline int ordemlista_decodificar(int codigo, int n, int *ordem) {
  int livre[ORDEMLISTA_MAX], fat[ORDEMLISTA_MAX], i, j, nl = n, valido = 1;
  int total = ordemlista_total(n);
  if (!ordem || !total) return 0;
  if (codigo < 0 || codigo >= total) { codigo = 0; valido = 0; }
  fat[n - 1] = 1;
  for (i = n - 2; i >= 0; i--) fat[i] = fat[i + 1] * (n - 1 - i);
  for (i = 0; i < n; i++) livre[i] = i;
  for (i = 0; i < n; i++) {
    int k = codigo / fat[i];
    codigo %= fat[i];
    ordem[i] = livre[k];
    for (j = k; j + 1 < nl; j++) livre[j] = livre[j + 1];
    nl--;
  }
  return valido;
}

// O codigo da permutacao `ordem`. -1 se nao for uma permutacao de 0..n-1.
static inline int ordemlista_codificar(const int *ordem, int n) {
  int visto[ORDEMLISTA_MAX] = { 0 }, i, j, codigo = 0;
  if (!ordem || !ordemlista_total(n)) return -1;
  for (i = 0; i < n; i++) {
    if (ordem[i] < 0 || ordem[i] >= n || visto[ordem[i]]) return -1;
    visto[ordem[i]] = 1;
  }
  for (i = 0; i < n; i++) {
    int menores = 0;
    for (j = i + 1; j < n; j++) if (ordem[j] < ordem[i]) menores++;
    codigo = codigo * (n - i) + menores;
  }
  return codigo;
}

// Troca o item da posicao `pos` com o vizinho em `pos + dir` (dir -1 ou +1) e
// devolve o novo codigo. Fora dos limites devolve o codigo sem mudar.
static inline int ordemlista_mover(int codigo, int n, int pos, int dir) {
  int ordem[ORDEMLISTA_MAX], alvo = pos + dir, t;
  if (!ordemlista_total(n)) return codigo;
  if ((dir != -1 && dir != 1) || pos < 0 || pos >= n || alvo < 0 || alvo >= n) return codigo;
  ordemlista_decodificar(codigo, n, ordem);
  t = ordem[pos]; ordem[pos] = ordem[alvo]; ordem[alvo] = t;
  return ordemlista_codificar(ordem, n);
}

// Posicao de `item` na ordem do `codigo` (-1 se item fora de 0..n-1).
static inline int ordemlista_posicao(int codigo, int n, int item) {
  int ordem[ORDEMLISTA_MAX], i;
  if (item < 0 || item >= n || !ordemlista_total(n)) return -1;
  ordemlista_decodificar(codigo, n, ordem);
  for (i = 0; i < n; i++) if (ordem[i] == item) return i;
  return -1;
}

#endif

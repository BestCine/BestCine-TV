// PR #455: Trakt primeiro, Simkl so como fallback; resposta de outro perfil
// ou conta nunca e publicada. O worker e o de app.c; somente os trackers e
// a identidade da sessao sao dubles, sem rede nem janela.
#define trakt_ativo teste_trakt_ativo
#define trakt_perfil teste_trakt_perfil
#define simkl_ativo teste_simkl_ativo
#define simkl_perfil teste_simkl_perfil
#define sessao_logada teste_sessao_logada
#define sessao_usuario teste_sessao_usuario
#define perfis_ativo teste_perfis_ativo
#define sync_perfil_bestcine teste_sync_perfil_bestcine
#include "../src/app.c"
#include "stub_m3u.h"
#include <assert.h>

static int tkLigado, skLigado, tkOk, skOk, bcOk, tkChamadas, skChamadas, bcChamadas;
static int perfilAtual = 1;
static const char *contaAtual = "conta-teste";
unsigned long long simklauth_credencial_copiar(char *dst, size_t tam) {
  (void)dst; (void)tam; return 1;
}
int teste_trakt_ativo(void) { return tkLigado; }
int teste_simkl_ativo(void) { return skLigado; }
int teste_sessao_logada(void) { return 1; }
const char *teste_sessao_usuario(void) { return contaAtual; }
int teste_perfis_ativo(void) { return perfilAtual; }
int teste_trakt_perfil(PerfilDados *d) {
  tkChamadas++;
  snprintf(d->nome, sizeof d->nome, "Trakt");
  return tkOk;
}
int teste_simkl_perfil(PerfilDados *d) {
  skChamadas++;
  snprintf(d->nome, sizeof d->nome, "Simkl");
  return skOk;
}
int teste_sync_perfil_bestcine(int perfil, const char *nome, const char *email,
                               const char *avatar, struct PerfilDados *d) {
  (void)perfil; (void)email; (void)avatar;
  bcChamadas++;
  snprintf(d->nome, sizeof d->nome, "%s", nome && nome[0] ? nome : "BestCine");
  snprintf(d->fonte, sizeof d->fonte, "BestCine");
  return bcOk;
}

static void consultar(int tk, int sk, int okTk, int okSk, int antigo) {
  PerfilPedido *p = calloc(1, sizeof *p);
  assert(p);
  tkLigado=tk; skLigado=sk; tkOk=okTk; skOk=okSk; bcOk=0;
  tkChamadas=skChamadas=bcChamadas=0;
  p->geracao=atomic_load(&perfilGeracao) - (unsigned)antigo;
  p->perfil=1;
  snprintf(p->conta, sizeof p->conta, "conta-teste");
  memset(&perfilPendente, 0, sizeof perfilPendente);
  perfilSucesso=0;
  atomic_store(&perfilCarga, 1);
  carregarPerfil(p);
}

static void consultarBestCine(int tk, int sk, int okTk, int okSk, int okBc) {
  PerfilPedido *p = calloc(1, sizeof *p);
  assert(p);
  tkLigado=tk; skLigado=sk; tkOk=okTk; skOk=okSk; bcOk=okBc;
  tkChamadas=skChamadas=bcChamadas=0;
  p->geracao=atomic_load(&perfilGeracao);
  p->perfil=1;
  p->bcAtiva=1;
  snprintf(p->conta, sizeof p->conta, "conta-teste");
  snprintf(p->bcNome, sizeof p->bcNome, "Gabriel");
  memset(&perfilPendente, 0, sizeof perfilPendente);
  perfilSucesso=0;
  atomic_store(&perfilCarga, 1);
  carregarPerfil(p);
}

int main(void) {
  consultar(1, 1, 1, 1, 0);
  assert(tkChamadas == 1 && skChamadas == 0);
  assert(perfilSucesso && !strcmp(perfilPendente.nome, "Trakt"));
  consultar(1, 1, 0, 1, 0);
  assert(tkChamadas == 1 && skChamadas == 1);
  assert(perfilSucesso && !strcmp(perfilPendente.nome, "Simkl"));
  consultar(0, 1, 0, 1, 0);
  assert(!tkChamadas && skChamadas == 1 && perfilSucesso);
  consultar(0, 0, 0, 0, 0);
  assert(!tkChamadas && !skChamadas && !perfilSucesso);
  assert(atomic_load(&perfilCarga) == 2);
  consultar(1, 1, 0, 0, 0);
  assert(!perfilSucesso && atomic_load(&perfilCarga) == 2);
  consultar(0, 1, 0, 1, 1);
  assert(!perfilSucesso && !perfilPendente.nome[0] && atomic_load(&perfilCarga) == 1);
  perfilAtual=2;
  consultar(0, 1, 0, 1, 0);
  assert(!perfilSucesso && !perfilPendente.nome[0]);
  perfilAtual=1; contaAtual="outra-conta";
  consultar(0, 1, 0, 1, 0);
  assert(!perfilSucesso && !perfilPendente.nome[0]);
  contaAtual="conta-teste";
  consultarBestCine(0, 0, 0, 0, 1);
  assert(!tkChamadas && !skChamadas && bcChamadas == 1 && perfilSucesso);
  assert(!strcmp(perfilPendente.nome, "Gabriel") && !strcmp(perfilPendente.fonte, "BestCine"));
  consultarBestCine(1, 0, 1, 0, 1);
  assert(tkChamadas == 1 && !bcChamadas && perfilSucesso && !strcmp(perfilPendente.nome, "Trakt"));
  puts("PASS: perfil_tracker (prioridade, fallback, falhas e resposta obsoleta)");
  return 0;
}

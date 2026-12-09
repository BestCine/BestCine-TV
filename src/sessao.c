#include "sessao.h"
#include "idioma.h"
#include "nuvem.h"
#include "rede.h"
#include "dados.h"
#include "js.h"
#include "jsw.h"
#include "perfisessao.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <errno.h>

static void apagar(volatile char *p, size_t n);

// Isolated session fixtures may omit the profile producer; complete apps
// always link it. Token boundaries invalidate ownership without UI callbacks.
#if defined(__APPLE__) && (defined(__GNUC__) || defined(__clang__))
extern void perfis_invalidar_sessao(void) __attribute__((weak_import));
#elif defined(__GNUC__) || defined(__clang__)
extern void perfis_invalidar_sessao(void) __attribute__((weak));
#else
#include "perfis.h"
#endif
static void invalidarPerfil(void) {
  if (perfis_invalidar_sessao) perfis_invalidar_sessao();
}
static void identidadePerfilTravar(void) {
  uint64_t geracao;
  do { geracao = nv_perfil_sessao_ler(); } while (!nv_perfil_sessao_travar(geracao));
}

#define ARQ_SESSAO "sessao.txt"
#define ARQ_NUVIO_SYNC "nuvio-sync.txt"
// MEDIDO: a propria resposta do start traz `poll_interval_seconds` (3 no
// servidor de hoje). Este valor e so o padrao de quando ela nao vier — o
// intervalo real vem do servidor, que e quem sabe o custo que ele aguenta.
#define POLL_MS      3000
// Depois disto o codigo do servidor expira de qualquer jeito; continuar
// perguntando so gasta bateria do aparelho e mostra um codigo morto na tela.
#define LOGIN_LIMITE_MS 600000

// ESTADO DO TOKEN, guardado por tokTrava (#203). Renovacao e RPC rodam em
// varios fios ao mesmo tempo (sync.c, contapend.c, visto.c, perfilsel.c via
// perfis.c, o fio do login) e quem monta "Bearer <token>" le de outros fios
// (recomenda.c, avisos.c). Sem trava, um leitor podia pegar o JWT pela metade
// (401 falso -> mais renovacoes) e dois fios renovavam com o MESMO refresh
// token (o segundo leva 400 e desloga todo mundo).
//
// REGRAS DA TRAVA:
//  - tokTrava NUNCA fica presa durante rede (nuvem_post/nuvem_tabela). Quem vai
//    falar com o servidor copia o token para um buffer local e solta.
//  - Ordem de travas: tokTrava -> dadosTrava (gravarSessao/dados_apagar sob
//    tokTrava). A mudanca de identidade tambem toma a trava de publicacao
//    do perfil; seus consumidores nao chamam sessao_* com ela presa. dados.c nunca
//    chama de volta aqui. Quem segura trava de outro modulo pode chamar
//    sessao_* (tokTrava e folha), mas nao o contrario.
//  - Renovacao e de UM fio so por vez (renovando + tokCond): ver renovarToken.
static pthread_mutex_t tokTrava = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  tokCond  = PTHREAD_COND_INITIALIZER;
static int      renovando;        // um fio esta no meio da renovacao
static unsigned rodada;           // +1 a cada renovacao terminada
static int      rodadaRes;        // resultado da ultima rodada (1/0/-1)
static int      rodadaSt;         // HTTP da ultima rodada

#define TOKMAX 3000
static char acesso[TOKMAX];
static char renovar[TOKMAX];
static char sub[80];
static int  anonima;              // 1 quando o token e da sessao anonima
static long expiraEm;             // `exp` do JWT, em segundos

// Sessao nativa BestCine (QR Code em /api/tv/code + /api/tv/poll)
static int  bcAtiva;
static char bcToken[96];
static char bcNome[128];
static char bcAvatar[300];
static char bcEmail[160];
static char bcPlano[48];
static char bcVencimento[48];

// Conta Nuvio opcional em Rastreamento (paralela a sessao BestCine; addons somente leitura de catalogo)
static int           nvAtiva;
static char          nvAcesso[TOKMAX];
static char          nvRenovar[TOKMAX];
static char          nvSub[80];
static long          nvExpiraEm;
static int           nvRenovando;
static unsigned      nvRodada;
static int           nvRodadaRes;
static int           nvRodadaSt;
static NvNuvioEstado nvEstado = NV_NUVIO_PARADO;
static char          nvCodigo[64];
static char          nvUrl[400];
static char          nvDeviceCode[128];
static char          nvNonce[64];
static char          nvAnonTok[TOKMAX];
static char          nvErro[240];
static unsigned      nvPollMs = POLL_MS;
static unsigned      nvProximoPoll;
static unsigned      nvComecouMs;
static pthread_t     nvFio;
static int           nvFioVivo;
static int           nvPassoPronto;
static int           nvConectouAgora;

static SesEstado estado = SES_DESLOGADO;
static char codigo[64];
static char urlLogin[400];
static char nonce[64];
static char erro[240];

static unsigned pollMs = POLL_MS;

// Login por e-mail (#216). Os dois textos vivem so ate o pedido sair.
static char emailPend[256], senhaPend[256];
static int  emailPedido;          // pedido guardado ate o fio do QR acabar
static char erroEmail[240];

static pthread_t fio;
static int fioVivo;
static int passoPronto;           // o fio terminou; a proxima etapa pode ir
static unsigned proximoPoll;
static unsigned loginComecouMs;

// ---------------------------------------------------------------- JWT

// base64url -> bytes. So o necessario para ler o payload do JWT: nem valida
// assinatura nem tenta ser geral. Um JWT invalido aqui vira "sem sub e sem
// exp", que os chamadores ja tratam.
static int b64url(const char *s, size_t n, char *dst, size_t tam) {
  static const char *tab =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
  unsigned acc = 0;
  int bits = 0;
  size_t i, w = 0;
  for (i = 0; i < n; i++) {
    const char *p = strchr(tab, s[i]);
    if (!p) continue;
    acc = (acc << 6) | (unsigned)(p - tab);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      if (w + 1 >= tam) return 0;
      dst[w++] = (char)((acc >> bits) & 0xFF);
    }
  }
  dst[w] = 0;
  return 1;
}

// Le `sub` e `exp` do payload. Sem isto o app nao sabe de quem e a sessao nem
// quando ela vence, e so descobriria pelo 401 — depois de a operacao ja ter
// falhado uma vez.
// Chamar com tokTrava presa (ou antes de existir outro fio, em
// sessao_iniciar). `sub` so e reescrito quando MUDA: sessao_usuario() devolve
// o ponteiro e e lido sem trava por ~30 chamadores; numa renovacao do mesmo
// usuario o texto e identico e nao pode passar por "" no meio.
static void lerJwt(const char *token) {
  const char *p1, *p2;
  char payload[2200], s[sizeof sub];
  long exp = 0;
  s[0] = 0;
  if (token && *token && (p1 = strchr(token, '.')) && (p2 = strchr(p1 + 1, '.')) &&
      b64url(p1 + 1, (size_t)(p2 - p1 - 1), payload, sizeof payload)) {
    const char *fim = payload + strlen(payload);
    js_texto(payload, fim, "sub", s, sizeof s);
    exp = (long)js_num(payload, fim, "exp", 0);
  }
  if (strcmp(sub, s)) {
    identidadePerfilTravar();
    invalidarPerfil();
    snprintf(sub, sizeof sub, "%s", s);
    nv_perfil_sessao_destravar();
  }
  expiraEm = exp;
}

// Forma de JWT (tres partes nao vazias, sem espaco): so a FORMA, a assinatura e
// do servidor. Serve para recusar lixo gravado por uma falha no meio do login.
static int jwtValido(const char *t) {
  const char *p1, *p2;
  if (!t || !*t || strpbrk(t, " \t\r\n")) return 0;
  p1 = strchr(t, '.');
  if (!p1 || p1 == t) return 0;
  p2 = strchr(p1 + 1, '.');
  if (!p2 || p2 == p1 + 1 || !p2[1]) return 0;
  return 1;
}

// Folga de 30s, igual a do web: um token que vence durante a requisicao volta
// como 401 e custa a viagem inteira. O Worker (sessao_token_copiar) usa 60s.
// tokTrava presa.
static int vencidoEm(long folga) {
  if (!acesso[0]) return 1;
  if (!expiraEm) return 0;   // sem exp legivel, so o servidor pode dizer
  return expiraEm <= (long)time(NULL) + folga;
}
static int vencido(void) { return vencidoEm(30); }

// FALHA DO SERVIDOR, e nao da pessoa (#215): sem resposta, 429 ou 5xx. Nesses
// casos nada que a TV tem e invalido — o token, o refresh token, o codigo — e
// apagar qualquer um deles transformaria uma queda de horas do servidor numa
// conta perdida neste aparelho.
static int falhaServidor(int st) { return st == 0 || st == 429 || st >= 500; }

// A frase da tela para "o servidor da conta nao respondeu". i18n no FORMATO,
// como o resto deste arquivo: a frase final, com o numero, nunca casaria com
// a chave.
// #418: consume only the numeric curl prefix. Backend error text can contain
// a URL or credentials; neither it nor a server response belongs in this log.
static int loginCurl(int st) {
  int r = 0;
  const char *t = nuvem_ultimo_erro();
  if (!st && t) sscanf(t, "curl %d", &r);
  return r;
}
static const char *loginClasse(int st) {
  int r = loginCurl(st);
  if (st) return st >= 200 && st < 300 ? "response" : "HTTP";
  switch (r) {
    case 28: return "timeout";
    case 5: case 6: return "DNS";
    case 35: case 51: case 53: case 54: case 58: case 59:
    case 60: case 64: case 66: case 77: case 80: case 82:
    case 83: case 90: case 91: return "TLS";
    case 7: case 18: case 52: case 55: case 56: return "connection";
    default: return "transport";
  }
}
static void anexarTransporte(char *dst, unsigned tam, int st) {
  const char *classe = loginClasse(st), *frase = NULL;
  if (st) return;
  if (!strcmp(classe, "timeout")) frase = i18n("O servidor não respondeu dentro do prazo.");
  else if (!strcmp(classe, "TLS")) frase = i18n("A conexão segura (TLS) não fechou.");
  else if (!strcmp(classe, "DNS")) frase = i18n("O nome do servidor não foi encontrado (DNS). Costuma ser rede da casa ou servidor fora do ar.");
  if (frase) snprintf(dst, tam, "%s [%s; curl %d]", frase, classe, loginCurl(st));
  else {
    size_t n = strlen(dst);
    if (n < tam) snprintf(dst + n, tam - n, " [%s; curl %d]", classe, loginCurl(st));
  }
}

// Three attempts on the login worker, with 1s/2s backoff. No refresh-token
// retries here: rotating refresh tokens are handled separately in renovarToken.
static char *loginPost(const char *etapa, const char *path, const char *body,
                       const char *bearer, int *st) {
  int tentativa;
  for (tentativa = 1; ; tentativa++) {
    int r, transitorio, espera;
    char *resp = nuvem_post(path, body, bearer, st);
    if (resp && *st >= 200 && *st < 300) return resp;
    r = loginCurl(*st);
    transitorio = *st == 429 || *st >= 500 || (!*st &&
      (r == 0 || r == 5 || r == 6 || r == 7 || r == 18 || r == 28 ||
       r == 35 || r == 52 || r == 55 || r == 56));
    espera = transitorio && tentativa < 3 ? 1 << (tentativa - 1) : 0;
    // Manual login takes priority over further QR retries on the shared worker.
    if (emailPedido && strcmp(etapa, "email")) espera = 0;
    printf("[login] stage=%s class=%s http=%d curl=%d attempt=%d utc=%lld backoff_ms=%d\n",
           etapa, loginClasse(*st), *st, r, tentativa, (long long)time(NULL), espera * 1000);
    fflush(stdout);
    if (!espera) return resp;
    free(resp);
    { struct timespec restante = { espera, 0 };
      while (nanosleep(&restante, &restante) < 0 && errno == EINTR) {} }
  }
}
static char *loginRpc(const char *funcao, const char *body, const char *bearer, int *st) {
  char path[300];
  snprintf(path, sizeof path, "/rest/v1/rpc/%s", funcao);
  return loginPost(funcao, path, body, bearer, st);
}

static void erroServidor(int st) {
  if (st) snprintf(erro, sizeof erro,
                   i18n("O servidor da conta Nuvio não respondeu (HTTP %d). Tente de novo em alguns minutos."), st);
  else    snprintf(erro, sizeof erro, "%s",
                   i18n("O servidor da conta Nuvio não respondeu. Tente de novo em alguns minutos."));
  anexarTransporte(erro, sizeof erro, st);
}

// ---------------------------------------------------------------- disco

// tokTrava presa (ordem tokTrava -> dadosTrava).
static void gravarSessao(void) {
  char buf[6400];
  if (bcAtiva && bcToken[0]) {
    snprintf(buf, sizeof buf, "BESTCINE_V1\n%s\n%s\n%s\n%s\n%s\n%s\n%s\n",
             bcToken, sub, bcNome, bcEmail, bcPlano, bcVencimento, bcAvatar);
  } else {
    snprintf(buf, sizeof buf, "%s\n%s\n%d\n", acesso, renovar, anonima ? 1 : 0);
  }
  dados_gravar(ARQ_SESSAO, buf);
  // Login novo ou token renovado: sem isto no IndexedDB a proxima abertura
  // nao acha a sessao (ou acha a anterior). Nao espera a vez da descarga —
  // ver dados_sincronizar_logo.
  dados_sincronizar_logo();
}

// tokTrava presa.
static void limparNuvioL(void) {
  nvAtiva = 0;
  nvExpiraEm = 0;
  nvSub[0] = 0;
  apagar(nvAcesso, sizeof nvAcesso);
  apagar(nvRenovar, sizeof nvRenovar);
}

// tokTrava presa (ordem tokTrava -> dadosTrava).
static void gravarNuvioL(void) {
  char buf[6400];
  snprintf(buf, sizeof buf, "%s\n%s\n", nvAcesso, nvRenovar);
  dados_gravar(ARQ_NUVIO_SYNC, buf);
  dados_sincronizar_logo();
}

// tokTrava presa. Extrai `sub` e `exp` do JWT da Conta Nuvio.
static void nvLerJwtL(const char *token) {
  const char *p1, *p2;
  char payload[2200];
  nvExpiraEm = 0;
  nvSub[0] = 0;
  if (token && *token && (p1 = strchr(token, '.')) && (p2 = strchr(p1 + 1, '.')) &&
      b64url(p1 + 1, (size_t)(p2 - p1 - 1), payload, sizeof payload)) {
    const char *fim = payload + strlen(payload);
    js_texto(payload, fim, "sub", nvSub, sizeof nvSub);
    nvExpiraEm = (long)js_num(payload, fim, "exp", 0);
  }
}

static int nvVencidoEm(long folga) {
  if (!nvAcesso[0]) return 1;
  if (!nvExpiraEm) return 0;
  return nvExpiraEm <= (long)time(NULL) + folga;
}

static int nvSyncRpcPermitida(const char *funcao) {
  static const char *const permitidas[] = {
    "get_sync_owner",
    "get_avatar_catalog",
    "sync_pull_profiles",
    "sync_pull_profile_locks",
    "verify_profile_pin",
    "sync_pull_collections",
    "sync_pull_home_catalog_settings",
    "sync_pull_profile_settings_blob",
    "sync_pull_provider_credentials",
    "sync_pull_watch_progress",
    "sync_push_watch_progress",
    "sync_delete_watch_progress",
    "sync_pull_watched_items",
    "sync_push_watched_items",
    "sync_delete_watched_items",
    "sync_pull_library",
    "sync_push_library",
    "sync_push_library_items",
    "sync_delete_library_items"
  };
  unsigned i;
  if (!funcao || !*funcao) return 0;
  for (i = 0; i < sizeof permitidas / sizeof *permitidas; i++) {
    if (!strcmp(funcao, permitidas[i])) return 1;
  }
  return 0;
}

static void apararFimLinha(char *s) {
  size_t n;
  if (!s) return;
  n = strlen(s);
  while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t')) {
    s[--n] = 0;
  }
}

static void carregarNuvio(void) {
  char *buf = dados_ler(ARQ_NUVIO_SYNC);
  char *l1, *l2;
  if (!buf) return;
  l1 = buf;
  l2 = strchr(l1, '\n');
  if (l2) { *l2++ = 0; char *nl = strchr(l2, '\n'); if (nl) *nl = 0; }
  apararFimLinha(l1);
  if (l2) apararFimLinha(l2);
  if (l1[0] && jwtValido(l1)) {
    pthread_mutex_lock(&tokTrava);
    snprintf(nvAcesso, sizeof nvAcesso, "%s", l1);
    snprintf(nvRenovar, sizeof nvRenovar, "%s", l2 ? l2 : "");
    nvLerJwtL(nvAcesso);
    nvAtiva = 1;
    nvEstado = NV_NUVIO_LIGADO;
    pthread_mutex_unlock(&tokTrava);
    printf("[sessao] Conta Nuvio (Rastreamento) restaurada\n");
  } else {
    dados_apagar(ARQ_NUVIO_SYNC);
    dados_sincronizar_logo();
  }
  free(buf);
}

// tokTrava presa.
static void limpar(void) {
  int mudou = acesso[0] || renovar[0] || sub[0] || bcAtiva;
  if (mudou) { identidadePerfilTravar(); invalidarPerfil(); }
  acesso[0] = renovar[0] = sub[0] = 0;
  anonima = 0;
  expiraEm = 0;
  bcAtiva = 0;
  bcToken[0] = bcNome[0] = bcAvatar[0] = bcEmail[0] = bcPlano[0] = bcVencimento[0] = 0;
  limparNuvioL();
  if (mudou) nv_perfil_sessao_destravar();
}

static void limparQuebrasLinha(char *s) {
  if (!s) return;
  for (; *s; s++) {
    if (*s == '\n' || *s == '\r') *s = ' ';
  }
}

// Extrai o objeto "usuario" retornado por /api/tv/poll ou /api/app/status.
// Devolve 1 = salvo OK, -1 = conta banida (erroOut preenchido), 0 = JSON invalido.
static int aplicarUsuarioBestCine(const char *corpo, char *erroOut, size_t erroTam) {
  const char *u, *fim;
  char tok[96], nome[128], av[300], em[160], pl[48], venc[48], motivo[180], novoSub[80];
  long uid = 0;
  int banido = 0;
  if (!corpo || !*corpo) return 0;
  fim = corpo + strlen(corpo);
  u = strstr(corpo, "\"usuario\"");
  if (!u) u = corpo;
  tok[0] = nome[0] = av[0] = em[0] = pl[0] = venc[0] = motivo[0] = 0;
  js_texto(u, fim, "token_instalacao", tok, sizeof tok);
  js_texto(u, fim, "nome", nome, sizeof nome);
  js_texto(u, fim, "avatar", av, sizeof av);
  js_texto(u, fim, "email", em, sizeof em);
  js_texto(u, fim, "plano", pl, sizeof pl);
  js_texto(u, fim, "vencimento_apoio", venc, sizeof venc);
  js_texto(u, fim, "motivo_ban", motivo, sizeof motivo);
  uid = (long)js_num(u, fim, "id", 0);
  banido = (int)js_num(u, fim, "banido", 0);
  if (!banido && strstr(u, "\"banido\":true")) banido = 1;
  if (banido) {
    if (erroOut && erroTam) {
      if (motivo[0]) snprintf(erroOut, erroTam, "Conta BestCine suspensa: %s", motivo);
      else snprintf(erroOut, erroTam, "Sua conta BestCine está suspensa.");
    }
    return -1;
  }
  if (!tok[0] || strncmp(tok, "bc_", 3) != 0) return 0;
  limparQuebrasLinha(nome);
  limparQuebrasLinha(av);
  limparQuebrasLinha(em);
  limparQuebrasLinha(pl);
  limparQuebrasLinha(venc);
  if (!strcmp(av, "null") || (strncmp(av, "https://", 8) != 0 && strncmp(av, "http://", 7) != 0))
    av[0] = 0;
  if (!pl[0]) snprintf(pl, sizeof pl, "gratuito");
  if (!strcmp(venc, "null")) venc[0] = 0;
  if (uid > 0) snprintf(novoSub, sizeof novoSub, "bc_%ld", uid);
  else snprintf(novoSub, sizeof novoSub, "bc_user");

  pthread_mutex_lock(&tokTrava);
  if (strcmp(sub, novoSub)) {
    identidadePerfilTravar();
    invalidarPerfil();
    snprintf(sub, sizeof sub, "%s", novoSub);
    nv_perfil_sessao_destravar();
  }
  bcAtiva = 1;
  anonima = 0;
  expiraEm = 0;
  snprintf(bcToken, sizeof bcToken, "%s", tok);
  snprintf(acesso, sizeof acesso, "%s", tok);
  renovar[0] = 0;
  snprintf(bcNome, sizeof bcNome, "%s", nome[0] ? nome : "Conta BestCine");
  snprintf(bcAvatar, sizeof bcAvatar, "%s", av);
  snprintf(bcEmail, sizeof bcEmail, "%s", em);
  snprintf(bcPlano, sizeof bcPlano, "%s", pl);
  snprintf(bcVencimento, sizeof bcVencimento, "%s", venc);
  gravarSessao();
  pthread_mutex_unlock(&tokTrava);
  if (!sessao_nuvio_ativa()) carregarNuvio();
  return 1;
}

// ---------------------------------------------------------------- respostas

// Guarda os tokens de uma resposta de autenticacao. Serve para os tres
// formatos que aparecem: /auth/v1/signup, /auth/v1/token e a funcao de troca —
// todos trazem access_token/refresh_token, uns na raiz, outros dentro de
// "session".
// Extrai sem trava; quem grava e gravarTokensL (trava presa).
static int extrairTokens(const char *corpo, char *a, char *r /* TOKMAX cada */) {
  const char *fim, *ses;
  if (!corpo) return 0;
  fim = corpo + strlen(corpo);
  a[0] = r[0] = 0;
  js_texto(corpo, fim, "access_token", a, TOKMAX);
  js_texto(corpo, fim, "refresh_token", r, TOKMAX);
  if (!a[0]) {
    ses = strstr(corpo, "\"session\"");
    if (ses) {
      js_texto(ses, fim, "access_token", a, TOKMAX);
      js_texto(ses, fim, "refresh_token", r, TOKMAX);
    }
  }
  return a[0] && jwtValido(a);
}

// tokTrava presa.
static void gravarTokensL(const char *a, const char *r, int ehAnonima) {
  // ATOMICO (#223): o que ja estava (sessao anterior, anonima) so e trocado
  // quando a resposta nova esta inteira; resposta torta nao deixa meia sessao.
  // E sob tokTrava (#203): nenhum leitor ve metade do JWT.
  snprintf(acesso, sizeof acesso, "%s", a);
  snprintf(renovar, sizeof renovar, "%s", r);
  anonima = ehAnonima ? 1 : 0;
  lerJwt(acesso);
  gravarSessao();
}

static int guardarTokens(const char *corpo, int ehAnonima) {
  char a[TOKMAX], r[TOKMAX];
  a[0] = r[0] = 0;
  if (!extrairTokens(corpo, a, r)) return 0;
  pthread_mutex_lock(&tokTrava);
  gravarTokensL(a, r, ehAnonima);
  pthread_mutex_unlock(&tokTrava);
  return 1;
}

// Copia do token atual para um buffer do chamador (para ir na rede sem trava).
static void copiarAcesso(char *dst, size_t n) {
  pthread_mutex_lock(&tokTrava);
  snprintf(dst, n, "%s", acesso);
  pthread_mutex_unlock(&tokTrava);
}

// ---------------------------------------------------------------- anonima

static int sessaoAnonima(void) {
  char *resp;
  int st = 0;
  // Mesmo corpo do web: o `data` marca de onde veio a sessao, e o servidor usa
  // isso nos relatorios dele.
  resp = loginPost("anonymous-signup", "/auth/v1/signup",
                    "{\"data\":{\"tv_client\":\"webos\"}}", NULL, &st);
  if (resp && st >= 200 && st < 300 && guardarTokens(resp, 1)) { free(resp); return 1; }
  free(resp);
  // A transport/server failure cannot be fixed by changing the grant. Only
  // an HTTP rejection of signup justifies the legacy anonymous-grant fallback.
  if (falhaServidor(st) || (st >= 200 && st < 300)) {
    erroServidor(st);
    if (st >= 200 && st < 300) {
      snprintf(erro, sizeof erro, "HTTP %d [response]", st);
      printf("[login] stage=anonymous-response class=response http=%d curl=0 utc=%lld\n",
             st, (long long)time(NULL));
    }
    return 0;
  }
  resp = loginPost("anonymous-grant", "/auth/v1/token?grant_type=anonymous", "{}", NULL, &st);
  if (resp && st >= 200 && st < 300 && guardarTokens(resp, 1)) { free(resp); return 1; }
  printf("[sessao] sessao anonima: HTTP %d class=%s\n", st, loginClasse(st));
  if (falhaServidor(st)) erroServidor(st);
  else snprintf(erro, sizeof erro, "sessao anonima recusada (HTTP %d)", st);
  free(resp);
  return 0;
}

// ---------------------------------------------------------------- renovacao

static void apagar(volatile char *p, size_t n) { while (n--) *p++ = 0; }

// UMA RENOVACAO POR VEZ (#203). `visto` e o token com que o chamador levou o
// 401; NULL quando a renovacao e por vencimento (token vencido antes da RPC).
//   - Se outro fio ja trocou o token (acesso != visto, ou nao esta mais
//     vencido), nao renova: devolve 1 e o chamador repete com o token novo.
//   - Se outro fio esta renovando agora, espera ele terminar (tokCond) e usa o
//     resultado DELE: dez fios com 401 no mesmo segundo fazem UMA renovacao, e
//     com o servidor em 504 fazem UM pedido, nao dez.
//   - So o fio que renova vai a rede, e sem tokTrava presa.
// Sem `visto`, renova so se o token vence em `folga` segundos ou menos.
// 1 = renovado (por este fio ou por outro); 0 = recusado de verdade (sessao
// encerrada); -1 = o servidor nao respondeu: a sessao FICA, e a proxima
// chamada tenta de novo. *stOut recebe o HTTP da renovacao que decidiu.
static int renovarToken(const char *visto, long folga, int *stOut) {
  Jsw w;
  char *resp;
  char r[TOKMAX], a2[TOKMAX], r2[TOKMAX];
  int st = 0, ok, ehAnon;
  *stOut = 0;
  pthread_mutex_lock(&tokTrava);
  for (;;) {
    if (visto ? (acesso[0] && strcmp(acesso, visto)) : (acesso[0] && !vencidoEm(folga))) {
      pthread_mutex_unlock(&tokTrava);
      return 1;
    }
    if (!renovar[0]) { pthread_mutex_unlock(&tokTrava); return 0; }
    if (!renovando) break;
    { unsigned minha = rodada;
      while (renovando && rodada == minha) pthread_cond_wait(&tokCond, &tokTrava);
      if (rodada != minha && rodadaRes <= 0) {
        // A rodada que esperei falhou: herdo o resultado em vez de bater no
        // servidor de novo com o mesmo refresh token.
        int res = rodadaRes;
        *stOut = rodadaSt;
        pthread_mutex_unlock(&tokTrava);
        return res;
      }
    }
    // Rodada terminou bem (ou foi de outra sessao): reavalia do topo.
  }
  renovando = 1;
  snprintf(r, sizeof r, "%s", renovar);
  ehAnon = anonima;
  pthread_mutex_unlock(&tokTrava);

  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "refresh_token", r);
  jsw_obj_fim(&w);
  resp = nuvem_post("/auth/v1/token?grant_type=refresh_token",
                    jsw_texto_final(&w), NULL, &st);
  jsw_livre(&w);
  ok = (resp && st >= 200 && st < 300 && extrairTokens(resp, a2, r2));
  free(resp);

  pthread_mutex_lock(&tokTrava);
  // A SESSAO PODE TER MUDADO durante a rede: sessao_sair, ou um login novo.
  // Resposta de um refresh token que ja nao e o da sessao nao grava nada e,
  // se for recusa, nao apaga a sessao nova de ninguem.
  if (strcmp(renovar, r)) {
    rodadaRes = 1;   // quem esperava reavalia contra a sessao nova
  } else if (ok) {
    gravarTokensL(a2, r2, ehAnon);
    rodadaRes = 1;
  } else if (falhaServidor(st)) {
    rodadaRes = -1;
  } else {
    // Renovacao recusada e o fim da sessao, nao um erro transitorio: insistir
    // com um refresh token invalido devolve 400 para sempre. DECISAO (#203):
    // continua deslogando daqui, de um fio de trabalho — e o mesmo que o app ja
    // fazia, e e o certo SO porque agora (a) e uma recusa 4xx do servidor, nunca
    // falha de transporte (#215), e (b) a renovacao e unica: o 400 de "refresh
    // token ja usado" que a corrida produzia entre dois fios deste app nao
    // acontece mais. Um 4xx aqui e de fato o servidor dizendo que a sessao acabou.
    printf("[sessao] renovacao recusada (HTTP %d): saindo\n", st);
    limpar();
    dados_apagar(ARQ_SESSAO);
    estado = SES_DESLOGADO;
    rodadaRes = 0;
  }
  rodadaSt = st;
  rodada++;
  renovando = 0;
  ok = rodadaRes;
  pthread_cond_broadcast(&tokCond);
  pthread_mutex_unlock(&tokTrava);
  apagar(r, sizeof r);
  *stOut = st;
  if (ok < 0) {
    // O SERVIDOR CAIU, O TOKEN NAO (#215). Ate aqui qualquer falha da
    // renovacao apagava a sessao do disco: com o servidor da conta em 504 por
    // horas, cada TV cujo token vencesse nesse intervalo saia da conta sozinha
    // — e nao conseguia entrar de novo, porque o login fala com o mesmo
    // servidor. So uma RECUSA (4xx) encerra a sessao.
    printf("[sessao] renovacao sem resposta do servidor (HTTP %d): sessao mantida\n", st);
    nuvem_falhou();
  }
  return ok;
}

// ---------------------------------------------------------------- RPC

// Mesma logica para RPC/funcao (POST) e tabela (GET). O token vai para a rede
// como COPIA local, nunca o buffer `acesso` (que outro fio pode reescrever).
static char *pedir(int tabela, const char *a1, const char *a2, int *status) {
  char tok[TOKMAX];
  char *resp;
  int st = 0, precisa, temR;
  if (!nuvem_pronta()) { if (status) *status = 0; return NULL; }
  // Token vencido e servidor sem responder a renovacao: nem tenta a RPC (ela
  // voltaria 401 e pediria outra renovacao). O status e o da renovacao, para
  // quem chamou saber que a falha e do servidor e usar a copia (sync.c).
  pthread_mutex_lock(&tokTrava);
  precisa = vencido() && renovar[0];
  pthread_mutex_unlock(&tokTrava);
  if (precisa) {
    int stR;
    if (renovarToken(NULL, 30, &stR) < 0) { if (status) *status = stR; return NULL; }
  }
  copiarAcesso(tok, sizeof tok);
  resp = tabela ? nuvem_tabela(a1, a2, tok, &st) : nuvem_post(a1, a2, tok, &st);
  pthread_mutex_lock(&tokTrava);
  temR = renovar[0] != 0;
  pthread_mutex_unlock(&tokTrava);
  if (st == 401 && temR) {
    int rr, stR;
    free(resp);
    rr = renovarToken(tok, 30, &stR);
    if (rr <= 0) { if (status) *status = rr < 0 ? stR : 401; return NULL; }
    copiarAcesso(tok, sizeof tok);
    resp = tabela ? nuvem_tabela(a1, a2, tok, &st) : nuvem_post(a1, a2, tok, &st);
  }
  apagar(tok, sizeof tok);
  if (status) *status = st;
  // 429 tambem freia: e o servidor pedindo menos pedidos, e o ciclo de sync
  // mandaria mais dez em seguida.
  if (!resp || st == 0 || st == 429 || st >= 500) nuvem_falhou();
  else nuvem_ok();
  return resp;
}

static int renovarNuvioToken(const char *visto, long folga, int *stOut) {
  Jsw w;
  char *resp;
  char r[TOKMAX], a2[TOKMAX], r2[TOKMAX];
  int st = 0, ok;
  *stOut = 0;
  if (!nuvem_supabase_pronta()) return 0;
  pthread_mutex_lock(&tokTrava);
  for (;;) {
    if (visto ? (nvAcesso[0] && strcmp(nvAcesso, visto)) : (nvAcesso[0] && !nvVencidoEm(folga))) {
      pthread_mutex_unlock(&tokTrava);
      return 1;
    }
    if (!nvRenovar[0]) { pthread_mutex_unlock(&tokTrava); return 0; }
    if (!nvRenovando) break;
    { unsigned minha = nvRodada;
      while (nvRenovando && nvRodada == minha) pthread_cond_wait(&tokCond, &tokTrava);
      if (nvRodada != minha && nvRodadaRes <= 0) {
        int res = nvRodadaRes;
        *stOut = nvRodadaSt;
        pthread_mutex_unlock(&tokTrava);
        return res;
      }
    }
  }
  nvRenovando = 1;
  snprintf(r, sizeof r, "%s", nvRenovar);
  pthread_mutex_unlock(&tokTrava);

  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "refresh_token", r);
  jsw_obj_fim(&w);
  resp = nuvem_post("/auth/v1/token?grant_type=refresh_token",
                    jsw_texto_final(&w), NULL, &st);
  jsw_livre(&w);
  ok = (resp && st >= 200 && st < 300 && extrairTokens(resp, a2, r2));
  free(resp);

  pthread_mutex_lock(&tokTrava);
  if (strcmp(nvRenovar, r)) {
    nvRodadaRes = 1;
  } else if (ok) {
    snprintf(nvAcesso, sizeof nvAcesso, "%s", a2);
    snprintf(nvRenovar, sizeof nvRenovar, "%s", r2);
    nvLerJwtL(nvAcesso);
    nvAtiva = 1;
    nvEstado = NV_NUVIO_LIGADO;
    gravarNuvioL();
    nvRodadaRes = 1;
  } else if (falhaServidor(st)) {
    nvRodadaRes = -1;
  } else {
    printf("[sessao] Conta Nuvio: renovacao recusada (HTTP %d), desconectando rastreamento Nuvio\n", st);
    limparNuvioL();
    dados_apagar(ARQ_NUVIO_SYNC);
    dados_sincronizar_logo();
    nvEstado = NV_NUVIO_PARADO;
    nvRodadaRes = 0;
  }
  nvRodadaSt = st;
  nvRodada++;
  nvRenovando = 0;
  ok = nvRodadaRes;
  pthread_cond_broadcast(&tokCond);
  pthread_mutex_unlock(&tokTrava);
  apagar(r, sizeof r);
  apagar(a2, sizeof a2);
  apagar(r2, sizeof r2);
  *stOut = st;
  if (ok < 0) nuvem_falhou();
  return ok;
}

static char *chamar(const char *caminho, const char *corpo, int *status) {
  return pedir(0, caminho, corpo, status);
}

char *sessao_rpc(const char *funcao, const char *corpoJson, int *status) {
  char caminho[300];
  if (status) *status = 0;
  if (!nuvem_supabase_pronta() || !funcao || !*funcao) return NULL;
  if (bcAtiva) {
    char tok[TOKMAX];
    char *resp;
    int st = 0, precisa, temR, ativa;
    if (!nvSyncRpcPermitida(funcao)) return NULL;
    pthread_mutex_lock(&tokTrava);
    ativa = nvAtiva && nvAcesso[0] != 0;
    precisa = ativa && nvVencidoEm(30) && nvRenovar[0];
    pthread_mutex_unlock(&tokTrava);
    if (!ativa) return NULL;
    if (precisa) {
      int stR = 0;
      int rr = renovarNuvioToken(NULL, 30, &stR);
      if (rr <= 0) { if (status) *status = stR ? stR : 401; return NULL; }
    }
    pthread_mutex_lock(&tokTrava);
    snprintf(tok, sizeof tok, "%s", nvAtiva ? nvAcesso : "");
    temR = nvRenovar[0] != 0;
    pthread_mutex_unlock(&tokTrava);
    if (!tok[0]) return NULL;
    snprintf(caminho, sizeof caminho, "/rest/v1/rpc/%s", funcao);
    resp = nuvem_post(caminho, corpoJson, tok, &st);
    if ((st == 401 || st == 403) && temR) {
      int rr, stR = 0;
      free(resp);
      rr = renovarNuvioToken(tok, 30, &stR);
      if (rr <= 0) { apagar(tok, sizeof tok); if (status) *status = rr < 0 ? stR : (stR ? stR : st); return NULL; }
      pthread_mutex_lock(&tokTrava);
      snprintf(tok, sizeof tok, "%s", nvAtiva ? nvAcesso : "");
      pthread_mutex_unlock(&tokTrava);
      if (!tok[0]) return NULL;
      resp = nuvem_post(caminho, corpoJson, tok, &st);
    }
    apagar(tok, sizeof tok);
    if (status) *status = st;
    if (!resp || st == 0 || st == 429 || st >= 500) nuvem_falhou();
    else nuvem_ok();
    return resp;
  }
  snprintf(caminho, sizeof caminho, "/rest/v1/rpc/%s", funcao);
  return chamar(caminho, corpoJson, status);
}

char *sessao_tabela(const char *tabela, const char *consulta, int *status) {
  if (status) *status = 0;
  if (!nuvem_supabase_pronta() || !tabela || !*tabela) return NULL;
  if (bcAtiva) {
    char tok[TOKMAX];
    char *resp;
    int st = 0, precisa, temR;
    // Em modo BestCine TV, permite leitura EXCLUSIVA da tabela `addons` da Conta Nuvio
    // (somente leitura: addons externos de catalogo sao filtrados em 2 camadas).
    if (!nvAtiva || strcmp(tabela, "addons") != 0) return NULL;
    pthread_mutex_lock(&tokTrava);
    precisa = nvVencidoEm(30) && nvRenovar[0];
    pthread_mutex_unlock(&tokTrava);
    if (precisa) {
      int stR = 0;
      if (renovarNuvioToken(NULL, 30, &stR) < 0) { if (status) *status = stR; return NULL; }
    }
    pthread_mutex_lock(&tokTrava);
    snprintf(tok, sizeof tok, "%s", nvAtiva ? nvAcesso : "");
    temR = nvRenovar[0] != 0;
    pthread_mutex_unlock(&tokTrava);
    if (!tok[0]) return NULL;
    resp = nuvem_tabela(tabela, consulta, tok, &st);
    if (st == 401 && temR) {
      int rr, stR = 0;
      free(resp);
      rr = renovarNuvioToken(tok, 30, &stR);
      if (rr <= 0) { apagar(tok, sizeof tok); if (status) *status = rr < 0 ? stR : 401; return NULL; }
      pthread_mutex_lock(&tokTrava);
      snprintf(tok, sizeof tok, "%s", nvAtiva ? nvAcesso : "");
      pthread_mutex_unlock(&tokTrava);
      resp = nuvem_tabela(tabela, consulta, tok, &st);
    }
    apagar(tok, sizeof tok);
    if (status) *status = st;
    if (!resp || st == 0 || st == 429 || st >= 500) nuvem_falhou();
    else nuvem_ok();
    return resp;
  }
  return pedir(1, tabela, consulta, status);
}

char *sessao_funcao(const char *nome, const char *corpoJson, int *status) {
  char caminho[300];
  if (status) *status = 0;
  if (bcAtiva || !nuvem_supabase_pronta() || !nome || !*nome) return NULL;
  snprintf(caminho, sizeof caminho, "/functions/v1/%s", nome);
  return chamar(caminho, corpoJson, status);
}

// ---------------------------------------------------------------- login

// Passo 1+2 (BestCine TV): pede codigo temporario e URL de QR em /api/tv/code.
static void *fioPedir(void *u) {
  char urlReq[420];
  const char *cab[3] = { "Accept: application/json", "Cache-Control: no-store", NULL };
  char *resp = NULL;
  int st = 0;
  (void)u;
#ifdef NV_TPK40
  nv_tpk40_etapa("note sign-in-thread started");   // rastro do Tizen 4/5 (#180)
#endif
  erro[0] = 0;
  codigo[0] = 0;
  urlLogin[0] = 0;
  nonce[0] = 0;

  snprintf(urlReq, sizeof urlReq, "%s/api/tv/code", nuvem_bestcine_url());
  resp = rede_postar_st(urlReq, 20, cab, "{}", &st);

  if (resp && st >= 200 && st < 300) {
    const char *fim = resp + strlen(resp);
    double intervalo;
    js_texto(resp, fim, "device_code", nonce, sizeof nonce);
    js_texto(resp, fim, "display_code", codigo, sizeof codigo);
    if (!codigo[0]) js_texto(resp, fim, "user_code", codigo, sizeof codigo);
    js_texto(resp, fim, "verify_url", urlLogin, sizeof urlLogin);
    intervalo = js_num(resp, fim, "interval", 3);
    if (intervalo >= 2.0 && intervalo <= 15.0) pollMs = (unsigned)(intervalo * 1000.0);
  }

  if (!nonce[0] || !codigo[0]) {
    printf("[login] bestcine /api/tv/code falhou http=%d curl=%d\n", st, loginCurl(st));
    if (st == 0) {
      snprintf(erro, sizeof erro, "Não foi possível conectar ao BestCine. Verifique sua internet/DNS.");
      anexarTransporte(erro, sizeof erro, st);
    } else if (st == 429) {
      snprintf(erro, sizeof erro, "Muitas tentativas. Aguarde um minuto e tente novamente.");
    } else {
      snprintf(erro, sizeof erro, "Servidor BestCine retornou HTTP %d ao gerar o QR Code.", st);
    }
    estado = SES_ERRO;
  } else {
    if (!urlLogin[0])
      snprintf(urlLogin, sizeof urlLogin, "%s/tv?code=%s", nuvem_bestcine_url(), codigo);
    estado = SES_AGUARDANDO;
  }
  free(resp);
  passoPronto = 1;
  return NULL;
}

// Passo 3 (BestCine TV): consulta /api/tv/poll?device_code=... ate o usuario autorizar no celular.
static void *fioPoll(void *u) {
  char urlReq[520];
  const char *cab[3] = { "Accept: application/json", "Cache-Control: no-store", NULL };
  char *resp = NULL;
  int st = 0;
  char status[48];
  (void)u;

  if (!nonce[0]) {
    estado = SES_ERRO;
    snprintf(erro, sizeof erro, "Sessão de QR Code inválida. Tente novamente.");
    passoPronto = 1;
    return NULL;
  }

  snprintf(urlReq, sizeof urlReq, "%s/api/tv/poll?device_code=%s", nuvem_bestcine_url(), nonce);
  resp = rede_baixar_st(urlReq, 15, cab, &st);

  if (st == 410 || st == 400) {
    snprintf(erro, sizeof erro, "O código expirou. Clique em Tentar de novo para gerar outro QR Code.");
    estado = SES_ERRO;
    codigo[0] = 0;
    nonce[0] = 0;
    free(resp);
    passoPronto = 1;
    return NULL;
  }

  status[0] = 0;
  if (resp && st >= 200 && st < 300) {
    js_texto(resp, resp + strlen(resp), "status", status, sizeof status);
  }

  if (!strcmp(status, "approved")) {
    char banMsg[240];
    int ok;
    banMsg[0] = 0;
    estado = SES_TROCANDO;
    ok = aplicarUsuarioBestCine(resp, banMsg, sizeof banMsg);
    if (ok == 1) {
      estado = SES_LOGADO;
      codigo[0] = 0;
      nonce[0] = 0;
      printf("[sessao] BestCine TV conectado: %s (%s)\n", bcNome, bcPlano);
    } else if (ok < 0) {
      snprintf(erro, sizeof erro, "%s", banMsg[0] ? banMsg : "Sua conta BestCine está suspensa.");
      estado = SES_ERRO;
      codigo[0] = 0;
      nonce[0] = 0;
    } else {
      snprintf(erro, sizeof erro, "Resposta inválida do servidor BestCine ao confirmar login.");
      estado = SES_ERRO;
    }
  } else if (!strcmp(status, "expired") || !strcmp(status, "cancelled")) {
    snprintf(erro, sizeof erro, "O código expirou. Gere um novo QR Code.");
    estado = SES_ERRO;
    codigo[0] = 0;
    nonce[0] = 0;
  }

  free(resp);
  passoPronto = 1;
  return NULL;
}

// ---------------------------------------------------------------- e-mail


// A FRASE, nunca o corpo cru: o corpo de erro do GoTrue nao traz segredo, mas
// vem em ingles e com codigo interno. Dois formatos convivem: o antigo
// {"error":"invalid_grant","error_description":"Invalid login credentials"} e
// o novo {"error_code":"invalid_credentials","msg":"..."}.
void sessao_email_erro_de(int st, const char *corpo, char *dst, unsigned tam) {
  char cod[80], desc[200];
  const char *fim;
  cod[0] = desc[0] = 0;
  if (corpo) {
    fim = corpo + strlen(corpo);
    js_texto(corpo, fim, "error_code", cod, sizeof cod);
    if (!cod[0]) js_texto(corpo, fim, "error", cod, sizeof cod);
    js_texto(corpo, fim, "error_description", desc, sizeof desc);
    if (!desc[0]) js_texto(corpo, fim, "msg", desc, sizeof desc);
    if (!desc[0]) js_texto(corpo, fim, "message", desc, sizeof desc);
  }
  if (st == 0 || st >= 500) {
    if (st) snprintf(dst, tam, i18n("O servidor da conta Nuvio não respondeu (HTTP %d). Tente de novo em alguns minutos."), st);
    else    snprintf(dst, tam, "%s", i18n("O servidor da conta Nuvio não respondeu. Tente de novo em alguns minutos."));
  } else if (st == 429 || !strcmp(cod, "over_request_rate_limit") ||
             !strcmp(cod, "over_email_send_rate_limit")) {
    snprintf(dst, tam, "%s", i18n("Muitas tentativas. Espere um minuto e tente de novo."));
  } else if (!strcmp(cod, "email_not_confirmed") || strstr(desc, "not confirmed")) {
    snprintf(dst, tam, "%s", i18n("Este e-mail ainda não foi confirmado. Abra o link que a Nuvio mandou e tente de novo."));
  } else if (!strcmp(cod, "invalid_credentials") || !strcmp(cod, "invalid_grant") ||
             strstr(desc, "Invalid login credentials") || st == 400) {
    snprintf(dst, tam, "%s", i18n("E-mail ou senha incorretos."));
  } else {
    snprintf(dst, tam, i18n("O servidor da conta Nuvio recusou o login (HTTP %d)."), st);
  }
}

static void *fioEmail(void *u) {
  Jsw w;
  char *resp;
  int st = 0;
  (void)u;
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "email", emailPend);
  jsw_cs(&w, "password", senhaPend);
  jsw_obj_fim(&w);
  apagar(senhaPend, sizeof senhaPend);
  resp = loginPost("email", "/auth/v1/token?grant_type=password", jsw_texto_final(&w), NULL, &st);
  { char *t = (char *)jsw_texto_final(&w); if (t) apagar(t, strlen(t)); }
  jsw_livre(&w);
  apagar(emailPend, sizeof emailPend);
  if (resp && st >= 200 && st < 300 && guardarTokens(resp, 0)) {
    erroEmail[0] = 0;
    codigo[0] = 0;
    estado = SES_LOGADO;
    printf("[sessao] logado por e-mail como %s\n", sub[0] ? sub : "(sem sub)");
  } else {
    // So o status vai para o log: o corpo de erro do GoTrue repete o e-mail
    // em algumas versoes ("User with email x not found").
    printf("[login] stage=email-response class=%s http=%d curl=%d utc=%lld\n",
           loginClasse(st), st, loginCurl(st), (long long)time(NULL));
    sessao_email_erro_de(st == 200 ? 0 : st, resp, erroEmail, sizeof erroEmail);
    anexarTransporte(erroEmail, sizeof erroEmail, st);
    if (st >= 200 && st < 300)
      snprintf(erroEmail, sizeof erroEmail, "%s [response]", i18n("O servidor da conta Nuvio não respondeu. Tente de novo em alguns minutos."));
    estado = SES_DESLOGADO;
  }
  if (resp) { apagar(resp, strlen(resp)); free(resp); }
  passoPronto = 1;
  return NULL;
}

static void soltar(void *(*rotina)(void *));

void sessao_login_email(const char *email, const char *senha) {
  if (!nuvem_pronta()) {
    snprintf(erroEmail, sizeof erroEmail, "%s", i18n("Este pacote foi montado sem servidor."));
    return;
  }
  if (estado == SES_EMAIL || emailPedido) return;
  snprintf(emailPend, sizeof emailPend, "%s", email ? email : "");
  snprintf(senhaPend, sizeof senhaPend, "%s", senha ? senha : "");
  erroEmail[0] = 0;
  // O QR para aqui: com o estado fora de AGUARDANDO o poll nao e reagendado.
  // Um pedido de codigo ou poll ja em voo termina antes (sessao_passo so
  // solta o fio do e-mail com fioVivo em 0) — dois fios nunca escrevem os
  // tokens ao mesmo tempo.
  codigo[0] = 0;
  estado = SES_EMAIL;
  emailPedido = 1;
  sessao_passo(0);
}

const char *sessao_erro_email(void) { return erroEmail; }

static void soltar(void *(*rotina)(void *)) {
  if (fioVivo) return;
  passoPronto = 0;
  if (pthread_create(&fio, NULL, rotina, NULL) == 0) {
    pthread_detach(fio);
    fioVivo = 1;
  } else {
    snprintf(erro, sizeof erro, "sem fio para falar com o servidor");
    estado = SES_ERRO;
  }
}

void sessao_iniciar(void) {
  char *buf = dados_ler(ARQ_SESSAO);
  char *l1, *l2, *l3;
  if (!buf) return;
  if (!strncmp(buf, "BESTCINE_V1\n", 12)) {
    char *p = buf + 12;
    char *linhas[7] = {0};
    int k = 0;
    while (k < 7 && p && *p) {
      linhas[k++] = p;
      p = strchr(p, '\n');
      if (p) *p++ = 0;
      apararFimLinha(linhas[k - 1]);
    }
    if (linhas[0] && strncmp(linhas[0], "bc_", 3) == 0) {
      bcAtiva = 1;
      anonima = 0;
      expiraEm = 0;
      snprintf(bcToken, sizeof bcToken, "%s", linhas[0]);
      snprintf(acesso, sizeof acesso, "%s", linhas[0]);
      snprintf(sub, sizeof sub, "%s", (linhas[1] && linhas[1][0]) ? linhas[1] : "bc_user");
      snprintf(bcNome, sizeof bcNome, "%s", (linhas[2] && linhas[2][0]) ? linhas[2] : "Conta BestCine");
      snprintf(bcEmail, sizeof bcEmail, "%s", linhas[3] ? linhas[3] : "");
      snprintf(bcPlano, sizeof bcPlano, "%s", (linhas[4] && linhas[4][0]) ? linhas[4] : "gratuito");
      snprintf(bcVencimento, sizeof bcVencimento, "%s", linhas[5] ? linhas[5] : "");
      if (linhas[6] && (!strncmp(linhas[6], "https://", 8) || !strncmp(linhas[6], "http://", 7)))
        snprintf(bcAvatar, sizeof bcAvatar, "%s", linhas[6]);
      else
        bcAvatar[0] = 0;
      estado = SES_LOGADO;
      printf("[sessao] BestCine TV restaurada (%s / %s)\n", bcNome, bcPlano);
      carregarNuvio();
    } else {
      dados_apagar(ARQ_SESSAO);
    }
    free(buf);
    return;
  }
  l1 = buf;
  l2 = strchr(l1, '\n');
  if (l2) { *l2++ = 0; l3 = strchr(l2, '\n'); if (l3) *l3++ = 0; } else l3 = NULL;
  snprintf(acesso, sizeof acesso, "%s", l1);
  snprintf(renovar, sizeof renovar, "%s", l2 ? l2 : "");
  anonima = (l3 && atoi(l3) == 1);
  free(buf);
  // SESSAO PELA METADE nunca vira estado (#223): arquivo truncado, token que
  // nao e JWT, ou conta sem `sub`. Descarta de memoria e de disco e cai na tela
  // de login — antes o app subia "logado" sem conta e a tela ficava em branco
  // ate a pessoa limpar os dados.
  lerJwt(acesso);
  if (acesso[0] && (!jwtValido(acesso) || (!anonima && !sub[0]))) {
    printf("[sessao] sessao gravada invalida: descartada, indo para o login\n");
    limpar();
    dados_apagar(ARQ_SESSAO);
    return;
  }
  // Sessao anonima gravada NAO conta como conta: ela existe so como degrau para
  // pedir o codigo, e tratar isso como "logado" faria o app pular a tela de
  // login e depois falhar em todo sync com 401 sem explicar nada.
  if (acesso[0] && !anonima) {
    estado = SES_LOGADO;
    printf("[sessao] sessao restaurada (%s)\n", sub[0] ? sub : "sem sub");
  }
}

SesEstado   sessao_estado(void)   { return estado; }
// Ter conta e uma questao de TOKEN, nao do estado da tela: se a pessoa abre a
// tela de login estando logada e a tentativa falha, o estado vira SES_ERRO mas
// a sessao anterior continua boa. Amarrar isto ao estado deslogaria alguem por
// causa de um erro que nao tocou na sessao dela.
int sessao_logada(void) {
  int r;
  pthread_mutex_lock(&tokTrava);
  r = acesso[0] != 0 && !anonima;
  pthread_mutex_unlock(&tokTrava);
  return r;
}
const char *sessao_codigo(void)   { return codigo; }
const char *sessao_url_login(void){ return urlLogin; }
const char *sessao_erro(void)     { return erro; }
// Ponteiro sem trava, de proposito (~30 chamadores): `sub` so muda quando a
// CONTA muda (login/saida, no laco principal); a renovacao do mesmo usuario nao
// reescreve o texto (ver lerJwt).
const char *sessao_usuario(void)  { return sub; }

int         sessao_bc_ativa(void)      { return bcAtiva && bcToken[0] != 0; }
const char *sessao_bc_token(void)      { return bcToken; }
int sessao_bc_token_copiar(char *dst, size_t n) {
  if (!dst || !n) return 0;
  dst[0] = 0;
  pthread_mutex_lock(&tokTrava);
  if (bcAtiva && bcToken[0]) snprintf(dst, n, "%s", bcToken);
  pthread_mutex_unlock(&tokTrava);
  return dst[0] != 0;
}
const char *sessao_bc_nome(void)       { return bcNome; }
const char *sessao_bc_avatar(void)     { return bcAvatar; }
const char *sessao_bc_email(void)      { return bcEmail; }
const char *sessao_bc_plano(void)      { return bcPlano; }
const char *sessao_bc_vencimento(void) { return bcVencimento; }

int sessao_bc_manifest_url(char *dst, size_t n) {
  char tok[96];
  if (!dst || !n) return 0;
  dst[0] = 0;
  pthread_mutex_lock(&tokTrava);
  snprintf(tok, sizeof tok, "%s", bcAtiva ? bcToken : "");
  pthread_mutex_unlock(&tokTrava);
  if (!tok[0]) return 0;
  snprintf(dst, n, "%s/%s/manifest.json", nuvem_bestcine_url(), tok);
  return 1;
}

int sessao_bc_atualizar_status(void) {
  char tok[96], urlReq[420], banMsg[240];
  const char *cab[3] = { "Accept: application/json", "Cache-Control: no-store", NULL };
  char *resp = NULL;
  int st = 0, ok;
  pthread_mutex_lock(&tokTrava);
  snprintf(tok, sizeof tok, "%s", bcAtiva ? bcToken : "");
  pthread_mutex_unlock(&tokTrava);
  if (!tok[0]) return 0;

  snprintf(urlReq, sizeof urlReq, "%s/api/app/status?token=%s", nuvem_bestcine_url(), tok);
  resp = rede_baixar_st(urlReq, 15, cab, &st);
  if (!resp || st == 0 || st >= 500 || st == 429) {
    free(resp);
    return 0; // erro temporario: preserva a sessao local
  }
  if (st == 401 || strstr(resp, "\"token_invalido\":true")) {
    free(resp);
    codigo[0] = 0;
    snprintf(erro, sizeof erro, "Sessão expirada ou token redefinido. Escaneie o QR Code novamente.");
    estado = SES_ERRO;
    pthread_mutex_lock(&tokTrava);
    limpar();
    dados_apagar(ARQ_SESSAO);
    pthread_mutex_unlock(&tokTrava);
    printf("[sessao] sessao BestCine encerrada (token invalido/revogado)\n");
    return -1;
  }
  banMsg[0] = 0;
  ok = aplicarUsuarioBestCine(resp, banMsg, sizeof banMsg);
  free(resp);
  if (ok < 0) {
    codigo[0] = 0;
    snprintf(erro, sizeof erro, "%s", banMsg[0] ? banMsg : "Sua conta BestCine está suspensa.");
    estado = SES_ERRO;
    pthread_mutex_lock(&tokTrava);
    limpar();
    dados_apagar(ARQ_SESSAO);
    pthread_mutex_unlock(&tokTrava);
    printf("[sessao] sessao BestCine encerrada (conta suspensa/banida)\n");
    return -1;
  }
  return ok == 1 ? 1 : 0;
}

#define BC_VIGIA_INTERVALO_MS 60000u
static pthread_mutex_t bcVigiaTrava = PTHREAD_MUTEX_INITIALIZER;
static int bcVigiaVivo;
static unsigned bcVigiaUltimoMs;

static void *fioBcVigiar(void *u) {
  (void)u;
  sessao_bc_atualizar_status();
  pthread_mutex_lock(&bcVigiaTrava);
  bcVigiaVivo = 0;
  pthread_mutex_unlock(&bcVigiaTrava);
  return NULL;
}

void sessao_bc_vigiar(unsigned agoraMs) {
  pthread_t t;
  if (!sessao_bc_ativa()) {
    bcVigiaUltimoMs = 0;
    return;
  }
  if (!bcVigiaUltimoMs) {
    bcVigiaUltimoMs = agoraMs ? agoraMs : 1u;
    return;
  }
  if ((unsigned)(agoraMs - bcVigiaUltimoMs) < BC_VIGIA_INTERVALO_MS) return;
  pthread_mutex_lock(&bcVigiaTrava);
  if (bcVigiaVivo) {
    pthread_mutex_unlock(&bcVigiaTrava);
    return;
  }
  bcVigiaVivo = 1;
  bcVigiaUltimoMs = agoraMs ? agoraMs : 1u;
  pthread_mutex_unlock(&bcVigiaTrava);
  if (pthread_create(&t, NULL, fioBcVigiar, NULL) == 0) {
    pthread_detach(t);
  } else {
    pthread_mutex_lock(&bcVigiaTrava);
    bcVigiaVivo = 0;
    pthread_mutex_unlock(&bcVigiaTrava);
  }
}
// "" para sessao anonima de proposito — ver a nota em sessao.h.
// Quem chama e um fio de trabalho (recomenda, avisos, atividade) e pode estar
// na rede: a renovacao roda AQUI, no fio de quem pediu, sem tokTrava presa.
// Nunca chamar com trava de outro modulo presa (ver a regra de ordem la em cima).
int sessao_token_copiar(char *dst, size_t n) {
  int tem, precisa, st = 0;
  if (!dst || !n) return 0;
  dst[0] = 0;
  // Nunca envia o token BestCine (bc_...) para servicos externos de Nuvio/Supabase.
  if (bcAtiva) return 0;
  pthread_mutex_lock(&tokTrava);
  precisa = acesso[0] != 0 && !anonima && vencidoEm(60);
  pthread_mutex_unlock(&tokTrava);
  if (precisa && renovarToken(NULL, 60, &st) <= 0) return 0;
  pthread_mutex_lock(&tokTrava);
  tem = acesso[0] != 0 && !anonima;
  snprintf(dst, n, "%s", tem ? acesso : "");
  pthread_mutex_unlock(&tokTrava);
  return tem && dst[0];
}

int sessao_identidade_local_copiar(char *usuario, size_t nUsuario, char *jwt, size_t nJwt) {
  const char *tokSrc;
  if (!usuario || !nUsuario || !jwt || !nJwt) return 0;
  usuario[0] = jwt[0] = 0;
  pthread_mutex_lock(&tokTrava);
  tokSrc = (bcAtiva && nvAtiva && nvAcesso[0]) ? nvAcesso : acesso;
  int tem = !anonima && tokSrc[0] && sub[0] && strlen(sub) < nUsuario && strlen(tokSrc) < nJwt;
  if (tem) {
    snprintf(usuario, nUsuario, "%s", sub);
    snprintf(jwt, nJwt, "%s", tokSrc);
  }
  pthread_mutex_unlock(&tokTrava);
  return tem;
}

void sessao_token_recusado(const char *tok) {
  int st = 0;
  if (!tok || !*tok) return;
  if (bcAtiva) {
    if (nvAtiva) renovarNuvioToken(tok, 30, &st);
    return;
  }
  pthread_mutex_lock(&tokTrava);
  if (!strcmp(tok, acesso)) invalidarPerfil();
  pthread_mutex_unlock(&tokTrava);
  renovarToken(tok, 30, &st);
}

void sessao_login_comecar(void) {
  if (!nuvem_pronta()) {
    snprintf(erro, sizeof erro, "app sem configuracao de servidor");
    estado = SES_ERRO;
    return;
  }
  if (estado == SES_PEDINDO || estado == SES_AGUARDANDO || estado == SES_TROCANDO ||
      estado == SES_EMAIL || emailPedido) return;
  erro[0] = 0;
  codigo[0] = 0;
  estado = SES_PEDINDO;
  loginComecouMs = 0;
  soltar(fioPedir);
}

void sessao_passo(unsigned agoraMs) {
  if (fioVivo && passoPronto) { fioVivo = 0; passoPronto = 0; }
  if (fioVivo) return;
  if (emailPedido) {
    emailPedido = 0;
    // Um fio do QR que acabou depois do pedido pode ter mexido no estado.
    if (sessao_logada() && estado == SES_LOGADO) {
      apagar(emailPend, sizeof emailPend); apagar(senhaPend, sizeof senhaPend);
      return;
    }
    estado = SES_EMAIL;
    soltar(fioEmail);
    if (!fioVivo) {
      apagar(emailPend, sizeof emailPend); apagar(senhaPend, sizeof senhaPend);
      snprintf(erroEmail, sizeof erroEmail, "%s", i18n("O servidor da conta Nuvio não respondeu. Tente de novo em alguns minutos."));
      estado = SES_DESLOGADO;
    }
    return;
  }

  if (estado == SES_AGUARDANDO) {
    if (!loginComecouMs) loginComecouMs = agoraMs;
    if (agoraMs - loginComecouMs > LOGIN_LIMITE_MS) {
      snprintf(erro, sizeof erro, "o código expirou");
      estado = SES_ERRO;
      codigo[0] = 0;
      return;
    }
    if (agoraMs >= proximoPoll) {
      proximoPoll = agoraMs + pollMs;
      soltar(fioPoll);
    }
  }
}

void sessao_cancelar(void) {
  if (estado == SES_PEDINDO || estado == SES_AGUARDANDO ||
      estado == SES_TROCANDO || estado == SES_ERRO) {
    codigo[0] = 0;
    erro[0] = 0;
    estado = sessao_logada() ? SES_LOGADO : SES_DESLOGADO;
  }
}

void sessao_sair(void) {
  pthread_mutex_lock(&tokTrava);
  limpar();
  dados_apagar(ARQ_SESSAO);
  dados_apagar(ARQ_NUVIO_SYNC);
  dados_sincronizar_logo();
  pthread_mutex_unlock(&tokTrava);
  codigo[0] = 0;
  erro[0] = 0;
  estado = SES_DESLOGADO;
  nvEstado = NV_NUVIO_PARADO;
  nvCodigo[0] = nvUrl[0] = nvDeviceCode[0] = nvNonce[0] = nvErro[0] = 0;
  apagar(nvAnonTok, sizeof nvAnonTok);
  printf("[sessao] sessao encerrada e apagada do disco\n");
}

// ---------------------------------------------------------------- Conta Nuvio (Rastreamento)

static void nvSoltar(void *(*rotina)(void *)) {
  if (nvFioVivo) return;
  nvPassoPronto = 0;
  if (pthread_create(&nvFio, NULL, rotina, NULL) == 0) {
    pthread_detach(nvFio);
    nvFioVivo = 1;
  } else {
    snprintf(nvErro, sizeof nvErro, "Sem thread disponível para conectar Conta Nuvio.");
    nvEstado = NV_NUVIO_ERRO;
  }
}

static void *fioNuvioPedir(void *u) {
  Jsw w;
  char *resp = NULL;
  char a[TOKMAX], r[TOKMAX];
  int st = 0;
  unsigned long s1 = (unsigned long)time(NULL);
  unsigned long s2 = (unsigned long)clock();
  unsigned long s3 = (unsigned long)(uintptr_t)&w;
  (void)u;

  nvErro[0] = nvCodigo[0] = nvUrl[0] = nvDeviceCode[0] = 0;
  apagar(nvAnonTok, sizeof nvAnonTok);
  snprintf(nvNonce, sizeof nvNonce, "%08lx%08lx%08lx", s1 ^ 0x5a3c91d7UL, s2 ^ 0xa5c3197dUL, s3);

  // Passo 1: sessao anonima temporaria no Supabase do Nuvio para iniciar o pareamento
  resp = nuvem_post("/auth/v1/signup", "{\"data\":{\"tv_client\":\"tv\"}}", NULL, &st);
  if (!(resp && st >= 200 && st < 300 && extrairTokens(resp, a, r))) {
    free(resp);
    resp = nuvem_post("/auth/v1/token?grant_type=anonymous", "{}", NULL, &st);
    if (!(resp && st >= 200 && st < 300 && extrairTokens(resp, a, r))) {
      free(resp);
      snprintf(nvErro, sizeof nvErro,
               st ? "Servidor Nuvio respondeu HTTP %d ao iniciar conexão."
                  : "Não foi possível conectar ao servidor da Conta Nuvio.", st);
      nvEstado = NV_NUVIO_ERRO;
      nvPassoPronto = 1;
      return NULL;
    }
  }
  free(resp);
  snprintf(nvAnonTok, sizeof nvAnonTok, "%s", a);
  apagar(a, sizeof a);
  apagar(r, sizeof r);

  // Passo 2: solicita codigo de pareamento de dispositivo
  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "p_device_nonce", nvNonce);
  jsw_cs(&w, "p_redirect_base_url", "https://nuvio.tv/link");
  jsw_cs(&w, "p_device_name", "BestCine TV");
  jsw_cs(&w, "p_device_type", "tv");
  jsw_obj_fim(&w);
  resp = nuvem_post("/rest/v1/rpc/start_device_login_session", jsw_texto_final(&w), nvAnonTok, &st);
  jsw_livre(&w);

  if (resp && st >= 200 && st < 300) {
    const char *fim = resp + strlen(resp);
    double intervalo;
    js_texto(resp, fim, "device_code", nvDeviceCode, sizeof nvDeviceCode);
    js_texto(resp, fim, "user_code", nvCodigo, sizeof nvCodigo);
    js_texto(resp, fim, "verification_uri_complete", nvUrl, sizeof nvUrl);
    if (!nvUrl[0]) js_texto(resp, fim, "verification_uri", nvUrl, sizeof nvUrl);
    intervalo = js_num(resp, fim, "poll_interval_seconds", 3);
    if (intervalo >= 2.0 && intervalo <= 15.0) nvPollMs = (unsigned)(intervalo * 1000.0);
  }
  free(resp);

  if (!nvDeviceCode[0] || !nvCodigo[0]) {
    snprintf(nvErro, sizeof nvErro,
             st ? "Não foi possível gerar o código Nuvio (HTTP %d)."
                : "Não foi possível conectar à Conta Nuvio. Verifique sua internet.", st);
    nvEstado = NV_NUVIO_ERRO;
  } else {
    if (!nvUrl[0]) snprintf(nvUrl, sizeof nvUrl, "https://nuvio.tv/link");
    nvEstado = NV_NUVIO_AGUARDANDO;
  }
  nvPassoPronto = 1;
  return NULL;
}

static void *fioNuvioPoll(void *u) {
  Jsw w;
  char *resp = NULL;
  char status[48];
  int st = 0;
  (void)u;

  if (!nvDeviceCode[0] || !nvNonce[0] || !nvAnonTok[0]) {
    snprintf(nvErro, sizeof nvErro, "Sessão de pareamento inválida. Tente novamente.");
    nvEstado = NV_NUVIO_ERRO;
    nvPassoPronto = 1;
    return NULL;
  }

  jsw_iniciar(&w);
  jsw_obj_ini(&w);
  jsw_cs(&w, "p_code", nvDeviceCode);
  jsw_cs(&w, "p_device_nonce", nvNonce);
  jsw_obj_fim(&w);
  resp = nuvem_post("/rest/v1/rpc/poll_tv_login_session", jsw_texto_final(&w), nvAnonTok, &st);
  jsw_livre(&w);

  status[0] = 0;
  if (resp && st >= 200 && st < 300) {
    js_texto(resp, resp + strlen(resp), "status", status, sizeof status);
  }
  free(resp);

  if (!strcmp(status, "approved")) {
    char a[TOKMAX], r[TOKMAX];
    nvEstado = NV_NUVIO_TROCANDO;
    jsw_iniciar(&w);
    jsw_obj_ini(&w);
    jsw_cs(&w, "code", nvDeviceCode);
    jsw_cs(&w, "device_nonce", nvNonce);
    jsw_obj_fim(&w);
    resp = nuvem_post("/functions/v1/tv-logins-exchange", jsw_texto_final(&w), nvAnonTok, &st);
    jsw_livre(&w);
    if (resp && st >= 200 && st < 300 && extrairTokens(resp, a, r)) {
      pthread_mutex_lock(&tokTrava);
      snprintf(nvAcesso, sizeof nvAcesso, "%s", a);
      snprintf(nvRenovar, sizeof nvRenovar, "%s", r);
      nvLerJwtL(nvAcesso);
      nvAtiva = 1;
      gravarNuvioL();
      pthread_mutex_unlock(&tokTrava);
      apagar(a, sizeof a);
      apagar(r, sizeof r);
      apagar(nvAnonTok, sizeof nvAnonTok);
      nvCodigo[0] = nvUrl[0] = nvDeviceCode[0] = nvNonce[0] = nvErro[0] = 0;
      nvEstado = NV_NUVIO_LIGADO;
      nvConectouAgora = 1;
      printf("[sessao] Conta Nuvio (Rastreamento) conectada com sucesso\n");
    } else {
      snprintf(nvErro, sizeof nvErro, "Não foi possível concluir a conexão com a Conta Nuvio (HTTP %d).", st);
      nvEstado = NV_NUVIO_ERRO;
    }
    free(resp);
  } else if (!strcmp(status, "expired") || !strcmp(status, "cancelled") || st == 410) {
    snprintf(nvErro, sizeof nvErro, "O código expirou. Pressione OK para gerar um novo.");
    nvEstado = NV_NUVIO_ERRO;
    nvCodigo[0] = nvDeviceCode[0] = 0;
  }

  nvPassoPronto = 1;
  return NULL;
}

int sessao_nuvio_disponivel(void) {
  return nuvem_supabase_pronta();
}

int sessao_nuvio_ativa(void) {
  int r;
  pthread_mutex_lock(&tokTrava);
  r = nvAtiva && nvAcesso[0] != 0;
  pthread_mutex_unlock(&tokTrava);
  return r;
}

int sessao_nuvio_usuario_copiar(char *dst, size_t n) {
  int ok = 0;
  if (!dst || !n) return 0;
  dst[0] = 0;
  pthread_mutex_lock(&tokTrava);
  if (nvAtiva && nvSub[0]) {
    snprintf(dst, n, "%s", nvSub);
    ok = 1;
  }
  pthread_mutex_unlock(&tokTrava);
  return ok;
}

NvNuvioEstado sessao_nuvio_estado(void) { return nvEstado; }
const char   *sessao_nuvio_codigo(void) { return nvCodigo; }
const char   *sessao_nuvio_url(void)    { return nvUrl; }
const char   *sessao_nuvio_erro(void)   { return nvErro; }

void sessao_nuvio_comecar(void) {
  if (!nuvem_supabase_pronta()) {
    snprintf(nvErro, sizeof nvErro, "API da Conta Nuvio não configurada neste pacote.");
    nvEstado = NV_NUVIO_ERRO;
    return;
  }
  if (nvEstado == NV_NUVIO_PEDINDO || nvEstado == NV_NUVIO_AGUARDANDO || nvEstado == NV_NUVIO_TROCANDO)
    return;
  nvErro[0] = nvCodigo[0] = nvUrl[0] = nvDeviceCode[0] = 0;
  nvEstado = NV_NUVIO_PEDINDO;
  nvComecouMs = 0;
  nvProximoPoll = 0;
  nvPollMs = POLL_MS;
  nvSoltar(fioNuvioPedir);
}

void sessao_nuvio_cancelar(void) {
  if (nvEstado == NV_NUVIO_PEDINDO || nvEstado == NV_NUVIO_AGUARDANDO ||
      nvEstado == NV_NUVIO_TROCANDO || nvEstado == NV_NUVIO_ERRO) {
    nvCodigo[0] = nvUrl[0] = nvDeviceCode[0] = nvErro[0] = 0;
    apagar(nvAnonTok, sizeof nvAnonTok);
    nvEstado = sessao_nuvio_ativa() ? NV_NUVIO_LIGADO : NV_NUVIO_PARADO;
  }
}

void sessao_nuvio_desconectar(void) {
  pthread_mutex_lock(&tokTrava);
  limparNuvioL();
  dados_apagar(ARQ_NUVIO_SYNC);
  dados_sincronizar_logo();
  pthread_mutex_unlock(&tokTrava);
  nvCodigo[0] = nvUrl[0] = nvDeviceCode[0] = nvNonce[0] = nvErro[0] = 0;
  apagar(nvAnonTok, sizeof nvAnonTok);
  nvEstado = NV_NUVIO_PARADO;
  printf("[sessao] Conta Nuvio (Rastreamento) desconectada; conta BestCine preservada\n");
}

int sessao_nuvio_passo(unsigned agoraMs) {
  int disparou = 0;
  if (nvFioVivo && nvPassoPronto) { nvFioVivo = 0; nvPassoPronto = 0; }
  if (nvConectouAgora) {
    nvConectouAgora = 0;
    disparou = 1;
  }
  if (nvFioVivo) return disparou;
  if (nvEstado == NV_NUVIO_AGUARDANDO) {
    if (!nvComecouMs) nvComecouMs = agoraMs ? agoraMs : 1u;
    if (agoraMs - nvComecouMs > LOGIN_LIMITE_MS) {
      snprintf(nvErro, sizeof nvErro, "O código expirou. Pressione OK para gerar um novo.");
      nvEstado = NV_NUVIO_ERRO;
      nvCodigo[0] = 0;
      return disparou;
    }
    if (agoraMs >= nvProximoPoll) {
      nvProximoPoll = agoraMs + nvPollMs;
      nvSoltar(fioNuvioPoll);
    }
  }
  return disparou;
}

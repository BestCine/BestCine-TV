// A conta: tokens em disco, login de TV por codigo, renovacao e saida.
//
// Este e o modulo que troca os arquivos de segredo do dono (art/trakt.txt,
// art/addons.txt) por uma sessao de verdade. Enquanto ele nao existir, o .ipk
// nao pode ser distribuido: ele entrega o token Trakt e as chaves de debrid de
// quem o montou.
//
// FLUXO, lido de js/core/auth/qrLoginService.js. Nao e o login por e-mail e
// senha do web, e nao por preferencia: o teclado do busca.c so tem "a-z0-9",
// sem maiuscula, sem "@" e sem ponto. Um e-mail nao e digitavel neste app hoje.
//   1. sessao ANONIMA (POST /auth/v1/signup; se recusar, /auth/v1/token?
//      grant_type=anonymous). Sem ela o servidor responde 401 as duas RPC
//      seguintes.
//   2. start_tv_login_session -> devolve um CODIGO.
//   3. a pessoa abre a URL no celular e digita o codigo.
//   4. poll_tv_login_session ate autorizar.
//   5. /functions/v1/tv-logins-exchange -> access_token + refresh_token.
//
// O passo 1 e o que mais surpreende: parece que o login comeca do zero, mas a
// TV ja precisa estar autenticada como ALGUEM para pedir um codigo.
#ifndef NV_SESSAO_H
#define NV_SESSAO_H

#include <stddef.h>

typedef enum {
  SES_DESLOGADO = 0,
  SES_PEDINDO,      // buscando codigo
  SES_AGUARDANDO,   // codigo na tela, esperando a pessoa autorizar
  SES_TROCANDO,     // autorizado, trocando pelo token
  SES_LOGADO,
  SES_ERRO,
  SES_EMAIL         // login por e-mail e senha em andamento (#216)
} SesEstado;

// Carrega a sessao gravada, se houver. Chamar depois de dados_iniciar e
// nuvem_configurar.
void sessao_iniciar(void);

SesEstado   sessao_estado(void);
int         sessao_logada(void);          // 1 so com sessao de USUARIO
const char *sessao_codigo(void);          // codigo a exibir; "" fora do fluxo
const char *sessao_url_login(void);       // URL a exibir
const char *sessao_erro(void);            // ultima falha, para a tela mostrar
const char *sessao_usuario(void);         // `sub` do JWT ou `bc_<id>`; "" quando deslogado

// Conta BestCine (login por QR Code em /api/tv/code + /api/tv/poll)
int         sessao_bc_ativa(void);
const char *sessao_bc_token(void);
int         sessao_bc_token_copiar(char *dst, size_t n);
const char *sessao_bc_nome(void);
const char *sessao_bc_avatar(void);
const char *sessao_bc_email(void);
const char *sessao_bc_plano(void);
const char *sessao_bc_vencimento(void);
int         sessao_bc_manifest_url(char *dst, size_t n);
// Atualiza plano/nome/status no servidor e desloga automaticamente se banido ou token invalido.
// Devolve 1 = ativo, 0 = erro de rede (mantem sessao), -1 = banido/invalido (deslogou).
int         sessao_bc_atualizar_status(void);
// Vigia em segundo plano a conta BestCine (~60s): derruba se banido/revogado
// e atualiza plano/nome em tempo real sem travar a interface ou o player.
void        sessao_bc_vigiar(unsigned agoraMs);

// Conta Nuvio opcional (Ajustes -> Rastreamento): sincroniza Continuar assistindo,
// Assistidos, Biblioteca e recebe addons externos somente de catalogo (leitura apenas).
typedef enum {
  NV_NUVIO_PARADO = 0,
  NV_NUVIO_PEDINDO,
  NV_NUVIO_AGUARDANDO,
  NV_NUVIO_TROCANDO,
  NV_NUVIO_LIGADO,
  NV_NUVIO_ERRO
} NvNuvioEstado;

int           sessao_nuvio_disponivel(void);
int           sessao_nuvio_ativa(void);
int           sessao_nuvio_usuario_copiar(char *dst, size_t n);
NvNuvioEstado sessao_nuvio_estado(void);
const char   *sessao_nuvio_codigo(void);
const char   *sessao_nuvio_url(void);
const char   *sessao_nuvio_erro(void);
void          sessao_nuvio_comecar(void);
void          sessao_nuvio_cancelar(void);
void          sessao_nuvio_desconectar(void);
// Retorna 1 no quadro em que a Conta Nuvio acabou de conectar (para disparar sync_iniciar).
int           sessao_nuvio_passo(unsigned agoraMs);

// TOKEN DE ACESSO CRU, para quem precisa se autenticar em um servidor que NAO
// e o Supabase do Nuvio. Hoje so o servico de recomendacoes (recomenda.c), que
// manda `Authorization: Bearer <isto>` e pergunta ao proprio Supabase de quem
// e — e por isso ele precisa do token e nao do `sub`.
//
// Devolve "" quando nao ha sessao de USUARIO: uma sessao anonima (ver o passo 1
// do fluxo acima) tem token e nao tem dono, e mandar aquele token a outro
// servidor criaria uma "pessoa" nova a cada arranque. Quem chama nunca deve
// gravar o valor em disco nem em log.
//
// COPIA, nao ponteiro (#203): o token e reescrito pela renovacao em outro fio
// (sync, contapend, visto...), e quem lia o buffer interno enquanto ele era
// trocado podia mandar um JWT pela metade. Copia o token para dst (n bytes,
// 3000 bastam) sob a trava da sessao; devolve 1 quando ha token de USUARIO,
// 0 (e dst = "") quando nao ha. O antigo sessao_token() saiu de proposito:
// nao ha como devolver ponteiro para um buffer que outro fio reescreve.
int sessao_token_copiar(char *dst, size_t n);
// Local immutable identity for queued actions. Never refreshes or performs HTTP.
int sessao_identidade_local_copiar(char *usuario, size_t nUsuario, char *jwt, size_t nJwt);
// Token vencido (ou a 60 s de vencer) NAO sai: a copia renova antes, uma vez,
// pela mesma renovacao unica do 401. Renovacao falha (servidor fora, sem
// refresh token, recusa) = 0 e dst = "": nada vai ao Worker.
// Worker recusou com 401 o token `tok` que mandamos: renova UMA vez, se ainda
// for o token da sessao. Quem ja trocou o token nao renova de novo.
void sessao_token_recusado(const char *tok);

// Comeca o fluxo de login num fio proprio (as chamadas bloqueiam). Idempotente
// enquanto um fluxo estiver em andamento.
void sessao_login_comecar(void);

// Faz um passo do fluxo. Chamar uma vez por quadro; nao bloqueia. E aqui que o
// poll e reagendado — nao existe temporizador escondido dentro do modulo.
void sessao_passo(unsigned agoraMs);

void sessao_cancelar(void);

// LOGIN POR E-MAIL E SENHA (#216), o mesmo do app web (authManager.js
// signInWithEmail): POST /auth/v1/token?grant_type=password com a chave
// anonima. A sessao sai gravada IGUAL a do QR (sessao.txt). Interrompe o
// fluxo do QR. Nao bloqueia: o resultado aparece em sessao_estado() (LOGADO)
// ou em sessao_erro_email() quando volta a DESLOGADO. Email, senha e token
// NUNCA vao para o log; as copias internas sao apagadas logo depois do pedido.
void sessao_login_email(const char *email, const char *senha);
// Ultima falha do login por e-mail, ja traduzida; "" sem falha.
const char *sessao_erro_email(void);

// Puro, para tests/sessao_email.c: a frase da tela para uma resposta de erro
// do /auth/v1/token (status + corpo). Escreve em dst.
void sessao_email_erro_de(int status, const char *corpo, char *dst, unsigned tam);

// Apaga tokens do disco e da memoria. Depois disto o app volta a nao ter conta
// nenhuma — e e isso que o usuario espera de "sair".
void sessao_sair(void);

// RPC AUTENTICADA como o usuario. Devolve o corpo (free pelo chamador) ou NULL.
// Em 401 renova o token e repete UMA vez; se a renovacao for RECUSADA (4xx), a
// sessao cai para SES_DESLOGADO em vez de ficar num limbo em que o app parece logado e
// nada sincroniza. BLOQUEIA — chamar de um fio de sync, nunca do laco de
// desenho. Seguro de varios fios ao mesmo tempo (#203): a renovacao e unica —
// quem leva 401 com um token que outro fio ja trocou so repete com o novo, e
// quem chega durante uma renovacao espera o resultado dela.
char *sessao_rpc(const char *funcao, const char *corpoJson, int *status);

// Mesma coisa para /functions/v1/<nome>.
char *sessao_funcao(const char *nome, const char *corpoJson, int *status);

// LEITURA de tabela como o usuario. Existe porque nem toda superficie tem RPC:
// a lista de addons so sai da tabela `addons`, e ler com a chave anonima
// devolve 401 "permission denied for table addons" — o RLS precisa do token de
// quem esta pedindo para saber quais linhas sao dele.
char *sessao_tabela(const char *tabela, const char *consulta, int *status);

#endif

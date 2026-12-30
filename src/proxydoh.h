// Proxy HTTP local (127.0.0.1) com DNS Anti-Bloqueio (DoH) para players nativos
// de Smart TV (Samsung Tizen TPK e LG webOS), onde o player do sistema nao
// aceita DNS customizado nem cabecalho Host por IP literal.
//
// Ativo apenas quando rede_dns_modo() != REDE_DNS_SISTEMA (Cloudflare/Google DoH)
// e a fonte e um stream progressivo externo (http/https fora de LAN/loopback e
// fora de playlists HLS/DASH). Repassa bytes direto da libcurl (rede_fluxo64)
// com suporte completo a HEAD, Range/seek e redirecionamentos 301/302/307/308.
#ifndef NV_PROXYDOH_H
#define NV_PROXYDOH_H
#include <stddef.h>

// 1 nesta plataforma (Tizen TPK, webOS, Linux/macOS); 0 no Android e Emscripten.
int  proxydoh_disponivel(void);
// 1 quando `url` pertence a este proxy local.
int  proxydoh_e_url(const char *url);
// Abre sessao para `fonte` e grava a URL local `http://127.0.0.1:<p>/doh/<tok>/video.<ext>`
// em `saida`. Devolve 1 se roteado pelo proxy DoH, 0 para tocar a fonte direto.
int  proxydoh_url(const char *fonte, const char *cabecalhos, char *saida, size_t n);
// Encerra e cancela a sessao em curso (troca de titulo / saida do player).
void proxydoh_parar(void);

#endif

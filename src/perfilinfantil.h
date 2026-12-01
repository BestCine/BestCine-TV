// Marca "Perfil infantil" e Controle Parental por faixa etaria, por perfil, nesta TV.
//
// A conta Nuvio nao tem coluna de perfil infantil (sync_pull_profiles nao a
// traz), entao a marca e a idade maxima sao LOCAIS: arquivos na pasta de dados
// por profile_index. Sai junto com a conta (perfis_esquecer -> sync.c chama
// perfil_infantil_esquecer).
#ifndef NV_PERFILINFANTIL_H
#define NV_PERFILINFANTIL_H

#include <stddef.h>

// 1 se o perfil `idx` (profile_index) esta marcado como infantil (Controle Parental ativo). Padrao 0.
int  perfil_infantil(int idx);
// Atalho: o perfil ativo (perfis_ativo()).
int  perfil_infantil_ativo(void);
// Marca/desmarca e grava. Devolve 1 se gravou (ou ja estava assim).
int  perfil_infantil_definir(int idx, int ligado);
// Apaga todas as marcas e limites de idade (sair da conta).
void perfil_infantil_esquecer(void);

// 2.1: o menu Ajustes pode ser TRAVADO num perfil infantil (so abre com o PIN de
// administrador). So vale quando o perfil tambem e infantil. Arquivo proprio
// (perfil-ajustes-travados.txt), mesma regra de sair da conta.
int  perfil_ajustes_travados(int idx);
int  perfil_ajustes_travar(int idx, int travado);

// BestCine TV: Controle Parental por idade (alinhado com o BestCine Desktop/Mobile).
// Valores validos: 0 (Livre/L), 10, 12, 14, 16, 18 (sem restricao / desligado).
int         perfil_idade_max(int idx);
int         perfil_idade_max_ativo(void);
int         perfil_idade_definir(int idx, int idadeMax);
const char *perfil_idade_rotulo(int idadeMax);

// Converte selo de classificacao indicativa (BR, US, UK, EU) em idade minima (0..18).
// Devolve -1 quando vazio ou nao reconhecido.
int  perfil_classif_para_idade(const char *classif);

// Verifica se um titulo pode aparecer/tocar no perfil ativo.
// Em perfis sem restricao (idadeMax >= 18), retorna 1 imediatamente (custo zero).
int  perfil_conteudo_permitido(const char *classif, const char *generos,
                               const char *titulo, int rigorosoSemClassif);

// TV ao Vivo no Controle Parental: permite apenas canais infantis.
int  perfil_canal_infantil(const char *grupo, const char *nome);

// Anexa parametros oficiais de filtro etario para consultas TMDB Discover
// (`&certification_country=BR&certification.lte=...&without_genres=...`).
// Em perfis sem restricao escreve string vazia (custo zero).
void perfil_tmdb_filtro_url(int ehSerie, int jaTemGeneros, char *dst, size_t cap);

#endif

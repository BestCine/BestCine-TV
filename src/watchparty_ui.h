#ifndef NUVIO_WATCHPARTY_UI_H
#define NUVIO_WATCHPARTY_UI_H

#include <SDL2/SDL.h>
#include "watchparty.h"

/* --- A. Tela completa da aba "Party" (TELA_WATCHPARTY) --- */
void wpui_tela_abrir(void);
void wpui_tela_evento(const SDL_Event *e);
void wpui_tela_atualizar(float dt, Uint32 agora);
void wpui_tela_desenhar(Uint32 agora);
int  wpui_tela_quer_sair(void);
int  wpui_tela_saiu_esquerda(void);
int  wpui_tela_teclado_ativo(void);
int  wpui_tela_pediu_voltar_sala(void);

/* --- B. Gaveta lateral direita dentro do Player (VOD e TV ao vivo) --- */
void wpui_painel_abrir(const WpMedia *midiaAtual, double posAtualSec, int pausadoAtual);
void wpui_painel_fechar(void);
int  wpui_painel_aberto(void);
int  wpui_painel_visivel(void);
float wpui_painel_largura_ocupada(void);
void wpui_painel_atualizar_contexto(const WpMedia *midiaAtual, double posAtualSec, int pausadoAtual);
void wpui_painel_evento(const SDL_Event *e);
void wpui_painel_atualizar(float dt, Uint32 agora);
void wpui_painel_desenhar(Uint32 agora);

/* --- C. Overlay leve sobre o Player (pill de participantes/chat + toast) --- */
void wpui_mostrar_aviso(const char *msg, Uint32 agora);
void wpui_desenhar_sobre_player(Uint32 agora);

#endif /* NUVIO_WATCHPARTY_UI_H */

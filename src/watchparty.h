#ifndef NUVIO_WATCHPARTY_H
#define NUVIO_WATCHPARTY_H

#include <stddef.h>

#define WP_MAX_MEMBROS   25
#define WP_MAX_CHAT      80
#define WP_MAX_PUBLICAS  64
#define WP_COD_TAM       6

typedef struct {
  char type[16];           /* "movie", "series", "tv" */
  char metaId[96];         /* imdb/tmdb id ou bestcine_tv_... */
  char metaType[16];
  char videoId[128];
  int  season;
  int  episode;
  char title[160];
  char episodeTitle[160];
  char poster[512];
  char background[512];
  char logo[512];
  char tvGroup[128];
  char sourceName[160];
  char sourceFilename[256];
  char sourceBingeGroup[128];
  char sourceInfoHash[64];
  int  sourceFileIdx;      /* -1 se nao informado */
  int  isLiveTv;
} WpMedia;

typedef struct {
  long long seq;
  char      memberId[64];
  int       paused;
  long long positionMs;
  float     rate;
  long long atMs;
  char      mediaKey[192];
  int       waiting;
  int       valid;
} WpPlayback;

typedef struct {
  char id[64];
  char displayName[64];
  char avatarUrl[256];
  char avatarColor[16];
  char status[24];         /* "ready", "buffering", "loading", "browsing" */
} WpMember;

typedef struct {
  long long id;
  char      memberId[64];
  char      name[64];
  char      avatarColor[16];
  char      body[416];
  long long sentAtMs;
  int       mine;
  int       system;
} WpChatMsg;

typedef struct {
  char      id[64];
  char      code[16];
  char      hostName[64];
  char      hostAvatarUrl[256];
  char      hostAvatarColor[16];
  WpMedia   media;
  int       memberCount;
  int       maxMembers;
  int       isFull;
  int       canJoin;
  char      requiredQuality[24];
  char      restrictedGroup[128];
  long long createdAtMs;
} WpPublicRoom;

typedef struct {
  int        ativo;
  int        habilitado;
  int        podeCriar;
  int        ocupado;
  int        conectado;
  char       id[64];
  char       code[16];
  char       memberId[64];
  char       hostMemberId[64];
  int        ehHost;
  int        hostOnly;
  int        isPublic;
  int        maxMembers;
  int        nMembros;
  WpMember   membros[WP_MAX_MEMBROS];
  WpMedia    media;
  WpPlayback playback;
  int        nChat;
  WpChatMsg  chat[WP_MAX_CHAT];
  int        naoLidas;
  char       erro[192];
} WpEstado;

/* Ciclo de vida */
void wp_iniciar(void);
void wp_encerrar(void);
void wp_atualizar(unsigned agoraMs);

/* Estado e consultas (thread-safe snapshot) */
void wp_obter_estado(WpEstado *out);
int  wp_em_sala(void);
int  wp_eh_host(void);
int  wp_controle_travado(const char *mediaKeyAtual);
int  wp_habilitado(void);
int  wp_pode_criar(void);
int  wp_ocupado(void);
int  wp_nao_lidas(void);
void wp_marcar_chat_lido(int aberto);

/* Salas publicas (aba Party) */
void wp_carregar_publicas(void);
void wp_carregar_publicas_silencioso(void);
int  wp_publicas_carregando(void);
int  wp_publicas_ja_carregou(void);
int  wp_obter_publicas(WpPublicRoom *dst, int max);

/* Acoes da sala (assincronas via worker thread; nao travam a UI) */
void wp_atualizar_status(void);
void wp_criar(const WpMedia *media, long long posMs, int paused, int isPublic);
void wp_entrar(const char *codigo);
void wp_sair(void);
void wp_encerrar_sala(void);
void wp_definir_host_only(int hostOnly);
void wp_definir_publica(int isPublic);
void wp_remover_membro(const char *memberId);
void wp_enviar_chat(const char *texto);

/* Sincronia de midia e reproducao */
void wp_publicar_playback(int paused, long long posMs, float rate);
void wp_publicar_midia(const WpMedia *media, long long posMs);
void wp_sincronizar_agora(int pausedAtual, long long posMsAtual, float rateAtual);
void wp_reportar_status_local(const char *status, const char *mediaKey);
void wp_verificar_deriva(const char *mediaKeyAtual, int isLiveTv, int tocandoAtual,
                         double posAtualSec, double duracaoSec, unsigned agoraMs);

/* Fila de comandos consumidos por app.c e player.c */
int  wp_retirar_comando_midia(WpMedia *out);
int  wp_retirar_comando_playback(int *outPaused, double *outPosSec, int *outSeek);
int  wp_retirar_aviso(char *dst, size_t tam);

/* Utilitarios puros (testaveis unitariamente) */
void wp_media_key(const WpMedia *m, char *dst, size_t tam);
int  wp_media_eh_tv(const WpMedia *m);
void wp_normalizar_codigo(const char *src, char *dst, size_t tam);
void wp_formatar_codigo(const char *code, char *dst, size_t tam);
void wp_sanitizar_nome_publico(const char *raw, const char *fallback, char *dst, size_t tam);
long long wp_calcular_posicao_esperada_ms(const WpPlayback *pb, long long agoraSrvMs, long long duracaoMs);
void wp_traduzir_erro(const char *code, char *dst, size_t tam);
int  wp_escolher_indice_fonte(const WpMedia *alvo);

/* Helpers de parse expostos para testes unitarios */
int  wp_parse_snapshot_json(const char *json, WpEstado *st, char *errOut, size_t errTam);
int  wp_parse_publicas_json(const char *json, WpPublicRoom *dst, int max);

#endif /* NUVIO_WATCHPARTY_H */

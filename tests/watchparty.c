/* Testes unitarios do motor BestCine Watch Party (watchparty.c).
 *
 * Compilavel de forma isolada em Linux/macOS/CI via tests/watchparty.sh sem
 * precisar de SDL, rede ou servidor real. */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "watchparty.h"
#include "streams.h"
#include "rede.h"
#include "sessao.h"
#include "nuvem.h"
#include "discordws.h"

/* Stubs minimos para linkar watchparty.c de forma autonoma sem rede/sessao. */
char *rede_baixar_st(const char *url, int segundos, const char *const *cabecalhos,
                     int *status) {
  (void)url; (void)segundos; (void)cabecalhos;
  if (status) *status = 0;
  return NULL;
}
char *rede_postar_st(const char *url, int segundos, const char *const *cabecalhos,
                     const char *corpo, int *status) {
  (void)url; (void)segundos; (void)cabecalhos; (void)corpo;
  if (status) *status = 0;
  return NULL;
}
int sessao_bc_ativa(void) { return 0; }
int sessao_bc_token_copiar(char *dst, size_t n) {
  if (dst && n) dst[0] = 0;
  return 0;
}
const char *sessao_bc_nome(void) { return "Teste"; }
const char *sessao_bc_avatar(void) { return ""; }
const char *nuvem_bestcine_url(void) { return "https://api.example.test"; }
int  stream_n(void) { return 0; }
const Stream *stream_item(int i) { (void)i; return NULL; }

DiscordWs *dws_abrir(const char *url) { (void)url; return NULL; }
int dws_estado(DiscordWs *w) { (void)w; return DWS_CAIU; }
int dws_enviar(DiscordWs *w, const char *texto) { (void)w; (void)texto; return -1; }
char *dws_receber(DiscordWs *w) { (void)w; return NULL; }
int dws_codigo_fechamento(DiscordWs *w) { (void)w; return 0; }
void dws_fechar(DiscordWs *w) { (void)w; }

static void testar_codigos(void) {
  char out[32];
  wp_normalizar_codigo("  ab-1 2c3!  ", out, sizeof(out));
  assert(strcmp(out, "AB12C3") == 0);

  wp_formatar_codigo("AB12C3", out, sizeof(out));
  assert(strcmp(out, "AB1 2C3") == 0);

  wp_formatar_codigo("XYZ", out, sizeof(out));
  assert(strcmp(out, "XYZ") == 0);
}

static void testar_privacidade_nome(void) {
  char out[64];
  wp_sanitizar_nome_publico("usuario.teste@example.com", "BestCine", out, sizeof(out));
  assert(strchr(out, '@') == NULL);
  assert(strcmp(out, "usuario.teste") == 0);

  wp_sanitizar_nome_publico("  Jeff Silva  ", "BestCine", out, sizeof(out));
  assert(strcmp(out, "Jeff Silva") == 0);

  wp_sanitizar_nome_publico("   ", "BestCine", out, sizeof(out));
  assert(strcmp(out, "BestCine") == 0);
}

static void testar_posicao_esperada(void) {
  WpPlayback pb;
  memset(&pb, 0, sizeof(pb));
  pb.valid = 1;
  pb.paused = 0;
  pb.positionMs = 10000;
  pb.rate = 1.0f;
  pb.atMs = 100000;

  /* 5 segundos depois com rate 1.0 -> 15000 ms */
  assert(wp_calcular_posicao_esperada_ms(&pb, 105000, 120000) == 15000);
  /* Clampa na duracao */
  assert(wp_calcular_posicao_esperada_ms(&pb, 500000, 120000) == 120000);
  /* Pausado nao avanca */
  pb.paused = 1;
  assert(wp_calcular_posicao_esperada_ms(&pb, 150000, 120000) == 10000);
}

static void testar_erros_ptbr(void) {
  char out[192];
  wp_traduzir_erro("apoiador_required", out, sizeof(out));
  assert(strstr(out, "Apoiador") != NULL);

  wp_traduzir_erro("apoiador_quality_required", out, sizeof(out));
  assert(strstr(out, "4K") != NULL);

  wp_traduzir_erro("party_full", out, sizeof(out));
  assert(strstr(out, "cheia") != NULL);

  wp_traduzir_erro("already_hosting", out, sizeof(out));
  assert(strstr(out, "ativa") != NULL);

  wp_traduzir_erro("already_in_party", out, sizeof(out));
  assert(strstr(out, "conectada") != NULL);
}

static void testar_parse_snapshot_e_publicas(void) {
  const char *snapJson =
    "{"
    "\"ok\":true,"
    "\"member_id\":\"m_host\","
    "\"party\":{"
      "\"id\":\"wp_123\","
      "\"code\":\"9JCSPU\","
      "\"host_member_id\":\"m_host\","
      "\"host_only\":true,"
      "\"is_public\":true,"
      "\"max_members\":10,"
      "\"media\":{"
        "\"type\":\"tv\","
        "\"meta_id\":\"bestcine_tv_espn\","
        "\"title\":\"ESPN\","
        "\"tv_group\":\"Esportes\","
        "\"is_live_tv\":true"
      "}"
    "},"
    "\"members\":["
      "{\"id\":\"m_host\",\"display_name\":\"jeff@example.com\",\"avatar_color\":\"#3B82F6\",\"status\":\"ready\"},"
      "{\"id\":\"m_guest\",\"display_name\":\"Ana\",\"avatar_color\":\"#22C55E\",\"status\":\"ready\"}"
    "]"
    "}";

  WpEstado st;
  char err[128] = "";
  memset(&st, 0, sizeof(st));
  assert(wp_parse_snapshot_json(snapJson, &st, err, sizeof(err)) == 1);
  assert(st.ativo == 1);
  assert(strcmp(st.code, "9JCSPU") == 0);
  assert(st.ehHost == 1);
  assert(st.hostOnly == 1);
  assert(st.isPublic == 1);
  assert(wp_media_eh_tv(&st.media) == 1);
  assert(strcmp(st.media.title, "ESPN") == 0);
  assert(st.nMembros == 2);
  /* E-mail nunca pode vazar como displayName */
  assert(strchr(st.membros[0].displayName, '@') == NULL);
  assert(strcmp(st.membros[0].displayName, "jeff") == 0);

  const char *pubJson =
    "{"
    "\"ok\":true,"
    "\"parties\":["
      "{"
        "\"id\":\"wp_1\","
        "\"code\":\"ABC123\","
        "\"host_name\":\"privado@example.com\","
        "\"member_count\":3,"
        "\"max_members\":10,"
        "\"is_full\":false,"
        "\"can_join\":true,"
        "\"media\":{\"type\":\"movie\",\"meta_id\":\"tt1234567\",\"title\":\"Filme Teste\"}"
      "},"
      "{"
        "\"id\":\"wp_2\","
        "\"code\":\"TV9999\","
        "\"host_name\":\"Carlos\","
        "\"member_count\":10,"
        "\"max_members\":10,"
        "\"is_full\":true,"
        "\"can_join\":false,"
        "\"media\":{\"type\":\"tv\",\"meta_id\":\"bestcine_tv_1\",\"title\":\"Sportv\",\"is_live_tv\":true}"
      "}"
    "]"
    "}";

  WpPublicRoom rooms[8];
  int n = wp_parse_publicas_json(pubJson, rooms, 8);
  assert(n == 2);
  assert(strcmp(rooms[0].code, "ABC123") == 0);
  assert(strchr(rooms[0].hostName, '@') == NULL);
  assert(strcmp(rooms[0].hostName, "privado") == 0);
  assert(rooms[0].canJoin == 1);
  assert(wp_media_eh_tv(&rooms[0].media) == 0);
  assert(rooms[1].isFull == 1);
  assert(rooms[1].canJoin == 0);
  assert(wp_media_eh_tv(&rooms[1].media) == 1);
}

int main(void) {
  testar_codigos();
  testar_privacidade_nome();
  testar_posicao_esperada();
  testar_erros_ptbr();
  testar_parse_snapshot_e_publicas();
  printf("watchparty: OK\n");
  return 0;
}

// Regression test for BestCine-TV server Date clock calibration (src/bc_relogio.h).
#define _CRT_SECURE_NO_WARNINGS
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "bc_relogio.h"

int main(void) {
  const char *trustedUrl = "https://api.example.test/bc_tok123/bestcine-tv/catalog.json";
  const char *padraoUrl = "https://api.example.test";
  const char *dateHdr = "Thu, 03 Dec 2026 03:27:29 GMT";
  long long srvSec = 0;

  bc_relogio_zerar_teste();
  assert(bc_relogio_parse_http_date(dateHdr, strlen(dateHdr), &srvSec) == 1);
  // 2026-12-03T03:27:29Z: assert consistent delta math around exact timestamp
  assert(srvSec > 1700000000LL);

  // Register trusted host from HTTPS URL only.
  bc_relogio_registrar_url_bestcine(trustedUrl, padraoUrl);

  // Untrusted host or plain http:// must never update offset.
  assert(bc_relogio_observar_date("http://api.example.test/bc_tok123/bestcine-tv/catalog.json",
                                   padraoUrl, dateHdr, strlen(dateHdr), srvSec - 3600LL) == 0);
  assert(bc_relogio_observar_date("https://evil.example.com/bc_tok123/bestcine-tv/catalog.json",
                                   padraoUrl, dateHdr, strlen(dateHdr), srvSec - 3600LL) == 0);
  assert(bc_relogio_offset_s() == 0LL);

  // 1-hour behind local clock on trusted HTTPS BestCine origin updates offset to +3600s.
  assert(bc_relogio_observar_date(trustedUrl, padraoUrl, dateHdr, strlen(dateHdr), srvSec - 3600LL) == 1);
  assert(bc_relogio_offset_s() == 3600LL);

  // Small drift within 30s tolerance clears offset back to 0.
  assert(bc_relogio_observar_date(trustedUrl, padraoUrl, dateHdr, strlen(dateHdr), srvSec - 5LL) == 1);
  assert(bc_relogio_offset_s() == 0LL);

  // Signed route detection checks /bc_ + /bestcine-tv/ or /bestcine-vod/.
  assert(bc_relogio_url_assinada(trustedUrl) == 1);
  assert(bc_relogio_url_assinada("https://api.example.test/bc_tok123/bestcine-vod/stream/tt1.json") == 1);
  assert(bc_relogio_url_assinada("https://api.example.test/bc_tok123/manifest.json") == 0);

  printf("rede_relogio: ok\n");
  return 0;
}

// Portable C preferences have their own versioned section (`c_settings_v1`),
// synced across all TVs on the same account/profile. Web keys keep their
// original types; unknown web features survive the textual merge.
// Only genuinely hardware/device-specific options stay in `c_devices_v1`.
static int ajustePortavel(int op) {
  if (OPCOES[op].tipo != OP_ESCOLHA && OPCOES[op].tipo != OP_NUMERO) return 0;
  if (ajLegendaPrincipal(op)) return 1;
  if (ajLegendaSecundaria(op) || ajFalhaBackend(op)) return 0;
  if (!CHAVE[op] || CHAVE[op][0] == '-') return 0;
  switch (op) {
    // Hardware, GPU, panel, RAM, decoder, local storage, peripherals & diagnostics:
    // stay bound to this specific TV (c_devices_v1), never overwrite another TV.
    case AJ_DV7:
    case AJ_AMPLIAR_UI: case AJ_AMPLIACAO_ALGO: case AJ_AMPLIACAO_NITIDEZ:
    case AJ_RESOLUCAO: case AJ_TEX_MB: case AJ_QUALIDADE_IMG:
    case AJ_GPU_EFEITOS: case AJ_ITENS_FILEIRA:
    case AJ_VIDRO: case AJ_VIDRO_CONTORNO: case AJ_VIDRO_OPAC: case AJ_VIDRO_FOSCO:
    case AJ_VIDRO_QUALIDADE: case AJ_RAIL_BLUR: case AJ_FUNDO: case AJ_SUAVIZAR_DEGRADES:
    case AJ_TAMANHO_UI: case AJ_TAMANHO_AJUSTES: case AJ_ESCALA_TEXTO:
    case AJ_INTERFACE_MODO: case AJ_ANIM:
    case AJ_IDIOMA: case AJ_FONTE_UI:
    case AJ_MIC_BUSCA: case AJ_TECLADO_ANDROID:
    case AJ_HDR_INTERFACE: case AJ_HDR_UI: case AJ_TUNNELING:
    case AJ_ESMAECER: case AJ_BRILHO_PLAYER:
    case AJ_PROPORCAO_PADRAO: case AJ_LOGO_TRAILER:
    case AJ_DV: case AJ_ATMOS: case AJ_AUDIO_OFFSET:
    case AJ_DTS_AC3: case AJ_DV_MKV: case AJ_TRAILER_FONTE: case AJ_TRAILER_ZOOM_TPK:
    case AJ_CACHE_SEEK: case AJ_BUFFER: case AJ_LEG_SYNC_AUDIO: case AJ_LEG_SYNC_AUTO:
    case AJ_RETOMADA_MORNA: case AJ_MANTER_PRAZO: case AJ_MANTER_VIDEO:
    case AJ_PLAYER_EXTERNO: case AJ_PLAYER_ANIME:
    case AJ_P2P_LIGADO: case AJ_P2P_LIMITE: case AJ_P2P_DESTINO:
    case AJ_JF_LIGADO: case AJ_BC_DNS:
    // Quantidade de fileiras e toggles dos catalogos BestCine ja sincronizam
    // com timestamp proprio via /api/app/sync/catalogos (Site <-> PC/Mobile <-> TV).
    case AJ_FIL_LIMITE: case AJ_FIL_ORDEM:
    case AJ_BC_LANCAMENTOS: case AJ_BC_MOMENTO: case AJ_BC_SAZONAL:
    case AJ_BC_TEMPO_ATIVO: case AJ_BC_TEMPO_RAPIDOS: case AJ_BC_TEMPO_MINI: case AJ_BC_TEMPO_EPICOS:
    case AJ_BC_STR_ATIVO: case AJ_BC_STR_TIPO:
    case AJ_BC_STR_NETFLIX: case AJ_BC_STR_PRIME: case AJ_BC_STR_DISNEY: case AJ_BC_STR_MAX:
    case AJ_BC_STR_GLOBOPLAY: case AJ_BC_STR_APPLETV: case AJ_BC_STR_PARAMOUNT: case AJ_BC_STR_CRUNCHYROLL:
    case AJ_LIVETV_RES: case AJ_LIVETV_FORMATO: case AJ_LIVETV_ESPERA:
    case AJ_LIVETV_DIAG: case AJ_LIVETV_MODO: case AJ_LIVETV_PROXY: case AJ_LIVETV_SUGERIR:
    case AJ_EPG_MEMORIA:
    case AJ_ENVIO_AUTO: case AJ_LOG_REDE: case AJ_MEDIDOR:
    case AJ_ESTAT_TAMANHO: case AJ_ESTAT_LADO: case AJ_AVANCADAS: case AJ_ENQUETES:
    case AJ_ICONE_APP: case AJ_LOGO_APP: case AJ_ABERTURA:
    case AJ_PROVEDORES_ESCOPO: case AJ_ADDONS_PRINCIPAL:
    case AJ_FONTE_MANUAL: case AJ_FONTE_AUTO: case AJ_FONTE_REPOR:
    case AJ_FONTE_TOCAR_CONFERINDO: case AJ_FONTE_AQUECER: case AJ_FONTE_CONFERIR_VARIAS:
    case AJ_FONTE_PREPARAR: case AJ_FONTE_PRECARREGAR: case AJ_FONTE_PRAZO:
    case AJ_FONTE_TEXTO: case AJ_FONTE_PRIORIDADE: case AJ_FONTE_HDR:
      return 0;
    default: return 1;
  }
}

#include "ajustes_device.inc"

#define AJ_SYNC_STORES 9
static void ajustesArquivoSync(int k, char *nome, size_t tam) {
  if (k == 0) snprintf(nome, tam, "fonteregra.txt");
  else if (k == 1) snprintf(nome, tam, "fileirasui-p%d.txt", perfis_ativo());
  else if (k == 2) ajustes_provedores_arquivo(nome, (unsigned)tam, "fontefalha");
  else if (k == 3) {
    if (perfis_ativo() <= 0) snprintf(nome, tam, "musicas.txt");
    else snprintf(nome, tam, "musicas-p%d.txt", perfis_ativo());
  }
  else if (k == 4) snprintf(nome, tam, "posteres.txt");
  else if (k == 5) snprintf(nome, tam, "selos-p%d.txt", perfis_ativo());
  else snprintf(nome, tam, "selos-p%d-%d.json", perfis_ativo(), k - 6);
}

// Detect local edits without hex encoding, JSON serialization or merging.
// Include file contents (not mtimes: several edits can happen in one tick).
static void ajustesHashBytes(unsigned long long *h, const void *data, size_t n) {
  const unsigned char *p = data;
  for (size_t i = 0; i < n; i++) { *h ^= p[i]; *h *= 1099511628211ULL; }
}
unsigned long long ajustes_sync_hash(void) {
  unsigned long long h = 1469598103934665603ULL;
  for (int i = 0; i < AJ_N; i++) if (ajustePortavel(i) || ajusteAparelho(i)) {
    int v = ajLegendaPrincipal(i) ? ajLegendaValor(i) : valor[i];
    ajustesHashBytes(&h, &v, sizeof v);
  }
  ajustesHashBytes(&h, notaFontes, sizeof notaFontes);
  int extra[] = {memoriaEscolhida, bibliotecaFonteEscolhida, idiomaFonteGravada};
  ajustesHashBytes(&h, extra, sizeof extra);
  for (int k = 0; k < AJ_SYNC_STORES + AJ_DEVICE_FILES; k++) {
    char name[128] = "";
    if (k < AJ_SYNC_STORES) ajustesArquivoSync(k, name, sizeof name);
    else ajusteDeviceFile(k - AJ_SYNC_STORES, name, sizeof name);
    char *s = *name ? dados_ler(name) : NULL;
    int present = s != NULL;
    ajustesHashBytes(&h, &present, sizeof present);
    if (s) { ajustesHashBytes(&h, s, strlen(s)); free(s); }
  }
  return h;
}

static char *ajustesExtras(void) {
  Jsw w;
  jsw_iniciar(&w); jsw_obj_ini(&w);
  jsw_chave(&w, "values"); jsw_obj_ini(&w);
  for (int i = 0; i < AJ_N; i++) if (ajustePortavel(i) && !ajusteAparelho(i)) {
    char key[96]; snprintf(key, sizeof key, "c_%s", CHAVE[i]);
    jsw_ci(&w, key, ajLegendaPrincipal(i) ? ajLegendaValor(i) : valor[i]);
  }
  jsw_obj_fim(&w);
  // These stores contain preferences only, never credentials. Filter legacy
  // row IDs derived from addon URLs: those can contain embedded tokens.
  for (int k = 0; k < AJ_SYNC_STORES; k++) {
    char nome[128] = "", key[24];
    ajustesArquivoSync(k, nome, sizeof nome);
    char *t = nome[0] ? dados_ler(nome) : NULL;
    snprintf(key, sizeof key, "store%d", k);
    if (k == 1 && t) {
      ajusteFileirasCampos(t, 0);
      char *out = t;
      for (char *p = t; *p;) {
        char *end = strchr(p, '\n');
        size_t n = end ? (size_t)(end + 1 - p) : strlen(p);
        const char *id = !strncmp(p, "linha ", 6) ? p + 6 :
                         !strncmp(p, "hero ", 5) ? p + 5 :
                         !strncmp(p, "visibilidade ", 13) ? p + 13 :
                         !strncmp(p, "addvence ", 9) ? p + 9 :
                         !strncmp(p, "nova ", 5) ? p + 5 :
                         !strncmp(p, "ordemfileira ", 13) ? p + 13 : NULL;
        int safe = 1;
        if (id) for (const char *q = id; q < p + n && *q != '\t' && *q != ' ' && *q != '\n'; q++)
          if (strchr(":/@?%=&", *q)) safe = 0;
        if (safe) { memmove(out, p, n); out += n; }
        p += n;
      }
      *out = 0;
    }
    // Hex keeps newlines/tabs exact with the shared display-text JSON reader.
    ajusteHex(&w, key, t ? t : ""); free(t);
  }
  jsw_obj_fim(&w);
  const char *json = jsw_texto_final(&w);
  char *out = json ? strdup(json) : NULL;
  jsw_livre(&w); return out;
}

static int ajustesExtrasAplicar(const char *json, const char *web) {
  const char *a, *b, *v, *f;
  const char *webEnd = web + strlen(web);
  // Resolve device fields and provider scope before choosing shared filenames.
  int mudou = ajustesDeviceAplicar(json);
  if (!acharValor(json, json + strlen(json), "c_settings_v1", &a, &b) || *a != '{' ||
      !acharValor(a, b, "values", &v, &f) || *v != '{') return mudou;
  ajustesSnapshotAtual();
  for (int i = 0; i < AJ_N; i++) if (ajustePortavel(i) && !ajusteAparelho(i)) {
    const char *p, *end;
    char key[96];
    snprintf(key, sizeof key, "c_%s", CHAVE[i]);
    if (!acharValor(v, f, key, &p, &end) || p == end) continue;
    char *tail; long num = strtol(p, &tail, 10);
    if (tail != end || num < INT_MIN || num > INT_MAX) continue;
    // Web edits win overlapping choices; C-only accents have no web value.
    if (!somenteDesteAparelho(i) &&
        !(i == AJ_TEMA && num >= AJ_N_TEMAS && num < AJ_N_TEMAS_OPC)) {
      camelParaSnake(chaveConta(i), key, sizeof key);
      if (acharValor(web, webEnd, key, &p, &end) ||
          acharValor(web, webEnd, chaveConta(i), &p, &end)) continue;
    }
    int novo = limita(i, (int)num);
    if (ajLegendaPrincipal(i)) { if (novo != ajLegendaValor(i)) mudou += ajLegendaDefinir(i, novo); }
    else if (valor[i] != novo) { valor[i] = novo; mudou++; }
  }
  int recarregarPosteres = 0, recarregarSelos = 0;
  for (int k = 0; k < AJ_SYNC_STORES; k++) {
    char key[24], nome[128] = "";
    snprintf(key, sizeof key, "store%d", k);
    if (!acharValor(a, b, key, &v, &f) || *v != '"') continue;
    char *t = ajusteUnhex(v, f);
    if (t) {
      ajustesArquivoSync(k, nome, sizeof nome);
      // Overlay only device fields, never replace newer shared rows.
      if (k == 1) {
        char *device = dados_ler(nome), *merged = ajusteFileirasMesclar(t, device);
        free(device); free(t); t = merged;
        if (!t) continue;
      }
      char *old = nome[0] ? dados_ler(nome) : NULL;
      if (k >= 4 && !t[0]) {
        if (old) {
          dados_apagar(nome);
          if (k == 4) recarregarPosteres = 1;
          else recarregarSelos = 1;
          mudou++;
        }
        free(old);
        free(t);
        continue;
      }
      int changed = !old || strcmp(old, t);
      free(old);
      if (nome[0] && changed && dados_gravar(nome, t)) {
        if (k == 0) fonteregra_carregar();
        else if (k == 1) fil_recarregar();
        else if (k == 2) fontefalha_config_ler();
        else if (k == 4) recarregarPosteres = 1;
        else if (k >= 5) recarregarSelos = 1;
        mudou++;
      }
    }
    free(t);
  }
  if (recarregarPosteres) pstCarregar();
  if (recarregarSelos) selospacote_recarregar();
  aplicarIdioma(AJ_LEG_LINGUA); aplicarIdioma(AJ_LEG_LINGUA2);
  aplicarIdioma(AJ_AUD_LINGUA); aplicarIdioma(AJ_AUD_LINGUA2);
  if (valor[AJ_IDIOMA] == 0) idiomaEscolhido();
  txt_definir_fonte_interface((TxtFamilia)valor[AJ_FONTE_UI]);
  if (mudou) gravar();
  return mudou;
}

int ajustes_mesclar_blob(const char *base, char **saida) {
  char *web = NULL, *ext;
  if (saida) *saida = NULL;
  if (!base || !*base || !saida || *base != '{') return 0;
  int n = ajustesMesclarWeb(base, &web);
  const char *src = web ? web : base, *fim = js_fim(src);
  if (!fim || fim <= src + 1 || fim[-1] != '}' || !(ext = ajustesExtras())) { free(web); return 0; }
  Jsw patch; jsw_iniciar(&patch); jsw_obj_ini(&patch);
  jsw_chave(&patch, "c_settings_v1"); jsw_bruto(&patch, ext); free(ext);
  const char *id = dados_aparelho_id();
  if (*id) {
    char *device = ajustesDeviceSnapshot();
    if (!device) { jsw_livre(&patch); free(web); return 0; }
    jsw_chave(&patch, "c_devices_v1"); jsw_obj_ini(&patch);
    jsw_chave(&patch, id); jsw_bruto(&patch, device); free(device);
    jsw_obj_fim(&patch);
  }
  jsw_obj_fim(&patch);
  const char *p = jsw_texto_final(&patch);
  char *merged = p ? ajJsonMerge(src, fim, p, p + strlen(p)) : NULL;
  jsw_livre(&patch);
  if (!merged) { free(web); return 0; }
  if (!strcmp(merged, src)) { free(merged); *saida = web; return n; }
  *saida = merged; free(web);
  return n + 1;
}

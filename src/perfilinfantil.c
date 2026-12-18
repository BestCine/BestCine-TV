#include "perfilinfantil.h"
#include "perfis.h"
#include "dados.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char ARQ[] = "perfil-infantil.txt"; // storage filename
// "1,3\n": profile_index marcados
#define MAXP 32

static int marcado[MAXP + 1];
static int lido;

static const char ARQ_IDADE[] = "perfil-idade.txt"; // storage filename: "idx:idade\n"
static int idadeMax[MAXP + 1]; // 0, 10, 12, 14, 16 ou 18 (18 = sem restricao)
static int idadeLida;

static int normalizarIdade(int idade) {
  if (idade <= 0) return 0;
  if (idade <= 10) return 10;
  if (idade <= 12) return 12;
  if (idade <= 14) return 14;
  if (idade <= 16) return 16;
  return 18;
}

static void ler(void) {
  char *t;
  const char *p;
  if (lido) return;
  lido = 1;
  memset(marcado, 0, sizeof marcado);
  t = dados_ler(ARQ);
  if (!t) return;
  for (p = t; *p;) {
    char *fim;
    long v = strtol(p, &fim, 10);
    if (fim == p) { p++; continue; }
    if (v >= 1 && v <= MAXP) marcado[v] = 1;
    p = fim;
  }
  free(t);
}

static void lerIdades(void) {
  char *t;
  const char *p;
  int i;
  if (idadeLida) return;
  idadeLida = 1;
  for (i = 0; i <= MAXP; i++) idadeMax[i] = 18;
  t = dados_ler(ARQ_IDADE);
  if (!t) return;
  for (p = t; *p;) {
    char *fim = NULL;
    long idx, val;
    while (*p && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',')) p++;
    if (!*p) break;
    idx = strtol(p, &fim, 10);
    if (fim == p) { p++; continue; }
    p = fim;
    if (*p != ':') {
      while (*p && *p != '\n' && *p != ',') p++;
      continue;
    }
    p++;
    val = strtol(p, &fim, 10);
    if (fim != p && idx >= 1 && idx <= MAXP) idadeMax[idx] = normalizarIdade((int)val);
    p = fim;
  }
  free(t);
}

static int gravar(void) {
  char b[MAXP * 4 + 4];
  int i, k = 0;
  b[0] = 0;
  for (i = 1; i <= MAXP; i++)
    if (marcado[i]) k += snprintf(b + k, sizeof b - (size_t)k, "%s%d", k ? "," : "", i);
  snprintf(b + k, sizeof b - (size_t)k, "\n");
  if (!dados_gravar(ARQ, b)) return 0;
  dados_sincronizar_logo();
  return 1;
}

static int gravarIdades(void) {
  char b[MAXP * 12 + 4];
  int i, k = 0;
  b[0] = 0;
  for (i = 1; i <= MAXP; i++) {
    if (idadeMax[i] < 18)
      k += snprintf(b + k, sizeof b - (size_t)k, "%d:%d\n", i, idadeMax[i]);
  }
  if (!dados_gravar(ARQ_IDADE, b)) return 0;
  dados_sincronizar_logo();
  return 1;
}

int perfil_infantil(int idx) {
  ler();
  lerIdades();
  if (idx < 1 || idx > MAXP) return 0;
  return marcado[idx] || idadeMax[idx] < 18;
}

int perfil_infantil_ativo(void) { return perfil_infantil(perfis_ativo()); }

int perfil_infantil_definir(int idx, int ligado) {
  int antes, idadeAntes;
  ler();
  lerIdades();
  if (idx < 1 || idx > MAXP) return 0;
  ligado = ligado ? 1 : 0;
  antes = marcado[idx];
  idadeAntes = idadeMax[idx];
  if (antes == ligado && ((ligado && idadeMax[idx] < 18) || (!ligado && idadeMax[idx] >= 18)))
    return 1;
  marcado[idx] = ligado;
  if (ligado) {
    if (idadeMax[idx] >= 18) idadeMax[idx] = 10;
  } else {
    idadeMax[idx] = 18;
  }
  if (!gravar() || !gravarIdades()) {
    marcado[idx] = antes;
    idadeMax[idx] = idadeAntes;
    return 0;
  }
  return 1;
}

int perfil_idade_max(int idx) {
  ler();
  lerIdades();
  if (idx < 1 || idx > MAXP) return 18;
  if (idadeMax[idx] < 18) return idadeMax[idx];
  if (marcado[idx]) return 10;
  return 18;
}

int perfil_idade_max_ativo(void) {
  return perfil_idade_max(perfis_ativo());
}

int perfil_idade_definir(int idx, int novaIdade) {
  int norm, ligado, antesMarcado, antesIdade;
  ler();
  lerIdades();
  if (idx < 1 || idx > MAXP) return 0;
  norm = normalizarIdade(novaIdade);
  ligado = norm < 18 ? 1 : 0;
  antesMarcado = marcado[idx];
  antesIdade = idadeMax[idx];
  if (antesMarcado == ligado && antesIdade == norm) return 1;
  marcado[idx] = ligado;
  idadeMax[idx] = norm;
  if (!gravar() || !gravarIdades()) {
    marcado[idx] = antesMarcado;
    idadeMax[idx] = antesIdade;
    return 0;
  }
  return 1;
}

const char *perfil_idade_rotulo(int idade) {
  if (idade <= 0) return "Livre (L)";
  if (idade <= 10) return "Até 10 anos";
  if (idade <= 12) return "Até 12 anos";
  if (idade <= 14) return "Até 14 anos";
  if (idade <= 16) return "Até 16 anos";
  return "Desligado (18+)";
}

// --- 2.1: ajustes travados (mesmo formato de lista "1,3\n") ----------------------
static const char ARQ_TRAVA[] = "perfil-ajustes-travados.txt"; // storage filename
static int travado[MAXP + 1];
static int travadoLido;
static void lerTrava(void) {
  char *t;
  const char *p;
  if (travadoLido) return;
  travadoLido = 1;
  memset(travado, 0, sizeof travado);
  t = dados_ler(ARQ_TRAVA);
  if (!t) return;
  for (p = t; *p;) {
    char *fim;
    long v = strtol(p, &fim, 10);
    if (fim == p) { p++; continue; }
    if (v >= 1 && v <= MAXP) travado[v] = 1;
    p = fim;
  }
  free(t);
}
int perfil_ajustes_travados(int idx) {
  lerTrava();
  return idx >= 1 && idx <= MAXP && travado[idx] && perfil_infantil(idx);
}
int perfil_ajustes_travar(int idx, int ligado) {
  char b[MAXP * 4 + 4];
  int i, k = 0, antes;
  lerTrava();
  if (idx < 1 || idx > MAXP) return 0;
  ligado = ligado ? 1 : 0;
  antes = travado[idx];
  if (antes == ligado) return 1;
  travado[idx] = ligado;
  b[0] = 0;
  for (i = 1; i <= MAXP; i++)
    if (travado[i]) k += snprintf(b + k, sizeof b - (size_t)k, "%s%d", k ? "," : "", i);
  snprintf(b + k, sizeof b - (size_t)k, "\n");
  if (!dados_gravar(ARQ_TRAVA, b)) { travado[idx] = antes; return 0; }
  dados_sincronizar_logo();
  return 1;
}

void perfil_infantil_esquecer(void) {
  int i;
  memset(marcado, 0, sizeof marcado);
  lido = 1;
  dados_apagar(ARQ);
  for (i = 0; i <= MAXP; i++) idadeMax[i] = 18;
  idadeLida = 1;
  dados_apagar(ARQ_IDADE);
  memset(travado, 0, sizeof travado);
  travadoLido = 1;
  dados_apagar(ARQ_TRAVA);
  dados_sincronizar_logo();
}

// --- Utilitarios puros de normalizacao e avaliacao parental ----------------------

// Normaliza texto UTF-8 para minusculas ASCII sem acentos comuns de PT-BR/ES.
static void normalizarTexto(const char *src, char *dst, size_t cap) {
  size_t o = 0;
  const unsigned char *p = (const unsigned char *)src;
  if (!cap) return;
  dst[0] = 0;
  if (!src || !*src) return;
  while (*p && o + 1 < cap) {
    unsigned char c = *p;
    if (c == 0xC3 && p[1]) {
      unsigned char n = p[1];
      char sub = 0;
      if ((n >= 0x80 && n <= 0x85) || (n >= 0xA0 && n <= 0xA5)) sub = 'a';
      else if ((n >= 0x88 && n <= 0x8B) || (n >= 0xA8 && n <= 0xAB)) sub = 'e';
      else if ((n >= 0x8C && n <= 0x8F) || (n >= 0xAC && n <= 0xAF)) sub = 'i';
      else if ((n >= 0x92 && n <= 0x96) || (n >= 0xB2 && n <= 0xB6)) sub = 'o';
      else if ((n >= 0x99 && n <= 0x9C) || (n >= 0xB9 && n <= 0xBC)) sub = 'u';
      else if (n == 0x87 || n == 0xA7) sub = 'c';
      else if (n == 0x91 || n == 0xB1) sub = 'n';
      if (sub) { dst[o++] = sub; p += 2; continue; }
    }
    if (c < 128) dst[o++] = (char)tolower(c);
    else dst[o++] = ' ';
    p++;
  }
  dst[o] = 0;
}

static int contemPalavra(const char *hay, const char *needle) {
  return hay && needle && needle[0] && strstr(hay, needle) != NULL;
}

static int contemQualquer(const char *hay, const char *const *lista) {
  int i;
  if (!hay || !*hay || !lista) return 0;
  for (i = 0; lista[i]; i++)
    if (strstr(hay, lista[i])) return 1;
  return 0;
}

int perfil_classif_para_idade(const char *classif) {
  char s[48];
  size_t i = 0, j = 0;
  if (!classif || !*classif) return -1;
  while (classif[i] && j + 1 < sizeof s) {
    unsigned char c = (unsigned char)classif[i++];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
    s[j++] = (char)toupper(c);
  }
  s[j] = 0;
  if (!s[0]) return -1;

  // Brasil (DJCTQ)
  if (!strcmp(s, "L") || !strcmp(s, "AL") || !strcmp(s, "LIVRE") || !strcmp(s, "ER") || !strcmp(s, "0")) return 0;
  if (!strcmp(s, "10") || !strcmp(s, "A10") || !strcmp(s, "10+")) return 10;
  if (!strcmp(s, "12") || !strcmp(s, "A12") || !strcmp(s, "12+") || !strcmp(s, "12A")) return 12;
  if (!strcmp(s, "14") || !strcmp(s, "A14") || !strcmp(s, "14+")) return 14;
  if (!strcmp(s, "16") || !strcmp(s, "A16") || !strcmp(s, "16+")) return 16;
  if (!strcmp(s, "18") || !strcmp(s, "A18") || !strcmp(s, "18+") || !strcmp(s, "+18") || !strcmp(s, "ADULT")) return 18;

  // EUA Filmes (MPAA)
  if (!strcmp(s, "G") || !strcmp(s, "U")) return 0;
  if (!strcmp(s, "PG")) return 10;
  if (!strcmp(s, "PG-13") || !strcmp(s, "PG13")) return 12;
  if (!strcmp(s, "R")) return 16;
  if (!strcmp(s, "NC-17") || !strcmp(s, "NC17") || !strcmp(s, "X") || !strcmp(s, "XXX")) return 18;

  // EUA TV (TV Parental Guidelines)
  if (!strcmp(s, "TV-Y") || !strcmp(s, "TVY") || !strcmp(s, "TV-G") || !strcmp(s, "TVG")) return 0;
  if (!strcmp(s, "TV-Y7") || !strcmp(s, "TVY7") || !strcmp(s, "TV-Y7-FV")) return 7;
  if (!strcmp(s, "TV-PG") || !strcmp(s, "TVPG")) return 10;
  if (!strcmp(s, "TV-14") || !strcmp(s, "TV14")) return 14;
  if (!strcmp(s, "TV-MA") || !strcmp(s, "TVMA")) return 18;

  // Europa / UK / Alemanha
  if (!strcmp(s, "15")) return 16;
  if (!strncmp(s, "FSK", 3)) {
    int v = atoi(s + 3);
    if (v <= 0) return 0;
    if (v <= 6) return 0;
    if (v <= 12) return 12;
    if (v <= 16) return 16;
    return 18;
  }

  // Fallback numerico puro ("+14", "13+", "M16", etc.)
  for (i = 0; s[i]; i++) {
    if (s[i] >= '0' && s[i] <= '9') {
      int v = atoi(s + i);
      if (v <= 0) return 0;
      if (v <= 18) return v;
      return 18;
    }
  }
  return -1;
}

int perfil_conteudo_permitido(const char *classif, const char *generos,
                              const char *titulo, int rigorosoSemClassif) {
  static const char *const PALAVRAS_ADULTAS[] = {
    "xxx", "porn", "hentai", "erotic", "erotico", "ecchi",
    "+18", "18+", "adulto", "adult only", "nsfw", "playboy",
    "sextreme", "sexy hot", "venus", "brazzers", NULL
  };
  static const char *const GEN_SEMPRE_BLOQ_INFANTIL[] = {
    "terror", "horror", "adult", "erotic", "erotico", NULL
  };
  static const char *const GEN_BLOQ_ATE_12[] = {
    "crime", "suspense", "thriller", "guerra", "war", "misterio", "mystery", NULL
  };
  static const char *const GEN_BLOQ_LIVRE[] = {
    "acao", "action", "drama", "romance", "faroeste", "western", NULL
  };
  static const char *const GEN_SEGURO_KIDS[] = {
    "animacao", "animation", "familia", "family", "infantil", "kids", "crianca",
    "musica", "music", "musical", NULL
  };
  static const char *const TIT_SEGURO_KIDS[] = {
    "disney", "pixar", "barbie", "peppa", "galinha pintadinha", "mundo bita",
    "patrulha canina", "paw patrol", "bluey", "bob esponja", "spongebob",
    "pokemon", "sonic", "mario", "frozen", "toy story", "carros", "cars",
    "minions", "shrek", "scooby", "tom e jerry", "tom and jerry",
    "turma da monica", "monica", "chaves", "masha", "cocomelon", "miraculous",
    "ben 10", "gumball", "hora de aventura", "steven universo", "pica-pau",
    "looney tunes", "mickey", "donald", "pateta", "dora", "pocoyo", "trolls",
    "madagascar", "kung fu panda", "divertida mente", "moana", "encanto", NULL
  };

  int lim = perfil_idade_max_ativo();
  int idadeItem;
  char gNorm[256], tNorm[256];

  // Atalho instantaneo para perfis adultos (custo zero)
  if (lim >= 18) return 1;

  normalizarTexto(generos, gNorm, sizeof gNorm);
  normalizarTexto(titulo, tNorm, sizeof tNorm);

  // 1. Conteudo explicitamente adulto no titulo ou genero e sempre bloqueado
  if (contemQualquer(tNorm, PALAVRAS_ADULTAS) || contemQualquer(gNorm, PALAVRAS_ADULTAS))
    return 0;

  // 2. Se houver classificacao indicativa real, ela e a regra principal
  idadeItem = perfil_classif_para_idade(classif);
  if (idadeItem >= 0) {
    if (idadeItem > lim) return 0;
  }

  // 3. Generos incompativeis com a faixa etaria
  if (lim <= 14 && contemQualquer(gNorm, GEN_SEMPRE_BLOQ_INFANTIL)) return 0;
  if (lim <= 12 && contemQualquer(gNorm, GEN_BLOQ_ATE_12)) return 0;
  if (lim <= 0  && contemQualquer(gNorm, GEN_BLOQ_LIVRE)) {
    // Permite se tambem for Animacao/Familia/Infantil (ex.: "Animacao · Acao" como Os Incriveis)
    if (!contemPalavra(gNorm, "animacao") && !contemPalavra(gNorm, "animation") &&
        !contemPalavra(gNorm, "familia") && !contemPalavra(gNorm, "family") &&
        !contemPalavra(gNorm, "infantil") && !contemPalavra(gNorm, "kids"))
      return 0;
  }

  // 4. Modo rigoroso sem classificacao (catalogos genericos / busca para <= 10 anos):
  // exige sinal positivo de conteudo infantil/familia quando nao veio selo etario.
  if (rigorosoSemClassif && idadeItem < 0 && lim <= 10) {
    if (contemQualquer(gNorm, GEN_SEGURO_KIDS)) return 1;
    if (contemQualquer(tNorm, TIT_SEGURO_KIDS)) return 1;
    return 0;
  }

  return 1;
}

int perfil_canal_infantil(const char *grupo, const char *nome) {
  static const char *const BLOQ_CANAIS[] = {
    "adult", "xxx", "porn", "sexy", "sextreme", "playboy", "venus", "priv",
    "erotic", "+18", "18+", "adult swim", "adultswim",
    "terror", "horror", "ufc", "combate", "luta", "mma", "boxe",
    "noticias", "news", "cnn", "globonews", "bandnews", "jovem pan",
    "premiere", "sportv", "espn", "caze", "futebol", "nba", "nfl",
    "comedy central", "multishow",
    "hbo", "telecine", "megapix", "cinemax", "amc", "axn", "warner", "tnt",
    "a&e", "history", "investigacao", "id ", "crime", "bbb", "a fazenda", NULL
  };
  static const char *const PERMIT_CANAIS[] = {
    "infantil", "kids", "desenho", "desenhos", "crianca", "criancas",
    "cartoon", "cartoonito", "boomerang", "tooncast",
    "disney channel", "disney jr", "disney junior", "disney xd",
    "discovery kids", "gloob", "gloobinho",
    "nickelodeon", "nick jr", "nickjr", "nick music", "teen nick",
    "dreamworks", "baby tv", "babytv", "baby shark", "zoo moo", "zoomoo",
    "tv ra tim bum", "ratimbum", "ra tim bum", "cultura kids",
    "nat geo kids", "natgeo kids", "looloo", "cocomelon", "peppa",
    "cocorico", "moranguinho", "mr bean", "masha", "pocoyo",
    "show da luna", "3 palavrinhas", "bolofofos",
    "turma da monica", "chaves", "24h desenho", "24h infantil",
    "24h anime kids", "24h pokemon", "24h bob esponja", "24h pica",
    "24h tom e jerry", "24h scooby", "24h ben 10", "24h dragon ball", NULL
  };
  char gNorm[160], nNorm[240];

  if (!perfil_infantil_ativo()) return 1;

  normalizarTexto(grupo, gNorm, sizeof gNorm);
  normalizarTexto(nome, nNorm, sizeof nNorm);

  // Rejeita explicitamente canais adultos, esportes, noticias, filmes adultos e Adult Swim
  if (contemQualquer(gNorm, BLOQ_CANAIS) || contemQualquer(nNorm, BLOQ_CANAIS))
    return 0;

  // Aceita apenas se o grupo ou o nome identificar claramente um canal infantil
  if (contemQualquer(gNorm, PERMIT_CANAIS) || contemQualquer(nNorm, PERMIT_CANAIS))
    return 1;

  return 0;
}

void perfil_tmdb_filtro_url(int ehSerie, int jaTemGeneros, char *dst, size_t cap) {
  int lim;
  const char *cert;
  const char *semGen;
  const char *comGen = "";
  if (!dst || !cap) return;
  dst[0] = 0;

  lim = perfil_idade_max_ativo();
  if (lim >= 18) return;

  if (lim <= 0) cert = "L";
  else if (lim <= 10) cert = "10";
  else if (lim <= 12) cert = "12";
  else if (lim <= 14) cert = "14";
  else cert = "16";

  if (ehSerie) {
    // Series TMDB: 80=Crime, 10768=War & Politics, 9648=Mystery, 10766=Soap, 10764=Reality, 10763=News, 10767=Talk
    if (lim <= 0)       semGen = "80,10768,9648,10766,10764,10763,10767,18";
    else if (lim <= 10) semGen = "80,10768,9648,10766,10764,10763,10767";
    else if (lim <= 12) semGen = "80,10768,10763,10767,10766,10764";
    else if (lim <= 14) semGen = "10768,10767,10763,10766,10764";
    else                semGen = "10767,10763,10766,10764";

    // Para series <= 10 anos, prioriza Kids (10762) e Familia (10751) — sem Animacao (16) solta para evitar desenhos adultos
    if (!jaTemGeneros && lim <= 10) comGen = "&with_genres=10762|10751";
    else if (!jaTemGeneros && lim <= 12) comGen = "&with_genres=10762|10751|35|10759";

    if (semGen[0]) {
      snprintf(dst, cap, "%s&without_genres=%s", comGen, semGen);
    } else if (comGen[0]) {
      snprintf(dst, cap, "%s", comGen);
    }
  } else {
    // Filmes TMDB: 27=Horror, 53=Thriller, 80=Crime, 10752=War, 9648=Mystery, 10749=Romance
    if (lim <= 0)       semGen = "27,53,80,10752,9648,10749";
    else if (lim <= 10) semGen = "27,53,80,10752,9648";
    else if (lim <= 12) semGen = "27,53,80,10752";
    else if (lim <= 14) semGen = "27,10752";
    else                semGen = "";

    if (!jaTemGeneros && lim <= 0) comGen = "&with_genres=16|10751";

    if (semGen[0]) {
      snprintf(dst, cap, "&certification_country=BR&certification.lte=%s%s&without_genres=%s",
               cert, comGen, semGen);
    } else {
      snprintf(dst, cap, "&certification_country=BR&certification.lte=%s%s", cert, comGen);
    }
  }
}

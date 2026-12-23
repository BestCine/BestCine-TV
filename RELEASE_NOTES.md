## 📺 BestCine TV v1.1.35 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.35)
- **Novo motor P2P nativo em C# (`MonoTorrent 2.0.7`) exclusivo para Samsung Tizen 4.0 / 5.0 / 5.5 (`NuvioTpk40`):**
  - Motor totalmente isolado no pacote `NuvioTpk40` (TVs Samsung linhas `NU` / `RU` / `TU`, 2018–2020), preservando integralmente o motor nativo das TVs Tizen 6+ (`NuvioTpk60`, `NuvioTpk65` e `NuvioTpk`).
  - Controle de memória reduzido (4–8 MB de cache em RAM), janela deslizante em disco com limpeza automática ao sair do vídeo, suporte a pendrive USB em *Ajustes › P2P* e descoberta otimizada de peers (cache DHT/metadados e reforço de trackers públicos).
- **Correção de Temporadas e Episódios em séries dos catálogos TMDB:**
  - Séries abertas a partir de fileiras baseadas em TMDB (*Lançamentos*, *Streaming Brasil*, *Tempo/Duração*, *Sessão do Momento*, *Sazonal* e *Explorar*) agora resolvem automaticamente o identificador IMDb via `/external_ids` (com cache em memória) antes de carregar temporadas e episódios, além de contar com fallback direto pelas temporadas do TMDB caso o título ainda não esteja indexado no provedor principal.
- **Sincronização em Nuvem completa (Site ↔ PC/Celular ↔ Smart TVs — Perfil Primário e Secundários):**
  - Sincronização por perfil dos **Catálogos Inteligentes**, **Limite de fileiras** e da opção **Catálogos padrão na Home** (*Filmes Populares* e *Séries Populares*).
  - Corrigido conflito em que snapshots antigos de dispositivo (`c_devices_v1`) revertiam plataformas de streaming desativadas no painel web ou o limite de fileiras.
  - Ordem padrão da Tela Inicial alinhada com o painel web e o BestCine PC/Celular: *Filmes Populares* (#1) e *Séries Populares* (#2) passam a aparecer sempre no topo na ordem padrão, com atualização automática do snapshot (`snap=3`) em aparelhos já instalados — sem necessidade de limpar cache.
  - Reserva garantida de vagas para os catálogos nativos (`DECL_MAX`) e liberação de entradas órfãs (`FIL_MAX`) quando há addons externos com centenas de catálogos.
  - Persistência imediata dos ajustes por perfil (`ajustes-p<N>.txt`) ao aplicar atualizações remotas e sincronização entre TVs preservando alterações locais.
- **Tela Explorar (Gêneros):**
  - Corrigida a contagem exibida nos cartões de gênero para corresponder exatamente à quantidade real de títulos disponíveis ao abrir cada categoria.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0 / MIT):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe) (GPL-3.0). Motor P2P do `NuvioTpk40` utiliza [MonoTorrent](https://github.com/alanmcgovern/monotorrent) sob licença MIT.

## 📺 BestCine TV v1.1.38 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.38)
- **Correção de tela preta em vídeos 4K Dolby Vision (Fire TV Stick 4K, Google TV e Android TV):**
  - O player agora verifica se a TV conectada realmente anuncia suporte a **Dolby Vision** (`HDR_TYPE_DOLBY_VISION`). Em TVs 1080p/SDR ou HDR10-only ligadas a Fire Stick 4K ou TV Box, o decoder `video/dolby-vision` é desativado automaticamente já na abertura, fazendo o Media3 reproduzir a camada base **HEVC** com imagem normal e sem tela preta.
  - Em TVs com suporte nativo a Dolby Vision, o modo DV segue ativo normalmente e agora conta com fallback automático para **HEVC/HDR10** em arquivos **DV Profile 7** no Fire TV e caso ocorra tela preta com áudio tocando após 3,5 s.
- **Conexão única automática em fontes HTTP/proxy/IPTV (Google TV, Android TV, Samsung Tizen e LG webOS):**
  - Adicionado suporte ao sinalizador `behaviorHints.singleConnection`, ao cabeçalho `X-Stream-Single-Connection`, a caminhos padrão de mídia progressiva com sessão única e a servidores com cabeçalho `Accept-Ranges` fora do padrão RFC.
  - Nessas fontes, o player no Android TV/Google TV usa uma conexão contínua única em vez de abrir 4 conexões `Range` paralelas (`ParaleloDataSource`), e todas as Smart TVs (Android TV, Tizen e webOS) evitam sondas paralelas simultâneas (`capmkv`, `seekprobe`, `legsync`, pré-carregamento), eliminando quedas repetidas de `"Conexão caiu, reconectando…"` e erros de decodificação — preservando integralmente as 4 conexões paralelas em CDNs de alta velocidade.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0 / MIT):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe) (GPL-3.0). Motor P2P do `NuvioTpk40` utiliza [MonoTorrent](https://github.com/alanmcgovern/monotorrent) sob licença MIT.

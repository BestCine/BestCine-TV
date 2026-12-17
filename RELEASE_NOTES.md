## 📺 BestCine TV v1.1.30 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.30)
- **Correção Completa dos Trailers no Android TV / Google TV:**
  - Limpeza automática de cabeçalhos HTTP residuais antes de reproduzir trailers, evitando falhas após assistir canais de TV ao vivo.
  - Abertura nativa no aplicativo do YouTube no Android TV / Google TV (`vnd.youtube:` com fallback web) ao selecionar trailers extras ou quando o player interno não encontra ou falha ao reproduzir o stream direto.
  - Melhorias na busca e compatibilidade de trailers Apple TV e IMDb: fallback de busca pelo título original/inglês via TMDB quando o título em português não retorna resultado, fallback de loja brasileira, priorização de áudio AAC estéreo e suporte a trailers 1080p em aparelhos com menos memória quando não há variante 720p.
- **Catálogos em Português (PT-BR):**
  - Removidas as fileiras redundantes em inglês (`New` / `Featured`) da tela inicial (preservando normalmente a busca e os metadados) e tradução dos rótulos internos para português.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

## 📺 BestCine TV v1.1.40 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.40)
- **Correção de conexão HTTPS e Debrid no Android TV / Google TV / Fire TV:**
  - Corrigido problema introduzido na `v1.1.39` que causava a mensagem *"Sua conexão não chegou até a fonte."* ao reproduzir fontes **HTTPS** (incluindo serviços **Debrid** e transmissões multi-conexão) no Android TV com o DNS Anti-Bloqueio ativo.
  - A pilha de rede do player Android TV agora mantém o hostname e o handshake TLS/SNI 100% nativos em todas as conexões, preservando compatibilidade e desempenho com qualquer modo de DNS selecionado em Ajustes.
- **Melhorias acumuladas da `v1.1.39` mantidas em todas as Smart TVs:**
  - Estabilidade e compatibilidade aprimoradas no carregamento de mídia em Samsung Tizen, LG webOS e Android TV / Google TV / Fire TV.
  - Notas no formato original de cada fonte (**TMDB** e **IMDb** em `0–10`, **Rotten Tomatoes** e **Popcornmeter** em `%`, **Metacritic** em `0–100`).
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0 / MIT):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe) (GPL-3.0). Motor P2P do `NuvioTpk40` utiliza [MonoTorrent](https://github.com/alanmcgovern/monotorrent) sob licença MIT.

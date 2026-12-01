## 📺 BestCine TV v1.1.18 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.18)
- **Motor P2P nativo também em LG webOS e Samsung Tizen 6+:**
  - O suporte a reprodução P2P nativa agora vem embutido e ativado por padrão também nas versões para **LG webOS** e **Samsung Tizen 6.0, 6.5–7.0 e 8.0–9.0**, além do **Android TV / Fire TV / Mi Box** *(Tizen 4.0–5.5 e versão WebAssembly permanecem sem P2P nativo por limitação do sistema da TV)*.
- **Nova aba "Jogos de hoje" na Guia de TV ao Vivo:**
  - Consulte os jogos do dia na barra lateral de TV ao Vivo, com horários, campeonatos e lista expansível de canais onde assistir.
- **Addons externos e Torrentio oficial:**
  - Mantida a política de bloqueio para addons externos com suporte a streams e canais externos fora da guia oficial, com exceção exclusiva para o addon oficial **Torrentio** em filmes e séries;
  - Ajustada a exibição inicial de fontes na tela de streams para mostrar mais opções por padrão e utilizar o texto de exibição do addon.
- **Sincronização com a Conta Nuvio:**
  - Melhorias na leitura de credenciais e sincronização de preferências da Conta Nuvio (Trakt, TMDB, MDBList, configurações da Tela Inicial e do perfil).
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

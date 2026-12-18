## 📺 BestCine TV v1.1.31 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.31)
- **Watch Party — Avisos de Sala no Chat:**
  - Suporte nativo para mensagens de sistema no chat da sala (entrada, saída e remoção de participantes), exibidas de forma centralizada e discreta em pílula visual, sem incrementar o contador de mensagens não lidas e sem duplicar notificações na tela.
- **Curadoria de Catálogos Estilo Streaming Brasil:**
  - Padronização dos idiomas e exclusão de programas de ruído (talk shows, noticiários, realities e novelas diárias) nas fileiras de descoberta de filmes e séries.
- **Controle Parental Reforçado:**
  - Filtro infantil (`≤ 10 anos`) mais rigoroso na checagem de gêneros sem classificação etária explícita e priorização exclusiva de séries *Kids* e *Família* para perfis até 10 anos, evitando animações adultas.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

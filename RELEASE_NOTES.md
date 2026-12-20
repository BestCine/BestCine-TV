## 📺 BestCine TV v1.1.32 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.32)
- **Trailers corrigidos em todas as Smart TVs:**
  - **Android TV / Google TV / Fire TV:** corrigido o bug em que os trailers continuavam mudos mesmo quando o áudio de trailers estava ativado nos ajustes.
  - **Samsung Tizen (`.tpk` — todas as gerações):** corrigido o carregamento e reprodução de trailers no player nativo das TVs Samsung.
  - **LG webOS:** ajustes de compatibilidade e estabilidade na reprodução de trailers.
- **Perfil e Estatísticas com Sincronização Nativa BestCine:**
  - A seção **Perfil e Estatísticas** agora funciona automaticamente com os dados sincronizados na sua conta BestCine, mesmo sem Trakt ou Simkl conectados.
- **Nova aba "Gêneros" no Explorar:**
  - Adicionada navegação rápida por **12 gêneros** (Ação, Aventura, Comédia, Drama, Terror, Ficção Científica e outros) ao lado dos **11 Climas** na tela **Explorar**.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

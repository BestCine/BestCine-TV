## 📺 BestCine TV v1.1.21 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.21)
- **Implementação do nosso sistema de Multi-Telas em Redes Diferentes:**
  - Mais liberdade para assistir em diferentes ambientes: agora o ecossistema conta com suporte configurável a múltiplas telas simultâneas mesmo em **redes e locais diferentes** (permitindo reproduções paralelas na TV de casa, em outra residência ou em dispositivos móveis fora do Wi-Fi principal), mantendo aparelhos na mesma rede local integrados sem desperdício de vagas e com estabilidade proporcional.
- **Compatibilidade aprimorada para playlists HLS e DoH sob demanda:**
  - **Android TV / Google TV / Fire TV:** adicionada recuperação automática para fluxos HLS servidos como `.txt`, caminhos sem extensão ou `Content-Type: text/plain` (reabrindo o player com `MimeTypes.APPLICATION_M3U8` quando o extrator padrão não identifica o container);
  - **LG webOS e Samsung Tizen:** aprimorado o reconhecimento do cabeçalho `#EXTM3U` no proxy local para aceitar arquivos com BOM UTF-8 ou espaços iniciais, preservando integralmente o funcionamento do DoH sob demanda.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

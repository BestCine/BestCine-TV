## 📺 BestCine TV v1.1.36 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.36)
- **Motor P2P nativo em C# na Samsung Tizen 4.0 / 5.0 / 5.5 (`NuvioTpk40`, Tizen 6+ preservada):**
  - Armazenamento em modo **piece-files (blocos fixos de 1 MB)** com remoção automática em tempo real dos blocos já assistidos atrás do player (`File.Delete`), funcionando em qualquer armazenamento (inclusive pendrive FAT32) sem acumular espaço em disco.
  - Ajuste do piso de janela de cache no `NuvioTpk40` para rodar com folga mesmo em TVs Tizen 4 com pouco espaço interno livre (~200–270 MB).
  - Descoberta e estabilidade de peers aprimoradas (cache DHT persistente na pasta de dados do app, anúncio paralelo de trackers públicos por tier, ajuste de conexões TCP e remoção de UPnP bloqueado pelo sandbox da TV).
- **Correção de Temporadas e Episódios ao abrir séries pela Tela Inicial (todas as plataformas):**
  - Séries com identificador `tmdb:` abertas diretamente pelas fileiras da Tela Inicial agora resolvem automaticamente o ID IMDb antes da consulta principal e aplicam fallback direto de temporadas e episódios do TMDB quando necessário (Android TV / Fire TV, LG webOS e Samsung Tizen).
- **Tamanho do arquivo no modo *Detalhado* das fontes (todas as plataformas):**
  - Aumentado o limite de linhas dos cartões de fontes (`5 → 7`) e mapeado o ícone de seeds/peers, exibindo corretamente a última linha com tamanho do arquivo, formato e seeds no modo *Detalhado*.
- **Títulos das fileiras no Fire OS 5/6 / Android 7 (Fire TV Stick):**
  - Corrigida a formatação UTF-8 nas chamadas internas de texto que fazia os títulos das fileiras nativas da Tela Inicial ficarem ocultos em dispositivos com libc Bionic antiga.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0 / MIT):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe) (GPL-3.0). Motor P2P do `NuvioTpk40` utiliza [MonoTorrent](https://github.com/alanmcgovern/monotorrent) sob licença MIT.

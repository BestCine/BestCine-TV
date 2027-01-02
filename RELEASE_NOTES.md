## 📺 BestCine TV v1.1.42 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.42)
- **Retomada (Continuar assistindo) e busca (seek) em P2P corrigidos no Samsung Tizen 4.0–5.5 (`NuvioTpk40`):**
  - Leituras pequenas já em cache (até `512 KB`) agora são atendidas diretamente do disco sem cancelar o leitor ativo durante a retomada ou busca inicial no vídeo.
  - O ponteiro de leitura do motor P2P (`LastReadPos`) passa a ser atualizado antes do `Seek`, impedindo que o controle de janela reduza a taxa de download para `4 KB/s` no meio da retomada.
  - Evitadas sondas laterais de cabeçalho MKV contra o servidor P2P local do Tizen 4.0–5.5 que interrompiam o stream durante a busca inicial.
  - Ajustada a tolerância de tempo de busca especificamente para streams P2P no Tizen 4.0–5.5 (`45s` no TPK / `50s` no controle de voo), mantendo streams HTTP inalterados (`15s` / `20s`), com retentativa automática na retomada inicial.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ e modelos atualizados / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0 / MIT):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe) (GPL-3.0). Motor P2P do `NuvioTpk40` utiliza [MonoTorrent](https://github.com/alanmcgovern/monotorrent) sob licença MIT.

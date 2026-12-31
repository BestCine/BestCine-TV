## 📺 BestCine TV v1.1.41 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.41)
- **Reuso de conexão HTTP (Keep-Alive) em transmissões HLS nas Smart TVs (Samsung Tizen e LG webOS):**
  - O proxy local de mídia das Smart TVs agora estaciona e reaproveita conexões HTTP limpas entre a playlist `.m3u8` e os segmentos de vídeo (`.ts`/`.m4s`), eliminando a reabertura de conexão TCP a cada segmento.
  - Resultado: abertura mais rápida, troca de canais mais ágil e reprodução estável mesmo em rotas com latência mais elevada.
- **Tolerância de buffering aprimorada em TV ao Vivo na Samsung Tizen e LG webOS:**
  - Alinhada a tolerância de buffering real em canais ao vivo ao comportamento do Android TV, evitando o aviso prematuro de *"Conexão caiu, reconectando…"* durante o carregamento inicial do buffer.
  - Quedas reais de fluxo, fim de stream (EOF) e congelamentos sem buffering continuam com reconexão automática imediata.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ e modelos atualizados / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0 / MIT):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe) (GPL-3.0). Motor P2P do `NuvioTpk40` utiliza [MonoTorrent](https://github.com/alanmcgovern/monotorrent) sob licença MIT.

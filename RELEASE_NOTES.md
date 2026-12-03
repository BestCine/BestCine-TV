## 📺 BestCine TV v1.1.20 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.20)
- **Rede mais estável e DoH sob demanda em todas as TVs (Samsung Tizen, LG webOS e Android TV):**
  - O resolvedor DoH agora funciona **sob demanda**: em redes normais o app usa diretamente o DNS padrão do sistema, ativando DoH (Cloudflare/Google) automaticamente por 10 minutos apenas para o domínio específico que apresentar falha de resolução/conexão (`curl 6/7/35`);
  - Removida a restrição forçada de IPv4 (`OPT_IPRESOLVE`), corrigido o coalescing por host com rotação de múltiplos IPs e purga limpa de cache DNS, além de diagnóstico mais claro nos registros de rede.
- **Compatibilidade aprimorada no LG webOS 3.5 / 3.x:**
  - Ajustado o payload enviado ao `AcbAPI_setMediaVideoData` em TVs **LG webOS 3.x** (removendo campos exclusivos do webOS 4+ em conteúdo SDR) com fallback automático caso o display recuse o formato, evitando tela preta com som em reprodução de vídeos normais.
- **Reprodução mais estável na Samsung Tizen e Android TV:**
  - Reprodução direta de fluxos HLS no player nativo do Samsung Tizen (`.tpk`) quando não há cabeçalhos personalizados extras, evitando dessincronia de áudio/vídeo em transmissões ao vivo;
  - Melhorias no proxy local (`mkvfix`: uso de `poll()`, suporte a `.mp4` e retomada via Range em quedas de rede), maior tolerância a oscilações no Tizen 4/5, controle de primeiro quadro, aviso único de reconexão e aprimoramentos de leitura paralela/reconexão no Android TV.
- **Filtros rápidos persistentes de fontes na TV:**
  - Adicionados filtros rápidos na tela de fontes com salvamento automático das preferências entre sessões.
- **Agenda esportiva, relógio automático e catálogos:**
  - Capacidade da aba *Jogos de hoje* ampliada para até `260` eventos com correções no leitor de eventos da ESPN/F1;
  - Calibração automática de relógio contra servidores confiáveis para evitar erros em TVs com data/hora desajustadas e tradução do catálogo *"Featured"* do Cinemeta para **"Destaques"**.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

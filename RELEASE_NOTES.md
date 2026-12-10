## 📺 BestCine TV v1.1.25 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.25)
- **Aba TV — `Recém assistidos` (10 últimos canais):**
  - Nova categoria fixa logo abaixo de **★ Favoritos** na barra lateral do guia (com ícone de relógio e contador) e filtro equivalente na barra superior do modo clássico/retrato.
  - Registra automaticamente os **10 últimos canais assistidos** em ordem do mais recente primeiro (pelo guia, *Jogos de hoje*, busca, zap `CH+/CH-` ou número digitado), salvo localmente por perfil.
- **Reprodução automática de trailers nos cards da Home:**
  - Corrigida a falha intermitente em que alguns títulos não iniciavam o trailer automático ao parar sobre o card: ampliação do limite de buscas simultâneas com fila pendente, remoção do cache negativo de 12h quando o título ainda não possui ano carregado e espera estendida limitada enquanto a busca do trailer ainda está em andamento.
- **Alinhamento da faixa de destaque no modal de Fontes:**
  - Corrigido o transbordamento visual da faixa amarela (`REPRODUZINDO AGORA • MELHOR PARA ESTA TV 720P · SDR`) para além da borda direita do cartão, garantindo truncamento limpo dentro dos limites do cartão em qualquer idioma ou resolução.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

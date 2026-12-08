## 📺 BestCine TV v1.1.22 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.22)
- **Novo motor P2P embutido `nuvio-engine 0.1.7` (arquivos por peça + estabilidade em Smart TVs):**
  - **Correção definitiva das quedas após ~2 minutos no P2P** em TVs Samsung Tizen e demais aparelhos cujo sistema de arquivos não suporta `FALLOC_FL_PUNCH_HOLE`: o motor agora detecta automaticamente e alterna para **arquivos individuais por peça** descartados ao vivo via `unlink()`, mantendo o cache controlado dentro do limite de disco e consumo de RAM em ~16 MB.
  - Ativo em **Samsung Tizen 6.0 / 6.5–7.0 / 8.0–9.0**, **LG webOS 3+** e **Android TV / Google TV / Fire TV**, trazendo também `urgent-hedge`, `top-priority-first`, maior limite de peers no perfil `BALANCED`, re-anúncio DHT e controle de backpressure no servidor loopback HTTP.
  - **Nota para Samsung Tizen 6+:** para ativar o novo motor `0.1.7`, recomenda-se instalar o pacote `.tpk` completo desta versão (a compatibilidade no `dlopen` com pacotes anteriores foi mantida).
  - Encerramento imediato do pipeline de vídeo quando a vigia interrompe o motor P2P (evitando tentativas prolongadas de reconexão em porta encerrada) e ajustes de tolerância/parada no player Tizen `.tpk`.
- **Ordem padrão das fontes (Ordem do Addon + destaque no topo):**
  - A lista de fontes agora segue por padrão a **ordem original dos addons**, mantendo a opção **“MELHOR PARA ESTA TV”** fixada na primeira posição (com migração automática para instalações atualizadas).
- **Filtros rápidos de fontes por título:**
  - Os filtros rápidos nas Smart TVs agora são lembrados individualmente para cada filme ou série.
- **Logos e artes priorizando Português do Brasil (`pt-BR`) no TMDB:**
  - Priorização correta de artes regionais `BR` acima de `PT` para exibir títulos e logotipos em Português do Brasil.
- **Memória de legendas em séries (`tmdb:`):**
  - Corrigida a persistência da preferência de legenda entre episódios de séries identificadas por `tmdb:`.
- **Guia “Jogos de Hoje” aprimorado:**
  - Varredura EPG ampliada e filtragem exibindo apenas partidas com canais disponíveis para reprodução.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

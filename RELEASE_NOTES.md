## 📺 BestCine TV v1.1.28 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.28)
- **Aba `Party` (Sessão em Grupo) mais fluida e sem piscadas nas Smart TVs:**
  - Corrigida a alternância visual do estado vazio durante atualizações automáticas: o texto *Carregando salas públicas...* agora aparece apenas na carga inicial, e as atualizações em segundo plano ocorrem de forma 100% silenciosa sem alterar o botão *Atualizar* nem piscar o card.
  - **Atualização automática mais econômica:** intervalo de atualização silenciosa ajustado para **45 segundos** apenas enquanto a tela `Party` está aberta (com limite automático após ~10 minutos sem interação, mantendo o botão *Atualizar* disponível no controle remoto).
  - **Visual refinado no estado vazio:** card redesenhado com ícone circular em destaque e instruções mais claras para criar ou entrar em salas públicas e privadas.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

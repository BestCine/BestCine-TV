## 📺 BestCine TV v1.1.19 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.19)
- **Aba "Jogos de hoje" com múltiplos esportes por categoria:**
  - Agenda esportiva do dia na Guia de TV ao Vivo ampliada com barra de filtros sempre visível e contagem por modalidade: **Todos**, **⚽ Futebol**, **🏀 Basquete**, **🎾 Tênis**, **🏈 Futebol Am.**, **🏎️ Fórmula 1** e **🥊 UFC / MMA**;
  - Navegação completa pelo controle remoto (D-pad) e ponteiro, limite ampliado para até `180` eventos diários e ordenação inteligente por status (*Ao vivo* → *Próximos* → *Encerrados*).
- **Continuar assistindo: próximo episódio futuro e contagem regressiva em dias:**
  - Ao concluir um episódio de uma série em andamento, *Continuar assistindo* passa a exibir automaticamente o próximo episódio mesmo antes de ele estrear (respeitando o ajuste **"Mostrar não exibidos"**), funcionando tanto com **Trakt / Simkl / Conta Nuvio** quanto com o histórico local do **BestCine**;
  - Os selos e o destaque agora mostram **`Estreia hoje`**, **`Estreia amanhã`** e **`Estreia em X dias`** *(para estreias em até 7 dias)*, além da data de lançamento acima desse prazo.
- **Encerramento completo da reprodução ao voltar para a grade de canais:**
  - Quando a interface de TV está em paisagem sem janela de preview ativa, voltar do player para a grade encerra completamente o áudio e o vídeo em vez de manter a reprodução em segundo plano.
- **Card de atualização mais limpo:**
  - Limpeza automática de links Markdown e marcações de citação ao exibir as novidades de versão diretamente na TV.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

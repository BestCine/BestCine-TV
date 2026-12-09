## 📺 BestCine TV v1.1.24 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.24)
- **Correção de tela preta com áudio em filmes widescreen/4:3 na LG webOS 3.x (ex.: webOS 3.5):**
  - Em TVs LG com **webOS 3.x**, filmes com proporção diferente de 16:9 no modo **Original** (como 2.39:1 `1920x800` ou 4:3) agora delegam o enquadramento ao `AcbAPI_setDisplayWindow` em tela cheia (`fullScreen=1`) quando não há recorte de zoom, evitando que `AcbAPI_setCustomDisplayWindow` apague o plano de vídeo mantendo apenas o som.
  - Corrigida também a limpeza de cache de recorte ao voltar do modo **Zoom** para **Original**.
- **Pesquisa na Biblioteca:**
  - Novo botão **Buscar** na aba **Biblioteca** (Salvos / Coleção) para filtrar filmes e séries favoritados pelo teclado da TV (sem sensibilidade a acentos ou maiúsculas).
- **Sugestões automáticas na Pesquisa:**
  - Nova faixa **Sugestões** navegável pelo controle remoto (D-pad) combinando histórico recente, catálogo local e sugestões do TMDB enquanto digita.
  - Clicar em um item de **Buscas recentes** abre os resultados diretamente sem exibir sugestões desnecessárias.
- **Tradução de comentários do Trakt:**
  - Ao abrir comentários do Trakt na tela de detalhes, pressionar **OK** alterna entre **Traduzir para PT-BR** e **Ver original**, com cache em memória.
- **Sincronização de Canais Favoritos na conta:**
  - Os canais favoritos do guia de TV agora sincronizam automaticamente em segundo plano com a sua conta BestCine em formato compatível com o aplicativo **BestCine** de PC e celular.
- **Melhoria nos Jogos de hoje:**
  - Ao abrir um canal diretamente por um card de transmissão em **Jogos de hoje**, o guia passa a focar o canal no seu grupo correspondente, mantendo a navegação por **CH+ / CH-** consistente.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

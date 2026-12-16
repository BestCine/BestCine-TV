## 📺 BestCine TV v1.1.29 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.29)
- **Sincronização Nativa pela Conta BestCine:**
  - Sincronização automática de perfis, *Continuar assistindo*, *Assistidos*, *Biblioteca*, *Coleções* e *Canais Favoritos/Recentes* diretamente pela conta BestCine, integrada ao PC, celular e portal da conta.
- **Perfis, Avatar Google e Modo Infantil Sincronizados:**
  - O **Perfil Principal** na Smart TV agora exibe o avatar da conta Google.
  - Perfis com **Modo Infantil / Controle Parental** configurados no PC, celular ou site chegam já prontos na Smart TV com classificação etária máxima e restrições de conteúdo aplicadas automaticamente.
  - Canais favoritos e recém-assistidos de TV ao vivo passam a ser separados por perfil e sincronizados na nuvem.
- **Ordem de Canais Alinhada:**
  - Categorias e canais de TV ao vivo ordenados alfabeticamente (A–Z) de forma idêntica ao BestCine no Windows e Android.
- **Watch Party — Conexão, Chat e Multi-Perfil:**
  - Corrigido o status *"Reconectando..."* / *"Offline"*, falha de TLS e inversão de balões de mensagem no chat da sala.
  - Adicionado suporte completo a **Espaço**, maiúsculas e sinais no teclado do chat da TV, corrigida a remoção de espaços ao enviar mensagens pelo recurso *"Digitar pelo celular"* e atualizado o cabeçalho do teclado remoto para **BESTCINE TV**.
  - Suporte a **Watch Party Multi-Perfil** enviando o perfil ativo da TV (com proteção contra entrada em salas públicas para perfis infantis).
- **Descoberta em Português (PT-BR):**
  - Corrigida a priorização do idioma português na listagem de episódios e metadados.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt** e **Simkl** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

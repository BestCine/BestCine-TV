## 📺 BestCine TV v1.1.26 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.26)
- **Temporadas de séries e animes alinhadas ao BestCine (Cinemeta):**
  - Removida a fonte antiga de catálogo que agrupava múltiplas temporadas de animes em uma única Temporada 1 (como *Tokyo Revengers*, *Solo Leveling*, *Jujutsu Kaisen*, *One Piece* e *Attack on Titan*), alinhando a divisão de temporadas e episódios ao padrão do **BestCine** de PC e Celular.
  - Adicionado mapeamento absoluto de episódios para preservar títulos e sinopses em português, avaliações e *Skip Intro* também nas temporadas seguintes.
  - Chave de cache atualizada automaticamente para renovar metadados antigos e opção obsoleta de busca removida dos Ajustes.
- **Sincronização de `Recém assistidos` na aba TV entre dispositivos:**
  - Os **10 últimos canais de TV assistidos** agora sincronizam automaticamente pela sua conta entre Smart TVs, PC e Celular, mantendo o último canal aberto no topo sem um aparelho sobrescrever o histórico do outro (com proteção contra troca rápida de canais).
- **Guia *Jogos de hoje* aprimorado e com categorias dinâmicas:**
  - Nova categoria **Vôlei** e cobertura ampliada de partidas e eventos esportivos ao vivo, com carregamento dinâmico das pílulas de esportes e fallback automático.
  - Reconhecimento de grade/EPG ampliado para canais de esportes e streaming (`Disney+`, `Paramount+`, `Prime Video`, `Max` e `Apple TV+`).
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

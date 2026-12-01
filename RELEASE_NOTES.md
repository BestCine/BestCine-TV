## 📺 BestCine TV v1.1.17 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.17)
- **Sincronização de perfis com a Conta Nuvio na Smart TV:**
  - Perfis (com nome, avatar e proteção por PIN) agora sincronizam automaticamente com a **Conta Nuvio** ao conectar, ao abrir o aplicativo e ao acessar **Trocar de perfil** no menu lateral;
  - Suporte completo a avatares oficiais da Conta Nuvio e avatares por URL (`avatar_url`) vindos do PC e do celular;
  - Ao desconectar a Conta Nuvio, o aplicativo restaura de forma limpa o perfil padrão local sem manter travas de PIN antigas;
  - Respeito ao perfil ativo e à opção de compartilhar catálogos do perfil principal (`uses_primary_addons`).
- **Correção da persistência e seleção das fileiras da Tela Inicial (Home):**
  - Corrigido o salvamento das fileiras escolhidas na Tela Inicial (incluindo gravação imediata no Samsung Tizen `.wgt`), impedindo que voltem sozinhas para *"Fora da Home"*;
  - Corrigida a reaparição de fileiras desmarcadas ou não selecionadas vindas de snapshots/cache anteriores;
  - Os serviços de *Catálogos de Streaming (Brasil)* agora iniciam desmarcados por padrão para você ativar apenas os que desejar, e acionar qualquer item filho liga automaticamente a opção principal correspondente.
- **Carregamento rápido e prioridade dos Catálogos BestCine / Streaming:**
  - Corrigida a ordenação de carregamento da Tela Inicial para que os catálogos nativos (*Lançamentos*, *Sessão do Momento*, *Duração* e *Streaming Brasil*) carreguem imediatamente na primeira rodada sem ficarem presos atrás de catálogos externos nem serem cortados pelo limite de fileiras;
  - Corrigido o ciclo de sincronização que removia temporariamente essas fileiras da Tela Inicial ao atualizar a lista de addons.
- **Correção do filtro por gênero em catálogos e coleções:**
  - Na primeira página (`skip == 0`), as consultas com filtro de gênero passaram a enviar apenas `genre=<gênero>` (sem `&skip=0`), corrigindo catálogos compatíveis com Stremio que retornavam vazio ao filtrar por gênero na TV.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

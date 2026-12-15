## 📺 BestCine TV v1.1.27 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.27)
- **Novo sistema de Sessão em Grupo (Watch Party) nativo para Smart TVs:**
  - 100% compatível com o ecossistema BestCine (PC, celular e Smart TVs sincronizados na mesma sala).
  - **Nova aba `Party` no menu lateral** (entre *Guia TV* e *Busca*): grade de salas públicas ativas com filtros (*Todas*, *TV ao vivo*, *Filmes e Séries*), entrada por código de 6 caracteres via teclado da TV e atalho rápido para voltar à sala ativa.
  - **Botão `Party` nos players de Filmes/Séries e TV ao vivo** abrindo a **gaveta lateral direita** navegável pelo controle remoto (D-pad):
    - **Vídeo redimensionado lado a lado sem sobreposição:** ao abrir a gaveta, o vídeo se ajusta proporcionalmente à esquerda sem cortes e sem faixa sobre a imagem; ao fechar com *Voltar*, retorna instantaneamente para tela cheia sem recarregar.
    - Criação de salas **Privadas ou Públicas** (com aviso de privacidade), código em 6 blocos grandes, lista de participantes (com remoção pelo anfitrião), alternância de sala pública/privada, controle exclusivo do anfitrião, botão *Sincronizar* e *Mudar sala para este vídeo*.
    - **Chat otimizado para controle remoto:** histórico em tempo real + 5 respostas rápidas em 1 clique (*Boa!*, *Pausa aí!*, *Voltei!*, *Hahaha*, *Bora!*) e teclado nativo com suporte a UTF-8/acentos.
    - **Overlay discreto durante a reprodução:** indicador compacto no canto superior direito com participantes e mensagens não lidas, além de avisos temporários no topo.
  - **Sincronização automática completa:** acompanha trocas de canal ao vivo, filme ou episódio do anfitrião, seleciona automaticamente a fonte compatível do anfitrião sem abrir seletor manual para convidados, aplica trava de pausa/busca para convidados e conta com reconexão automática e mensagens amigáveis em português.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

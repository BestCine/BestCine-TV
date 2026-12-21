## 📺 BestCine TV v1.1.33 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.33)
- **Sincronização na nuvem de Catálogos Inteligentes e limite de fileiras da TV:**
  - Ative ou desative Catálogos Inteligentes (Lançamentos, Sessão do Momento, Sazonal, Duração e Plataformas de Streaming BR) e ajuste o limite de fileiras da Smart TV pelo painel web ou diretamente pela TV — tudo sincronizado automaticamente entre os dispositivos da conta.
- **Sincronização da ordem da Tela Inicial:**
  - A ordem personalizada das fileiras configurada no painel web ou no app de PC/celular agora sincroniza automaticamente com a Smart TV, preservando o estilo dos cards e o limite de fileiras da TV.
- **Personalização de Menus e Categorias da TV ao Vivo:**
  - Nova opção para reordenar os itens do menu lateral, definir a aba inicial ao abrir o aplicativo por perfil, reordenar categorias da TV ao Vivo e exibir canais favoritos primeiro na aba *Todos*.
- **Correção visual na grade da TV ao Vivo:**
  - Corrigida a sobreposição do contador de canais (`X canais`) atrás do título **TV ao Vivo** no cabeçalho da barra lateral esquerda.
- **Ajuste de texto nas opções de P2P:**
  - Mensagem corrigida nas configurações avançadas para indicar claramente quando a reprodução usa o motor P2P nativo da TV ou um servidor P2P externo.
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões da conta **BestCine**, **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

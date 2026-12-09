## 📺 BestCine TV v1.1.23 — Smart TVs (LG webOS, Samsung Tizen e Android TV / Google TV / Fire TV)

Aplicativo cliente de mídia open-source em **C / SDL2 / OpenGL ES 2** para Smart TVs (60 FPS), configurável pelo usuário e baseado no projeto **[iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy)** sob licença **GPL-3.0**.

### 🌐 Portal Oficial de Downloads
👉 **https://bestcine.github.io**

### ✨ Novidades, Melhorias e Correções desta versão (v1.1.23)
- **Correção definitiva do erro “Sem Conexão” ao entrar em perfis com senha (PIN) em Smart TVs:**
  - Corrigido o truncamento do cabeçalho de autenticação JWT (`cabAut` ampliado de 1300 para 3100 bytes) nas requisições de verificação de PIN e consultas à nuvem, que fazia TVs Samsung Tizen, LG webOS e Android TV falharem na validação de perfis protegidos por senha.
  - Aprimorada a renovação automática de token de sessão (`sessao_rpc`) com verificação thread-safe e retentativa automática após renovação tanto em HTTP `401` quanto em `403`.
  - Leitura precisa da resposta JSON da verificação de PIN (`unlocked` e `retry_after_seconds`), com mensagens claras na tela quando a Conta Nuvio estiver desconectada ou quando houver bloqueio temporário por excesso de tentativas.
  - Adicionado cache local seguro com hash SHA-256 com sal para perfis já validados na TV (permitindo destravar mesmo em oscilações momentâneas de rede, sempre limpo automaticamente em caso de PIN incorreto online ou ao sair da conta).
- **Persistência de login após atualizações:**
  - Mantida a persistência das sessões de **Trakt**, **Simkl** e **Conta Nuvio** após atualizações em Android TV, Fire TV, LG webOS e Samsung Tizen.

### 📦 Como instalar
- **LG webOS (Homebrew Channel):** adicione `https://github.com/BestCine/BestCine-TV/releases/latest/download/repo.json` ou instale o `.ipk` abaixo *(use a versão `highcache` apenas em TVs com 2 GB+ de RAM)*.
- **Samsung Tizen (Apps2Samsung):** escolha o `.tpk` da geração da sua TV (`Tpk40` 2018–2020 / Tizen 4.0–5.5, `Tpk60` 2021 / Tizen 6.0, `Tpk65` 2022–2023 / Tizen 6.5–7.0, `Tpk` 2024+ / Tizen 8.0–9.0) ou o `.wgt` (Tizen 5.5+).
- **Android TV / Google TV / Fire TV / Mi Box:** instale o APK universal (`arm64-v8a` + `armeabi-v7a`, com motor P2P nativo incluso).

> **Créditos (GPL-3.0):** Baseado nos projetos open-source [iqui27/nuvio-native-legacy](https://github.com/iqui27/nuvio-native-legacy) e [NuvioMedia](https://github.com/Tapframe).

# OBS COE Studio & Multistream Plugin (`obs-coe-multistream` v1.4.1)

Plugin nativo em **C++17 + Qt6** (Licença MIT) para **OBS Studio 30–33+** desenvolvido como parte do ecossistema **COE Streamers**.

> **Filosofia do Plugin:** aproveitar o que o OBS Studio já faz com excelência (medidores VU de 60 FPS, faders nativos, painéis de Cenas e Fontes) e incrementar o que falta para quem faz live ao vivo.

## O que a `v1.4.1` entrega dentro do seu OBS

1. **COE Áudio Integrado Direto no Mixer de Áudio Nativo do OBS (`MixerDock`)**:
   - Sem segundo mixer concorrente e sem perder os medidores VU de 60 FPS do OBS!
   - Barra compacta acoplada ao topo do Mixer nativo com **1-Clique `✨ Voz Limpa & -1 dB`** (aplica RNNoise IA, Noise Gate, Compressor Broadcast e Limitador `-1 dB` diretamente nos microfones e saídas que você já usa no OBS).
   - Gaveta **`Gravação / VOD ▾`** para escolher em 1 clique quais canais saem ou não no vídeo salvo da live (`Faixa 2 VOD` configurada automaticamente no perfil do OBS para evitar bloqueios de música/DMCA), além do botão **`+ Canal Música`**.
2. **Dock `COE Studio` com Visual Broadcast OS (3 Abas em Cápsula)**:
   - **`Transmissão`**: Título e Jogo da Live + Multistream simultâneo (Twitch, YouTube, Kick, TikTok Celular 9:16 e RTMP) reaproveitando o encoder principal do OBS (**0% de peso extra no PC**) com atualização de bitrate *in-place* em tempo real.
   - **`Multichat`**: pílulas rápidas (`Todos Juntos`, `Twitch`, `YouTube`, `Kick`, `Pix`) exibindo todos os chats unificados e alertas de Pix com Susto em tempo real.
   - **`Estúdio`**: placar de público total somado entre plataformas, saúde da transmissão e automação em 1 clique para montar as cenas **`Pré Live` → `Live` → `Encerramento`** já conectadas aos seus Overlays COE.
3. **100% WinHTTP Nativo no Windows (Zero Erro de TLS / OpenSSL)**:
   - Auto-updater 1-clique e stream SSE/HTTPS usam a pilha TLS 1.2/1.3 nativa do Windows (`winhttp.lib`), funcionando sem depender de DLLs OpenSSL externas no Qt6 do OBS.
4. **Padrão Unificado Oficial do OBS Studio 33+**:
   - Instala em `C:\ProgramData\obs-studio\plugins\obs-coe-multistream\` (sem avisos de pasta legada).

## Instalação 1-Clique (Windows x64)

Baixe e execute **`COE-Multistream-Setup-v1.4.1.exe`** na aba [**Releases**](https://github.com/marcelomatz/obs-coe-multistream/releases/latest) — ou, se você já tem a `v1.3.1+` instalada no OBS, basta clicar em **`Atualizações`** no rodapé do painel **COE** dentro do próprio OBS!

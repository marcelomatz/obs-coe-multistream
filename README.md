# OBS COE Multistream Plugin (`obs-coe-multistream`)

Pacote isolado e pronto para distribuição separada do plugin nativo em **C++17** para **OBS Studio 30+**. Permite transmitir simultaneamente para múltiplas plataformas (**Twitch, YouTube Live, Kick, TikTok e RTMP customizado**) direto do OBS com **setup independente por plataforma** (resolução, FPS, bitrate, encoder e faixa de áudio VOD).

## Arquitetura & Segurança C++17

- **RAII total (`ObsHandle<T, ReleaseFn>` + `BfreeDeleter`)**: todo `obs_data_t`, `obs_data_array_t`, `obs_service_t`, `obs_output_t`, `obs_encoder_t` e string `bfree` é liberado automaticamente em qualquer retorno antecipado — **zero memory leaks**.
- **Sem dangling pointers**: ao reutilizar encoders da transmissão principal (`inherit`), adquire referência explícita via `obs_encoder_get_ref()` e libera no teardown.
- **Sem deadlocks**: `mutex_` protege apenas snapshots em memória e nunca fica bloqueado durante `obs_output_start`, `obs_output_stop` ou `obs_output_release`.
- **Shutdown determinístico**: `MultistreamManager::Shutdown()` é chamado em `OBS_FRONTEND_EVENT_EXIT` e `obs_module_unload()` (evitando crash-on-exit em destrutores estáticos após descarga do `libobs`).
- **Sanitização estrita**: `SafeStr()` contra ponteiros nulos, dimensões sempre pares (`width & ~1`, `height & ~1`), validação de esquema `rtmp://`/`rtmps://`, limite máximo de 32 destinos e fallback automático para `obs_x264` se o encoder GPU não estiver disponível.

## Instalação 1-Clique (Windows)

- **Via Instalador `.exe` (Inno Setup):** execute `COE-Multistream-Setup-v1.0.0.exe` — detecta a pasta do OBS pelo Registro, fecha o OBS se necessário e instala `obs-coe-multistream.dll` em `obs-plugins\64bit\`.
- **Via Script 1-Clique do Painel (`/painel/multistream`):** clique em **Instalar Plugin OBS (1 Clique)** para baixar o pacote pronto (`Install-COE-Multistream.ps1` + `.dll` quando compilada em `dist/`).

## Compilação Local (Windows x64)

```powershell
cmake -S packages/obs-multistream-plugin -B build/obs-plugin -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:/obs-sdk" `
  -DOBS_WEBSOCKET_INCLUDE_DIR="C:/obs-sdk/include"
cmake --build build/obs-plugin --config Release
```

Para gerar o instalador `.exe` 1-clique com Inno Setup:

```powershell
Copy-Item build/obs-plugin/Release/obs-coe-multistream.dll packages/obs-multistream-plugin/dist/obs-coe-multistream.dll -Force
iscc packages/obs-multistream-plugin/installer/coe-multistream.iss
```

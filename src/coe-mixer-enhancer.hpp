#pragma once

#include <obs.h>

#include <QFrame>
#include <QPointer>
#include <QTimer>

#include <string>
#include <utility>
#include <vector>

class QDockWidget;
class QLabel;
class QPushButton;
class QVBoxLayout;
class QWidget;

namespace coe {

/**
 * CoeMixerEnhancer — Integra o COE Audio diretamente EM CIMA do Mixer de Áudio nativo do OBS!
 *
 * Filosofia:
 * - Preserva 100% dos medidores VU de 60 FPS, faders dB, botões de mute e menu de engrenagem
 *   originais do OBS Studio (sem criar um segundo mixer concorrente).
 * - Injeta uma barra compacta Broadcast OS no topo do QDockWidget nativo do Mixer ("mixerDock"):
 *   1. Botão 1-Clique "Voz Limpa & Sem DMCA": aplica RNNoise IA + Gate + Compressor + Limitador -1 dB
 *      diretamente nos microfones/saídas reais que o usuário JÁ USA no OBS (canais globais 1..6 e
 *      fontes ativas) e ativa a Faixa 2 de VOD no perfil do OBS.
 *   2. Gaveta rápida "Canais & Gravação": permite ligar/desligar [Anti-Estouro -1 dB] e
 *      [Na Gravação: SIM / NÃO] (Faixa 2 VOD) de qualquer fonte do mixer em 1 clique, sem precisar
 *      abrir a janela escondida de "Propriedades de Áudio Avançadas" do OBS, além de criar um
 *      canal opcional de Música separado caso o streamer ainda não tenha.
 * - Desacoplamento limpo e seguro em DetachFromObsMixer() durante obs_module_unload().
 */
class CoeMixerEnhancer : public QFrame {
  Q_OBJECT

public:
  explicit CoeMixerEnhancer(QWidget *parent = nullptr);
  ~CoeMixerEnhancer() override;

  /**
   * Localiza o QDockWidget do Mixer de Áudio nativo do OBS (independente de idioma)
   * e acopla esta barra no topo do layout interno do mixer.
   */
  bool AttachToObsNativeMixer();

  /**
   * Remove esta barra do layout do Mixer nativo do OBS antes do unload do plugin.
   */
  void DetachFromObsNativeMixer();

  /**
   * Traz o Mixer de Áudio nativo do OBS para frente / visível e abre a gaveta COE Audio.
   */
  void RevealObsNativeMixer(bool expandDrawer = true);

  /**
   * Aplica proteção Broadcast (-1 dB + Voz Limpa IA nos microfones existentes + Faixa 2 VOD).
   */
  void ApplyBroadcastVoiceAndVodProtection(bool showSummaryToast = true);

public slots:
  void ScheduleRefreshChannels();

private slots:
  void OnBoostAudioClicked();
  void OnToggleDrawerClicked();
  void OnAddMusicChannelClicked();
  void RefreshChannelsDrawer();

private:
  static QDockWidget *FindObsNativeMixerDock();
  static void ConnectObsSignals(CoeMixerEnhancer *self);
  static void DisconnectObsSignals(CoeMixerEnhancer *self);
  static void OnObsSignal(void *param, calldata_t *cd);

  static void EnsureFilter(
      obs_source_t *source, const char *filterId, const char *filterName,
      const std::vector<std::pair<std::string, double>> &doubleParams = {},
      const std::vector<std::pair<std::string, std::string>> &strParams = {});
  static void RemoveFilterIfExists(obs_source_t *source, const char *filterName);
  static bool EnableObsProfileVodTrack2();
  static bool IsMicrophoneInputSource(obs_source_t *source);

  QPointer<QDockWidget> attachedDock_;
  bool signalsConnected_ = false;
  bool drawerExpanded_ = false;

  QLabel *statusPillLabel_ = nullptr;
  QPushButton *boostBtn_ = nullptr;
  QPushButton *drawerToggleBtn_ = nullptr;

  QWidget *drawerWidget_ = nullptr;
  QVBoxLayout *channelsListLayout_ = nullptr;
  QLabel *vodProfileHintLabel_ = nullptr;

  QTimer *debounceTimer_ = nullptr;
};

} // namespace coe

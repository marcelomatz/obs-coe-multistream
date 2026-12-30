#pragma once

#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

class QLabel;

namespace coe {

/**
 * Painel nativo "COE Audio" (inspirado no MM MatzMixer / mtzAudio):
 * - Setup 1-clique de canais broadcast no OBS (Microfone, Game/Desktop, Música fora do VOD)
 * - Cadeia DSP nativa libobs (RNNoise IA, Gate, Compressor, Limitador -1 dB)
 * - Roteamento de Faixa 1 (Live) vs Faixa 2 (VOD sem DMCA) por canal
 * - Controle de volume (dB) e Mute em tempo real
 * Pode ser usado como aba no Dock principal ou destacado em "Painéis -> COE Audio".
 */
class CoeAudioPanel : public QWidget {
  Q_OBJECT

public:
  explicit CoeAudioPanel(QWidget *parent = nullptr);
  ~CoeAudioPanel() override = default;

public slots:
  void RefreshMixer();

private slots:
  void OnSetupBroadcastAudioClicked();

private:
  void EnsureFilter(void *obsSourcePtr, const char *filterId, const char *filterName,
                    const std::vector<std::pair<std::string, double>> &doubleParams = {},
                    const std::vector<std::pair<std::string, std::string>> &strParams = {});

  QLabel *statusLabel_ = nullptr;
  QWidget *channelsContainer_ = nullptr;
  QVBoxLayout *channelsLayout_ = nullptr;
  QTimer *refreshTimer_ = nullptr;
};

} // namespace coe

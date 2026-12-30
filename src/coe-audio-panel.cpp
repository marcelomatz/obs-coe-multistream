#include "coe-audio-panel.hpp"

#include <obs.h>
#include <obs-frontend-api.h>
#include <obs-module.h>
#include <media-io/audio-math.h>

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace coe {

namespace {

struct AudioChannelInfo {
  std::string name;
  float volumeDb = 0.0f;
  bool muted = false;
  uint32_t mixers = 0;
  bool hasLimiter = false;
};

bool EnumAudioSourcesCallback(void *param, obs_source_t *source) {
  auto *list = static_cast<std::vector<AudioChannelInfo> *>(param);
  if (!source) return true;

  const uint32_t flags = obs_source_get_output_flags(source);
  if ((flags & OBS_SOURCE_AUDIO) == 0) return true;

  const char *rawName = obs_source_get_name(source);
  if (!rawName || !*rawName) return true;

  AudioChannelInfo info;
  info.name = rawName;
  const float mul = obs_source_get_volume(source);
  info.volumeDb = mul <= 0.0001f ? -60.0f : std::clamp(mul_to_db(mul), -60.0f, 0.0f);
  info.muted = obs_source_muted(source);
  info.mixers = obs_source_get_audio_mixers(source);

  obs_source_t *lim = obs_source_get_filter_by_name(source, "COE Limitador -1dB");
  if (lim) {
    info.hasLimiter = true;
    obs_source_release(lim);
  }

  list->push_back(std::move(info));
  return true;
}

obs_source_t *EnsureAudioSourceInCurrentScene(const char *sourceId, const char *sourceName) {
  obs_source_t *existing = obs_get_source_by_name(sourceName);
  if (existing) return existing;

  obs_data_t *settings = obs_data_create();
  obs_data_set_string(settings, "device_id", "default");
  obs_source_t *created = obs_source_create(sourceId, sourceName, settings, nullptr);
  obs_data_release(settings);
  if (!created) return nullptr;

  obs_source_t *sceneSrc = obs_frontend_get_current_scene();
  if (sceneSrc) {
    obs_scene_t *scene = obs_scene_from_source(sceneSrc);
    if (scene) {
      obs_scene_add(scene, created);
    }
    obs_source_release(sceneSrc);
  }
  return created;
}

} // namespace

CoeAudioPanel::CoeAudioPanel(QWidget *parent) : QWidget(parent) {
  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(8);

  // Cabeçalho COE Audio
  auto *header = new QHBoxLayout();
  auto *title = new QLabel("<b>COE Audio • Mixer Broadcast</b>", this);
  statusLabel_ = new QLabel("Faixa 1: Live • Faixa 2: VOD", this);
  statusLabel_->setStyleSheet("color: #34d399; font-size: 10px; font-weight: bold;");
  header->addWidget(title);
  header->addStretch(1);
  header->addWidget(statusLabel_);
  root->addLayout(header);

  // Barra de ação 1-clique
  auto *actions = new QHBoxLayout();
  actions->setSpacing(6);

  auto *setupBtn = new QPushButton("Setup Áudio Broadcast (-1 dB + VOD)", this);
  setupBtn->setStyleSheet(
      "QPushButton { background: #10b981; color: #051b14; font-weight: bold; border-radius: 6px; padding: 6px 10px; font-size: 11px; }"
      "QPushButton:hover { background: #34d399; }");
  connect(setupBtn, &QPushButton::clicked, this, &CoeAudioPanel::OnSetupBroadcastAudioClicked);

  auto *refreshBtn = new QPushButton("Atualizar", this);
  refreshBtn->setStyleSheet(
      "QPushButton { background: #334155; color: #e2e8f0; border-radius: 6px; padding: 6px 8px; font-size: 11px; }");
  connect(refreshBtn, &QPushButton::clicked, this, &CoeAudioPanel::RefreshMixer);

  actions->addWidget(setupBtn, 1);
  actions->addWidget(refreshBtn);
  root->addLayout(actions);

  // Lista rolável de canais de áudio do OBS
  auto *scroll = new QScrollArea(this);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);

  channelsContainer_ = new QWidget(scroll);
  channelsLayout_ = new QVBoxLayout(channelsContainer_);
  channelsLayout_->setContentsMargins(0, 0, 0, 0);
  channelsLayout_->setSpacing(7);
  channelsLayout_->addStretch(1);

  scroll->setWidget(channelsContainer_);
  root->addWidget(scroll, 1);

  // Dica estilo mtzAudio
  auto *tip = new QLabel(
      "Dica: desmarque 'VOD' na música para evitar DMCA nas gravações. Destaque via Painéis -> COE Audio.",
      this);
  tip->setWordWrap(true);
  tip->setStyleSheet("color: #64748b; font-size: 10px;");
  root->addWidget(tip);

  refreshTimer_ = new QTimer(this);
  refreshTimer_->setInterval(4000);
  connect(refreshTimer_, &QTimer::timeout, this, &CoeAudioPanel::RefreshMixer);
  refreshTimer_->start();

  RefreshMixer();
}

void CoeAudioPanel::EnsureFilter(
    void *obsSourcePtr, const char *filterId, const char *filterName,
    const std::vector<std::pair<std::string, double>> &doubleParams,
    const std::vector<std::pair<std::string, std::string>> &strParams) {
  auto *source = static_cast<obs_source_t *>(obsSourcePtr);
  if (!source) return;

  obs_source_t *existing = obs_source_get_filter_by_name(source, filterName);
  if (existing) {
    obs_source_release(existing);
    return;
  }

  obs_data_t *settings = obs_data_create();
  for (const auto &kv : doubleParams) {
    obs_data_set_double(settings, kv.first.c_str(), kv.second);
  }
  for (const auto &kv : strParams) {
    obs_data_set_string(settings, kv.first.c_str(), kv.second.c_str());
  }

  obs_source_t *filter = obs_source_create_private(filterId, filterName, settings);
  obs_data_release(settings);
  if (filter) {
    obs_source_filter_add(source, filter);
    obs_source_release(filter);
  }
}

void CoeAudioPanel::OnSetupBroadcastAudioClicked() {
  // 1. COE • Microfone (Faixas 1 Live + 2 VOD + 3 Isolado) + RNNoise + Gate + Comp + Limitador -1dB
  obs_source_t *mic =
      EnsureAudioSourceInCurrentScene("wasapi_input_capture", "COE • Microfone");
  if (mic) {
    obs_source_set_audio_mixers(mic, 0x07); // Faixas 1, 2, 3
    obs_source_set_volume(mic, db_to_mul(-2.0f));
    EnsureFilter(mic, "noise_suppress_filter_v2", "COE RNNoise IA", {}, {{"method", "rnnoise"}});
    EnsureFilter(mic, "noise_gate_filter", "COE Noise Gate",
                 {{"close_threshold", -42.0}, {"open_threshold", -32.0}});
    EnsureFilter(mic, "compressor_filter", "COE Compressor Broadcast",
                 {{"ratio", 4.0}, {"threshold", -18.0}, {"attack_time", 6.0}, {"release_time", 60.0}, {"output_gain", 2.0}});
    EnsureFilter(mic, "limiter_filter", "COE Limitador -1dB",
                 {{"threshold", -1.0}, {"release_time", 60.0}});
    obs_source_release(mic);
  }

  // 2. COE • Game / Desktop (Faixas 1 Live + 2 VOD + 4 Isolado) + Limitador -1dB
  obs_source_t *desktop =
      EnsureAudioSourceInCurrentScene("wasapi_output_capture", "COE • Game / Desktop");
  if (desktop) {
    obs_source_set_audio_mixers(desktop, 0x0B); // Faixas 1, 2, 4
    obs_source_set_volume(desktop, db_to_mul(-6.0f));
    EnsureFilter(desktop, "limiter_filter", "COE Limitador -1dB",
                 {{"threshold", -1.0}, {"release_time", 60.0}});
    obs_source_release(desktop);
  }

  // 3. COE • Música (Fora do VOD: Faixas 1 Live + 5 Isolado — SEM Faixa 2 VOD!)
  obs_source_t *music =
      EnsureAudioSourceInCurrentScene("wasapi_output_capture", "COE • Música (Fora do VOD)");
  if (music) {
    obs_source_set_audio_mixers(music, 0x11); // Faixas 1 e 5 (sem Faixa 2!)
    obs_source_set_volume(music, db_to_mul(-14.0f));
    EnsureFilter(music, "limiter_filter", "COE Limitador -1dB",
                 {{"threshold", -1.0}, {"release_time", 60.0}});
    obs_source_release(music);
  }

  blog(LOG_INFO,
       "[coe-multistream] COE Audio Broadcast configurado (RNNoise + Gate + Comp + Limitador -1 dB + Faixa 2 VOD).");
  RefreshMixer();
  QMessageBox::information(
      this, "COE Audio — Broadcast Pronto",
      "Canais 'COE • Microfone', 'COE • Game / Desktop' e 'COE • Música (Fora do VOD)' "
      "configurados com proteção Limitador -1 dB e roteamento de Faixa 2 VOD sem DMCA!");
}

void CoeAudioPanel::RefreshMixer() {
  std::vector<AudioChannelInfo> channels;
  obs_enum_sources(EnumAudioSourcesCallback, &channels);

  while (channelsLayout_->count() > 0) {
    QLayoutItem *item = channelsLayout_->takeAt(0);
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }

  if (channels.empty()) {
    auto *empty = new QLabel(
        "Nenhum canal de áudio encontrado no OBS.\nClique em 'Setup Áudio Broadcast' acima para criar tudo em 1 clique.",
        channelsContainer_);
    empty->setWordWrap(true);
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet(
        "color: #94a3b8; font-size: 11px; padding: 16px; border: 1px dashed #334155; border-radius: 8px;");
    channelsLayout_->addWidget(empty);
    channelsLayout_->addStretch(1);
    return;
  }

  for (const auto &ch : channels) {
    auto *card = new QFrame(channelsContainer_);
    card->setStyleSheet(
        ch.muted ? "QFrame { background: rgba(244, 63, 94, 0.08); border: 1px solid #9f1239; border-radius: 8px; }"
                 : "QFrame { background: rgba(30, 41, 59, 0.55); border: 1px solid #334155; border-radius: 8px; }");
    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(8, 7, 8, 7);
    cl->setSpacing(5);

    auto *top = new QHBoxLayout();
    auto *nameLbl = new QLabel(
        QString("<b>%1</b>%2")
            .arg(QString::fromStdString(ch.name).toHtmlEscaped(),
                 ch.hasLimiter ? " <span style='color:#34d399;font-size:9px;'>[-1dB]</span>" : ""),
        card);
    nameLbl->setStyleSheet("border: none; background: transparent; font-size: 11px;");

    auto *dbLbl = new QLabel(QString("%1 dB").arg(static_cast<int>(std::round(ch.volumeDb))), card);
    dbLbl->setStyleSheet("border: none; background: transparent; color: #94a3b8; font-size: 10px;");
    top->addWidget(nameLbl, 1);
    top->addWidget(dbLbl);
    cl->addLayout(top);

    // Slider de volume dB + botão Mute
    auto *sliderRow = new QHBoxLayout();
    auto *slider = new QSlider(Qt::Horizontal, card);
    slider->setRange(-60, 0);
    slider->setValue(static_cast<int>(std::round(ch.volumeDb)));

    const std::string srcName = ch.name;
    connect(slider, &QSlider::valueChanged, this, [srcName, dbLbl](int val) {
      dbLbl->setText(QString("%1 dB").arg(val));
      obs_source_t *src = obs_get_source_by_name(srcName.c_str());
      if (src) {
        obs_source_set_volume(src, val <= -60 ? 0.0f : db_to_mul(static_cast<float>(val)));
        obs_source_release(src);
      }
    });

    auto *muteBtn = new QPushButton(ch.muted ? "Mutado" : "Som", card);
    muteBtn->setMaximumWidth(62);
    muteBtn->setStyleSheet(
        ch.muted ? "QPushButton { background: #ef4444; color: white; font-weight: bold; border-radius: 4px; padding: 3px 6px; font-size: 10px; }"
                 : "QPushButton { background: #334155; color: #e2e8f0; border-radius: 4px; padding: 3px 6px; font-size: 10px; }");
    connect(muteBtn, &QPushButton::clicked, this, [this, srcName]() {
      obs_source_t *src = obs_get_source_by_name(srcName.c_str());
      if (src) {
        obs_source_set_muted(src, !obs_source_muted(src));
        obs_source_release(src);
      }
      RefreshMixer();
    });

    sliderRow->addWidget(slider, 1);
    sliderRow->addWidget(muteBtn);
    cl->addLayout(sliderRow);

    // Roteamento rápido Live (Faixa 1) vs VOD (Faixa 2)
    auto *tracksRow = new QHBoxLayout();
    auto *liveChk = new QCheckBox("Live (F1)", card);
    liveChk->setChecked((ch.mixers & (1u << 0)) != 0);
    liveChk->setStyleSheet("font-size: 10px; color: #cbd5e1;");
    connect(liveChk, &QCheckBox::toggled, this, [srcName](bool on) {
      obs_source_t *src = obs_get_source_by_name(srcName.c_str());
      if (src) {
        uint32_t m = obs_source_get_audio_mixers(src);
        m = on ? (m | (1u << 0)) : (m & ~(1u << 0));
        obs_source_set_audio_mixers(src, m);
        obs_source_release(src);
      }
    });

    auto *vodChk = new QCheckBox("VOD (F2)", card);
    vodChk->setChecked((ch.mixers & (1u << 1)) != 0);
    vodChk->setStyleSheet("font-size: 10px; color: #cbd5e1;");
    connect(vodChk, &QCheckBox::toggled, this, [srcName](bool on) {
      obs_source_t *src = obs_get_source_by_name(srcName.c_str());
      if (src) {
        uint32_t m = obs_source_get_audio_mixers(src);
        m = on ? (m | (1u << 1)) : (m & ~(1u << 1));
        obs_source_set_audio_mixers(src, m);
        obs_source_release(src);
      }
    });

    tracksRow->addWidget(liveChk);
    tracksRow->addWidget(vodChk);
    tracksRow->addStretch(1);
    cl->addLayout(tracksRow);

    channelsLayout_->addWidget(card);
  }

  channelsLayout_->addStretch(1);
}

} // namespace coe

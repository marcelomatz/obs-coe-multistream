#include "coe-mixer-enhancer.hpp"
#include "coe-style.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <media-io/audio-math.h>
#include <util/config-file.h>

#include <QBoxLayout>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMetaObject>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace coe {

namespace {

constexpr const char *kFilterLimiter = "COE Limitador -1dB";
constexpr const char *kFilterRnnoise = "COE RNNoise IA";
constexpr const char *kFilterGate = "COE Noise Gate";
constexpr const char *kFilterCompressor = "COE Compressor Broadcast";

struct MixerChannelSnapshot {
  std::string name;
  bool isMic = false;
  bool hasLimiter = false;
  bool hasVoiceClean = false;
  bool onLiveTrack1 = true;
  bool onVodTrack2 = true;
};

void CollectSourceIfAudio(obs_source_t *src, std::unordered_set<std::string> &seen,
                          std::vector<MixerChannelSnapshot> &out) {
  if (!src) return;
  if ((obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) == 0) return;

  // Respeita a flag oficial "Ocultar no Mixer" do próprio OBS Studio (sem usar API depreciada)
  if (obs_data_t *priv = obs_source_get_private_settings(src)) {
    const bool hiddenInMixer = obs_data_get_bool(priv, "mixer_hidden");
    obs_data_release(priv);
    if (hiddenInMixer) return;
  }

  const char *rawName = obs_source_get_name(src);
  if (!rawName || !*rawName) return;
  std::string name(rawName);
  if (!seen.insert(name).second) return;

  const char *id = obs_source_get_id(src);
  const std::string typeId = id ? id : "";
  const bool isMic = typeId.find("input") != std::string::npos;

  const uint32_t mixers = obs_source_get_audio_mixers(src);

  bool hasLim = false;
  if (obs_source_t *f = obs_source_get_filter_by_name(src, kFilterLimiter)) {
    hasLim = true;
    obs_source_release(f);
  }
  bool hasClean = false;
  if (obs_source_t *f = obs_source_get_filter_by_name(src, kFilterRnnoise)) {
    hasClean = true;
    obs_source_release(f);
  }

  MixerChannelSnapshot snap;
  snap.name = std::move(name);
  snap.isMic = isMic;
  snap.hasLimiter = hasLim;
  snap.hasVoiceClean = hasClean;
  snap.onLiveTrack1 = (mixers & (1u << 0)) != 0;
  snap.onVodTrack2 = (mixers & (1u << 1)) != 0;
  out.push_back(std::move(snap));
}

struct SceneAudioCollector {
  std::unordered_set<std::string> *seen = nullptr;
  std::vector<MixerChannelSnapshot> *out = nullptr;
};

bool CollectSceneItemAudioCb(obs_scene_t *, obs_sceneitem_t *item, void *param) {
  auto *ctx = static_cast<SceneAudioCollector *>(param);
  if (!item || !ctx) return true;
  obs_source_t *src = obs_sceneitem_get_source(item);
  if (!src) return true;

  if (obs_sceneitem_is_group(item)) {
    obs_sceneitem_group_enum_items(item, CollectSceneItemAudioCb, param);
  } else {
    CollectSourceIfAudio(src, *ctx->seen, *ctx->out);
  }
  return true;
}

std::vector<MixerChannelSnapshot> SnapshotActiveObsMixerChannels() {
  std::vector<MixerChannelSnapshot> list;
  std::unordered_set<std::string> seen;

  // 1. Canais globais do OBS (Desktop Audio 1/2, Mic/Aux 1..4 -> canais 1..6 do libobs)
  for (uint32_t ch = 1; ch <= 6; ++ch) {
    obs_source_t *globalSrc = obs_get_output_source(ch);
    if (globalSrc) {
      CollectSourceIfAudio(globalSrc, seen, list);
      obs_source_release(globalSrc);
    }
  }

  // 2. Fontes com áudio presentes na cena ativa (exatamente como o Mixer nativo do OBS exibe!)
  obs_source_t *curSceneSrc = obs_frontend_get_current_scene();
  if (curSceneSrc) {
    obs_scene_t *scene = obs_scene_from_source(curSceneSrc);
    if (scene) {
      SceneAudioCollector ctx{&seen, &list};
      obs_scene_enum_items(scene, CollectSceneItemAudioCb, &ctx);
    }
    obs_source_release(curSceneSrc);
  }

  return list;
}

} // namespace

CoeMixerEnhancer::CoeMixerEnhancer(QWidget *parent) : QFrame(parent) {
  setObjectName(QStringLiteral("coeNativeMixerBar"));
  setStyleSheet(style::NativeMixerBarStyleSheet());

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(8, 6, 8, 6);
  root->setSpacing(6);

  // Linha compacta sempre visível no topo do Mixer de Áudio do OBS
  auto *topRow = new QHBoxLayout();
  topRow->setContentsMargins(0, 0, 0, 0);
  topRow->setSpacing(6);

  auto *badge = new QLabel(
      QStringLiteral("<span style='color:#22d3ee; font-weight:800;'>● COE Áudio</span>"), this);
  badge->setStyleSheet(QStringLiteral("font-size: 11px; background: transparent; border: none;"));

  statusPillLabel_ = new QLabel(QStringLiteral("Integrado ao Mixer"), this);
  statusPillLabel_->setStyleSheet(
      QStringLiteral("color: #9198bf; font-size: 10px; background: transparent; border: none;"));

  boostBtn_ = new QPushButton(QStringLiteral("✨ Voz Limpa & -1 dB"), this);
  boostBtn_->setObjectName(QStringLiteral("coeMixerBoostBtn"));
  boostBtn_->setToolTip(QStringLiteral(
      "Aplica redução de ruído por IA (RNNoise), Compressor e Limitador -1 dB nos canais atuais do OBS "
      "e ativa a separação de gravação (VOD sem música)."));
  connect(boostBtn_, &QPushButton::clicked, this, &CoeMixerEnhancer::OnBoostAudioClicked);

  drawerToggleBtn_ = new QPushButton(QStringLiteral("Gravação / VOD ▾"), this);
  drawerToggleBtn_->setObjectName(QStringLiteral("coeMixerDrawerBtn"));
  drawerToggleBtn_->setToolTip(QStringLiteral(
      "Escolher em 1 clique quais canais do Mixer saem ou não no vídeo gravado (evita direitos autorais de música)."));
  connect(drawerToggleBtn_, &QPushButton::clicked, this, &CoeMixerEnhancer::OnToggleDrawerClicked);

  topRow->addWidget(badge);
  topRow->addWidget(statusPillLabel_, 1);
  topRow->addWidget(boostBtn_);
  topRow->addWidget(drawerToggleBtn_);
  root->addLayout(topRow);

  // Gaveta retrátil de controle rápido por canal (sem sliders redundantes!)
  drawerWidget_ = new QWidget(this);
  drawerWidget_->setVisible(false);
  auto *dl = new QVBoxLayout(drawerWidget_);
  dl->setContentsMargins(0, 4, 0, 2);
  dl->setSpacing(5);

  auto *drawerHeader = new QHBoxLayout();
  vodProfileHintLabel_ = new QLabel(
      QStringLiteral("Escolha o que entra no vídeo salvo da live (use os volumes abaixo normalmente no OBS):"),
      drawerWidget_);
  vodProfileHintLabel_->setWordWrap(true);
  vodProfileHintLabel_->setStyleSheet(
      QStringLiteral("color: #b7bddc; font-size: 10px; background: transparent; border: none;"));

  auto *addMusicBtn = new QPushButton(QStringLiteral("+ Canal Música"), drawerWidget_);
  addMusicBtn->setObjectName(QStringLiteral("coeMixerDrawerBtn"));
  addMusicBtn->setToolTip(QStringLiteral(
      "Cria uma fonte 'Música (Só Ao Vivo)' na cena atual já configurada para tocar na live e NÃO sair na gravação."));
  connect(addMusicBtn, &QPushButton::clicked, this, &CoeMixerEnhancer::OnAddMusicChannelClicked);

  drawerHeader->addWidget(vodProfileHintLabel_, 1);
  drawerHeader->addWidget(addMusicBtn);
  dl->addLayout(drawerHeader);

  channelsListLayout_ = new QVBoxLayout();
  channelsListLayout_->setContentsMargins(0, 0, 0, 0);
  channelsListLayout_->setSpacing(4);
  dl->addLayout(channelsListLayout_);

  root->addWidget(drawerWidget_);

  debounceTimer_ = new QTimer(this);
  debounceTimer_->setSingleShot(true);
  debounceTimer_->setInterval(180);
  connect(debounceTimer_, &QTimer::timeout, this, &CoeMixerEnhancer::RefreshChannelsDrawer);
}

CoeMixerEnhancer::~CoeMixerEnhancer() {
  DisconnectObsSignals(this);
}

QDockWidget *CoeMixerEnhancer::FindObsNativeMixerDock() {
  auto *mainWin = static_cast<QMainWindow *>(obs_frontend_get_main_window());
  if (!mainWin) return nullptr;

  // 1ª tentativa: nome canônico no código-fonte oficial do OBS Studio 28–33+ ("mixerDock")
  if (auto *byExact = mainWin->findChild<QDockWidget *>(QStringLiteral("mixerDock"))) {
    return byExact;
  }

  // 2ª tentativa (fallback independente de idioma): procura QDockWidget que contenha VolControl / AudioMixer
  const auto docks = mainWin->findChildren<QDockWidget *>();
  for (QDockWidget *dock : docks) {
    if (!dock) continue;
    const QString objName = dock->objectName().toLower();
    if (objName.contains(QStringLiteral("mixer")) && !objName.contains(QStringLiteral("coe"))) {
      return dock;
    }
    const auto children = dock->findChildren<QWidget *>();
    for (QWidget *w : children) {
      if (!w || !w->metaObject()) continue;
      const char *cls = w->metaObject()->className();
      if (cls && (std::strstr(cls, "VolControl") != nullptr ||
                  std::strstr(cls, "AudioMixer") != nullptr)) {
        return dock;
      }
    }
  }
  return nullptr;
}

bool CoeMixerEnhancer::AttachToObsNativeMixer() {
  QDockWidget *mixerDock = FindObsNativeMixerDock();
  if (!mixerDock || !mixerDock->widget()) {
    blog(LOG_WARNING,
         "[coe-multistream] Mixer nativo do OBS não localizado ainda; barra COE Audio ficará em espera.");
    return false;
  }

  QWidget *contents = mixerDock->widget();
  QLayout *existingLayout = contents->layout();
  auto *boxLayout = qobject_cast<QBoxLayout *>(existingLayout);
  if (!boxLayout) {
    blog(LOG_WARNING,
         "[coe-multistream] Layout do Mixer nativo do OBS não é QBoxLayout; pulando acoplamento direto.");
    return false;
  }

  attachedDock_ = mixerDock;
  setParent(contents);
  boxLayout->insertWidget(0, this);
  show();

  ConnectObsSignals(this);
  RefreshChannelsDrawer();
  blog(LOG_INFO,
       "[coe-multistream] COE Audio acoplado com sucesso ao Mixer de Áudio nativo do OBS (%s).",
       mixerDock->objectName().toUtf8().constData());
  return true;
}

void CoeMixerEnhancer::DetachFromObsNativeMixer() {
  DisconnectObsSignals(this);
  if (debounceTimer_) debounceTimer_->stop();

  if (parentWidget() && parentWidget()->layout()) {
    parentWidget()->layout()->removeWidget(this);
  }
  hide();
  setParent(nullptr);
  attachedDock_ = nullptr;
}

void CoeMixerEnhancer::RevealObsNativeMixer(bool expandDrawer) {
  if (!attachedDock_) {
    AttachToObsNativeMixer();
  }
  if (attachedDock_) {
    attachedDock_->setVisible(true);
    attachedDock_->raise();
  }
  if (expandDrawer && !drawerExpanded_) {
    OnToggleDrawerClicked();
  } else {
    RefreshChannelsDrawer();
  }
}

void CoeMixerEnhancer::ConnectObsSignals(CoeMixerEnhancer *self) {
  if (!self || self->signalsConnected_) return;
  signal_handler_t *sh = obs_get_signal_handler();
  if (!sh) return;
  signal_handler_connect(sh, "source_create", &CoeMixerEnhancer::OnObsSignal, self);
  signal_handler_connect(sh, "source_destroy", &CoeMixerEnhancer::OnObsSignal, self);
  signal_handler_connect(sh, "source_rename", &CoeMixerEnhancer::OnObsSignal, self);
  self->signalsConnected_ = true;
}

void CoeMixerEnhancer::DisconnectObsSignals(CoeMixerEnhancer *self) {
  if (!self || !self->signalsConnected_) return;
  signal_handler_t *sh = obs_get_signal_handler();
  if (sh) {
    signal_handler_disconnect(sh, "source_create", &CoeMixerEnhancer::OnObsSignal, self);
    signal_handler_disconnect(sh, "source_destroy", &CoeMixerEnhancer::OnObsSignal, self);
    signal_handler_disconnect(sh, "source_rename", &CoeMixerEnhancer::OnObsSignal, self);
  }
  self->signalsConnected_ = false;
}

void CoeMixerEnhancer::OnObsSignal(void *param, calldata_t *) {
  auto *self = static_cast<CoeMixerEnhancer *>(param);
  if (!self) return;
  QMetaObject::invokeMethod(self, "ScheduleRefreshChannels", Qt::QueuedConnection);
}

void CoeMixerEnhancer::ScheduleRefreshChannels() {
  if (debounceTimer_) debounceTimer_->start();
}

void CoeMixerEnhancer::EnsureFilter(
    obs_source_t *source, const char *filterId, const char *filterName,
    const std::vector<std::pair<std::string, double>> &doubleParams,
    const std::vector<std::pair<std::string, std::string>> &strParams) {
  if (!source) return;
  if (obs_source_t *existing = obs_source_get_filter_by_name(source, filterName)) {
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

void CoeMixerEnhancer::RemoveFilterIfExists(obs_source_t *source, const char *filterName) {
  if (!source) return;
  if (obs_source_t *existing = obs_source_get_filter_by_name(source, filterName)) {
    obs_source_filter_remove(source, existing);
    obs_source_release(existing);
  }
}

bool CoeMixerEnhancer::IsMicrophoneInputSource(obs_source_t *source) {
  if (!source) return false;
  const char *id = obs_source_get_id(source);
  return id && std::strstr(id, "input") != nullptr;
}

bool CoeMixerEnhancer::EnableObsProfileVodTrack2() {
  config_t *cfg = obs_frontend_get_profile_config();
  if (!cfg) return false;

  // Ativa Faixa de VOD da Twitch/Gravação = Faixa 2 tanto em modo Simples quanto Avançado
  config_set_bool(cfg, "SimpleOutput", "VodTrackEnabled", true);
  config_set_bool(cfg, "AdvOut", "VodTrackEnabled", true);
  config_set_uint(cfg, "AdvOut", "VodTrackIndex", 2);
  config_save_safe(cfg, "tmp", nullptr);
  return true;
}

void CoeMixerEnhancer::ApplyBroadcastVoiceAndVodProtection(bool showSummaryToast) {
  auto channels = SnapshotActiveObsMixerChannels();

  // Caso o OBS esteja totalmente zerado (sem Mic/Desktop global configurado ainda), habilita os padrões do OBS!
  if (channels.empty()) {
    obs_source_t *defDesktop =
        obs_source_create("wasapi_output_capture", "Áudio do Desktop", nullptr, nullptr);
    if (defDesktop) {
      obs_set_output_source(1, defDesktop);
      obs_source_release(defDesktop);
    }
    obs_source_t *defMic =
        obs_source_create("wasapi_input_capture", "Mic/Aux", nullptr, nullptr);
    if (defMic) {
      obs_set_output_source(3, defMic);
      obs_source_release(defMic);
    }
    channels = SnapshotActiveObsMixerChannels();
  }

  int micsProtected = 0;
  int outputsProtected = 0;

  for (const auto &ch : channels) {
    obs_source_t *src = obs_get_source_by_name(ch.name.c_str());
    if (!src) continue;

    if (IsMicrophoneInputSource(src)) {
      EnsureFilter(src, "noise_suppress_filter_v2", kFilterRnnoise, {}, {{"method", "rnnoise"}});
      EnsureFilter(src, "noise_gate_filter", kFilterGate,
                   {{"close_threshold", -42.0}, {"open_threshold", -32.0}});
      EnsureFilter(src, "compressor_filter", kFilterCompressor,
                   {{"ratio", 4.0},
                    {"threshold", -18.0},
                    {"attack_time", 6.0},
                    {"release_time", 60.0},
                    {"output_gain", 2.0}});
      EnsureFilter(src, "limiter_filter", kFilterLimiter,
                   {{"threshold", -1.0}, {"release_time", 60.0}});
      ++micsProtected;
    } else {
      EnsureFilter(src, "limiter_filter", kFilterLimiter,
                   {{"threshold", -1.0}, {"release_time", 60.0}});
      ++outputsProtected;

      // Se o nome do canal já indica música/spotify, tira automaticamente da Faixa 2 (VOD)
      const QString lower = QString::fromStdString(ch.name).toLower();
      if (lower.contains(QStringLiteral("música")) || lower.contains(QStringLiteral("musica")) ||
          lower.contains(QStringLiteral("music")) || lower.contains(QStringLiteral("spotify"))) {
        uint32_t m = obs_source_get_audio_mixers(src);
        m |= (1u << 0);  // Ao vivo: SIM
        m &= ~(1u << 1); // Gravação VOD: NÃO
        obs_source_set_audio_mixers(src, m);
      }
    }

    obs_source_release(src);
  }

  EnableObsProfileVodTrack2();
  RefreshChannelsDrawer();

  blog(LOG_INFO,
       "[coe-multistream] COE Audio aplicado sobre o Mixer nativo do OBS (%d mic(s), %d saída(s), Faixa 2 VOD ativa).",
       micsProtected, outputsProtected);

  if (showSummaryToast) {
    QMessageBox::information(
        this, QStringLiteral("COE Áudio • Mixer do OBS Turbinado"),
        QStringLiteral(
            "Pronto! Aplicamos proteção direto nos canais do seu Mixer do OBS:\n\n"
            "• %1 microfone(s) com Voz Limpa IA (remove ruído de fundo) + Anti-Estouro (-1 dB)\n"
            "• %2 canal(is) de jogo/sistema com teto de segurança (-1 dB)\n"
            "• Gravação inteligente (Faixa 2 VOD) ativada no perfil do OBS!\n\n"
            "Use 'Gravação / VOD ▾' aqui no topo do Mixer para marcar qual canal de música NÃO deve ir para o vídeo salvo.")
            .arg(micsProtected)
            .arg(outputsProtected));
  }
}

void CoeMixerEnhancer::OnBoostAudioClicked() {
  ApplyBroadcastVoiceAndVodProtection(true);
}

void CoeMixerEnhancer::OnToggleDrawerClicked() {
  drawerExpanded_ = !drawerExpanded_;
  drawerWidget_->setVisible(drawerExpanded_);
  drawerToggleBtn_->setText(drawerExpanded_ ? QStringLiteral("Gravação / VOD ▴")
                                            : QStringLiteral("Gravação / VOD ▾"));
  if (drawerExpanded_) {
    RefreshChannelsDrawer();
  }
}

void CoeMixerEnhancer::OnAddMusicChannelClicked() {
  const char *musicName = "Música (Só Ao Vivo • Sem VOD)";
  obs_source_t *src = obs_get_source_by_name(musicName);
  if (!src) {
    // Tenta captura de áudio de aplicativo do Windows 10/11 (Spotify/Browser isolado), com fallback para saída padrão
    const char *inputId = obs_get_latest_input_type_id("wasapi_process_output_capture")
                              ? "wasapi_process_output_capture"
                              : "wasapi_output_capture";
    obs_data_t *settings = obs_data_create();
    src = obs_source_create(inputId, musicName, settings, nullptr);
    obs_data_release(settings);
  }

  if (src) {
    // Faixa 1 (Ao vivo) ligada, Faixa 2 (Gravação VOD) DESLIGADA!
    obs_source_set_audio_mixers(src, (1u << 0) | (1u << 4));
    obs_source_set_volume(src, db_to_mul(-12.0f));
    EnsureFilter(src, "limiter_filter", kFilterLimiter,
                 {{"threshold", -1.0}, {"release_time", 60.0}});

    obs_source_t *curSceneSrc = obs_frontend_get_current_scene();
    if (curSceneSrc) {
      obs_scene_t *scene = obs_scene_from_source(curSceneSrc);
      if (scene && !obs_scene_find_source(scene, musicName)) {
        obs_scene_add(scene, src);
      }
      obs_source_release(curSceneSrc);
    }

    EnableObsProfileVodTrack2();
    // Abre propriedades nativas do OBS para o usuário escolher a janela do Spotify/YouTube!
    obs_frontend_open_source_properties(src);
    obs_source_release(src);
  }

  RefreshChannelsDrawer();
}

void CoeMixerEnhancer::RefreshChannelsDrawer() {
  const auto channels = SnapshotActiveObsMixerChannels();

  int protectedCount = 0;
  int mutedFromVodCount = 0;
  for (const auto &ch : channels) {
    if (ch.hasLimiter) ++protectedCount;
    if (!ch.onVodTrack2) ++mutedFromVodCount;
  }

  if (channels.empty()) {
    statusPillLabel_->setText(QStringLiteral("Sem canais ativos"));
    statusPillLabel_->setStyleSheet(
        QStringLiteral("color: #6d749c; font-size: 10px; background: transparent; border: none;"));
  } else if (protectedCount == static_cast<int>(channels.size())) {
    statusPillLabel_->setText(
        mutedFromVodCount > 0
            ? QStringLiteral("✓ -1 dB ativo • %1 fora do VOD").arg(mutedFromVodCount)
            : QStringLiteral("✓ Proteção -1 dB ativa (%1)").arg(protectedCount));
    statusPillLabel_->setStyleSheet(
        QStringLiteral("color: #34d399; font-size: 10px; font-weight: 700; background: transparent; border: none;"));
  } else {
    statusPillLabel_->setText(
        QStringLiteral("%1/%2 com proteção -1 dB").arg(protectedCount).arg(channels.size()));
    statusPillLabel_->setStyleSheet(
        QStringLiteral("color: #b7bddc; font-size: 10px; background: transparent; border: none;"));
  }

  if (!drawerExpanded_) return;

  while (channelsListLayout_->count() > 0) {
    QLayoutItem *it = channelsListLayout_->takeAt(0);
    if (it->widget()) it->widget()->deleteLater();
    delete it;
  }

  if (channels.empty()) {
    auto *empty = new QLabel(
        QStringLiteral("Nenhum canal no Mixer ainda. Clique em '✨ Voz Limpa & -1 dB' para preparar tudo."),
        drawerWidget_);
    empty->setWordWrap(true);
    empty->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 10px; padding: 4px;"));
    channelsListLayout_->addWidget(empty);
    return;
  }

  for (const auto &ch : channels) {
    auto *row = new QFrame(drawerWidget_);
    row->setObjectName(QStringLiteral("coeMixerChannelRow"));
    auto *rl = new QHBoxLayout(row);
    rl->setContentsMargins(7, 4, 7, 4);
    rl->setSpacing(5);

    const QString icon = ch.isMic ? QStringLiteral("🎙️") : QStringLiteral("🔊");
    auto *nameLbl = new QLabel(
        QStringLiteral("%1 <b>%2</b>")
            .arg(icon, QString::fromStdString(ch.name).toHtmlEscaped()),
        row);
    nameLbl->setStyleSheet(
        QStringLiteral("color: #e9ebf8; font-size: 10px; background: transparent; border: none;"));

    const std::string srcName = ch.name;
    const bool isMic = ch.isMic;
    const bool hasProtection = isMic ? (ch.hasVoiceClean && ch.hasLimiter) : ch.hasLimiter;

    auto *protBtn = new QPushButton(
        hasProtection ? (isMic ? QStringLiteral("✓ Voz IA -1dB") : QStringLiteral("✓ -1 dB"))
                      : (isMic ? QStringLiteral("Ativar Voz IA") : QStringLiteral("Ativar -1 dB")),
        row);
    protBtn->setCursor(Qt::PointingHandCursor);
    protBtn->setStyleSheet(
        hasProtection
            ? QStringLiteral("QPushButton { background: rgba(16,185,129,0.20); color: #6ee7b7; border: 1px solid rgba(16,185,129,0.55); border-radius: 5px; padding: 2px 6px; font-size: 9px; font-weight: 700; }")
            : QStringLiteral("QPushButton { background: #181d38; color: #9198bf; border: 1px solid #2e355a; border-radius: 5px; padding: 2px 6px; font-size: 9px; font-weight: 600; }"));
    connect(protBtn, &QPushButton::clicked, this, [this, srcName, isMic, hasProtection]() {
      obs_source_t *src = obs_get_source_by_name(srcName.c_str());
      if (src) {
        if (hasProtection) {
          RemoveFilterIfExists(src, kFilterLimiter);
          if (isMic) {
            RemoveFilterIfExists(src, kFilterRnnoise);
            RemoveFilterIfExists(src, kFilterGate);
            RemoveFilterIfExists(src, kFilterCompressor);
          }
        } else {
          if (isMic) {
            EnsureFilter(src, "noise_suppress_filter_v2", kFilterRnnoise, {}, {{"method", "rnnoise"}});
            EnsureFilter(src, "noise_gate_filter", kFilterGate,
                         {{"close_threshold", -42.0}, {"open_threshold", -32.0}});
            EnsureFilter(src, "compressor_filter", kFilterCompressor,
                         {{"ratio", 4.0},
                          {"threshold", -18.0},
                          {"attack_time", 6.0},
                          {"release_time", 60.0},
                          {"output_gain", 2.0}});
          }
          EnsureFilter(src, "limiter_filter", kFilterLimiter,
                       {{"threshold", -1.0}, {"release_time", 60.0}});
        }
        obs_source_release(src);
      }
      RefreshChannelsDrawer();
    });

    const bool onVod = ch.onVodTrack2;
    auto *vodBtn = new QPushButton(
        onVod ? QStringLiteral("Na Gravação: SIM") : QStringLiteral("Só Ao Vivo (Sem VOD)"),
        row);
    vodBtn->setCursor(Qt::PointingHandCursor);
    vodBtn->setToolTip(QStringLiteral(
        "Clique para escolher se este som fica salvo no vídeo da live (SIM) ou toca só ao vivo para evitar bloqueio por música (Sem VOD)."));
    vodBtn->setStyleSheet(
        onVod
            ? QStringLiteral("QPushButton { background: rgba(108,109,245,0.20); color: #c6cbff; border: 1px solid rgba(108,109,245,0.50); border-radius: 5px; padding: 2px 7px; font-size: 9px; font-weight: 700; }")
            : QStringLiteral("QPushButton { background: rgba(245,158,11,0.20); color: #fde68a; border: 1px solid rgba(245,158,11,0.55); border-radius: 5px; padding: 2px 7px; font-size: 9px; font-weight: 800; }"));
    connect(vodBtn, &QPushButton::clicked, this, [this, srcName, onVod]() {
      obs_source_t *src = obs_get_source_by_name(srcName.c_str());
      if (src) {
        uint32_t m = obs_source_get_audio_mixers(src);
        m |= (1u << 0); // Garante Faixa 1 (Ao Vivo) sempre ativa
        m = onVod ? (m & ~(1u << 1)) : (m | (1u << 1));
        obs_source_set_audio_mixers(src, m);
        obs_source_release(src);
        EnableObsProfileVodTrack2();
      }
      RefreshChannelsDrawer();
    });

    rl->addWidget(nameLbl, 1);
    rl->addWidget(protBtn);
    rl->addWidget(vodBtn);
    channelsListLayout_->addWidget(row);
  }
}

} // namespace coe

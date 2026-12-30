#include "multistream-dock.hpp"
#include "coe-audio-panel.hpp"
#include "coe-scenes-panel.hpp"
#include "plugin-updater.hpp"

#include <obs.h>
#include <obs-frontend-api.h>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTabWidget>
#include <QTextBrowser>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <unordered_map>

namespace coe {

namespace {

struct PlatformPreset {
  const char *key;
  const char *label;
  const char *rtmpUrl;
  int defaultBitrate;
  const char *accentHex;
};

constexpr PlatformPreset kPresets[] = {
    {"twitch", "Twitch", "rtmp://live-sao.twitch.tv/app", 6000, "#9146ff"},
    {"youtube", "YouTube Live", "rtmp://a.rtmp.youtube.com/live2", 9000, "#ff2e4c"},
    {"kick", "Kick", "rtmps://fa723fc1b171.global-contribute.live-video.net/app", 6000, "#53fc18"},
    {"tiktok", "TikTok Live", "rtmp://push-rtmp-l11-sg.tiktokcdn.com/stage", 4500, "#22d3ee"},
    {"custom", "RTMP Personalizado", "rtmp://", 6000, "#6c6df5"},
};

const PlatformPreset &FindPreset(const std::string &key) {
  for (const auto &p : kPresets) {
    if (key == p.key) return p;
  }
  return kPresets[4];
}

struct ResolutionOption {
  const char *label;
  int w;
  int h;
};

constexpr ResolutionOption kResolutions[] = {
    {"1920x1080 (Full HD 16:9)", 1920, 1080},
    {"1664x936 (936p Twitch Ideal)", 1664, 936},
    {"1280x720 (HD 16:9)", 1280, 720},
    {"1080x1920 (Vertical 9:16)", 1080, 1920},
    {"720x1280 (Vertical 9:16 HD)", 720, 1280},
};

struct EncoderOption {
  const char *key;
  const char *label;
};

constexpr EncoderOption kEncoders[] = {
    {"inherit", "Herdar do OBS (0% CPU extra)"},
    {"nvenc_h264", "NVIDIA NVENC H.264"},
    {"nvenc_hevc", "NVIDIA NVENC HEVC (YouTube)"},
    {"amf_h264", "AMD AMF H.264"},
    {"qsv_h264", "Intel QuickSync H.264"},
    {"x264", "CPU x264"},
};

QString PlatformBadgeColor(const QString &platform) {
  if (platform == "twitch") return "#9146ff";
  if (platform == "youtube") return "#ff2e4c";
  if (platform == "kick") return "#53fc18";
  if (platform == "pix") return "#10b981";
  return "#6c6df5";
}

QString PlatformShortLabel(const QString &platform) {
  if (platform == "twitch") return "TW";
  if (platform == "youtube") return "YT";
  if (platform == "kick") return "KK";
  if (platform == "pix") return "PIX";
  return "COE";
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// TargetEditorDialog
// ─────────────────────────────────────────────────────────────────────────────

TargetEditorDialog::TargetEditorDialog(const MultistreamTarget *existing, QWidget *parent)
    : QDialog(parent) {
  setWindowTitle(existing ? "Editar Plataforma — COE Multistream"
                          : "Adicionar Plataforma — COE Multistream");
  setMinimumWidth(440);

  targetId_ = existing && !existing->id.empty()
                  ? existing->id
                  : QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();

  auto *root = new QVBoxLayout(this);
  auto *form = new QFormLayout();
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

  platformCombo_ = new QComboBox(this);
  for (const auto &p : kPresets) {
    platformCombo_->addItem(QString::fromUtf8(p.label), QString::fromUtf8(p.key));
  }

  nameEdit_ = new QLineEdit(this);
  nameEdit_->setPlaceholderText("Ex.: YouTube Principal");

  rtmpEdit_ = new QLineEdit(this);
  rtmpEdit_->setPlaceholderText("rtmp://...");

  auto *keyRow = new QHBoxLayout();
  keyEdit_ = new QLineEdit(this);
  keyEdit_->setEchoMode(QLineEdit::Password);
  keyEdit_->setPlaceholderText("Cole sua Stream Key da plataforma");
  auto *eyeBtn = new QPushButton("Mostrar", this);
  eyeBtn->setMaximumWidth(74);
  connect(eyeBtn, &QPushButton::clicked, this, &TargetEditorDialog::OnToggleKeyVisibility);
  keyRow->addWidget(keyEdit_, 1);
  keyRow->addWidget(eyeBtn);

  enabledCheck_ = new QCheckBox("Plataforma ativa", this);
  enabledCheck_->setChecked(true);

  syncCheck_ = new QCheckBox("Iniciar/parar junto com 'Iniciar Transmissão' do OBS", this);
  syncCheck_->setChecked(true);

  customVideoCheck_ = new QCheckBox("Usar encoder / resolução / bitrate próprios", this);
  customVideoCheck_->setChecked(false);

  resolutionCombo_ = new QComboBox(this);
  for (const auto &r : kResolutions) {
    resolutionCombo_->addItem(QString::fromUtf8(r.label));
  }

  fpsCombo_ = new QComboBox(this);
  fpsCombo_->addItem("60 FPS", 60);
  fpsCombo_->addItem("30 FPS", 30);

  bitrateSpin_ = new QSpinBox(this);
  bitrateSpin_->setRange(500, 25000);
  bitrateSpin_->setSingleStep(500);
  bitrateSpin_->setSuffix(" kbps");
  bitrateSpin_->setValue(6000);

  encoderCombo_ = new QComboBox(this);
  for (const auto &e : kEncoders) {
    encoderCombo_->addItem(QString::fromUtf8(e.label), QString::fromUtf8(e.key));
  }

  audioTrackCombo_ = new QComboBox(this);
  audioTrackCombo_->addItem("Faixa 1 (Mix completo ao vivo)", 1);
  audioTrackCombo_->addItem("Faixa 2 (VOD sem música)", 2);
  audioTrackCombo_->addItem("Faixa 3", 3);
  audioTrackCombo_->addItem("Faixa 4", 4);
  audioTrackCombo_->addItem("Faixa 5", 5);
  audioTrackCombo_->addItem("Faixa 6", 6);

  form->addRow("Plataforma:", platformCombo_);
  form->addRow("Nome da saída:", nameEdit_);
  form->addRow("Servidor RTMP:", rtmpEdit_);
  form->addRow("Stream Key:", keyRow);
  form->addRow("", enabledCheck_);
  form->addRow("", syncCheck_);
  form->addRow("", customVideoCheck_);
  form->addRow("Resolução:", resolutionCombo_);
  form->addRow("FPS:", fpsCombo_);
  form->addRow("Bitrate:", bitrateSpin_);
  form->addRow("Encoder:", encoderCombo_);
  form->addRow("Áudio (VOD):", audioTrackCombo_);

  root->addLayout(form);

  auto *buttons =
      new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, Qt::Horizontal, this);
  connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
    const std::string rtmp = rtmpEdit_->text().trimmed().toStdString();
    if (!MultistreamManager::IsValidRtmpUrl(rtmp)) {
      QMessageBox::warning(this, "URL RTMP inválida",
                           "O servidor RTMP precisa começar com rtmp:// ou rtmps://");
      return;
    }
    accept();
  });
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  root->addWidget(buttons);

  if (existing) {
    const int pIdx = platformCombo_->findData(QString::fromStdString(existing->platform));
    if (pIdx >= 0) platformCombo_->setCurrentIndex(pIdx);
    nameEdit_->setText(QString::fromStdString(existing->name));
    rtmpEdit_->setText(QString::fromStdString(existing->rtmpUrl));
    keyEdit_->setText(QString::fromStdString(existing->streamKey));
    enabledCheck_->setChecked(existing->enabled);
    syncCheck_->setChecked(existing->syncWithMainStream);
    customVideoCheck_->setChecked(existing->useCustomVideo);
    for (int i = 0; i < static_cast<int>(std::size(kResolutions)); ++i) {
      if (kResolutions[i].w == existing->width && kResolutions[i].h == existing->height) {
        resolutionCombo_->setCurrentIndex(i);
        break;
      }
    }
    const int fpsIdx = fpsCombo_->findData(existing->fps);
    if (fpsIdx >= 0) fpsCombo_->setCurrentIndex(fpsIdx);
    bitrateSpin_->setValue(existing->bitrateKbps);
    const int encIdx = encoderCombo_->findData(QString::fromStdString(existing->encoder));
    if (encIdx >= 0) encoderCombo_->setCurrentIndex(encIdx);
    const int trkIdx = audioTrackCombo_->findData(existing->audioTrack);
    if (trkIdx >= 0) audioTrackCombo_->setCurrentIndex(trkIdx);
  } else {
    OnPlatformChanged(0);
  }

  connect(platformCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &TargetEditorDialog::OnPlatformChanged);
}

void TargetEditorDialog::OnPlatformChanged(int index) {
  if (index < 0 || index >= static_cast<int>(std::size(kPresets))) return;
  const auto &p = kPresets[index];
  nameEdit_->setText(QString::fromUtf8(p.label));
  rtmpEdit_->setText(QString::fromUtf8(p.rtmpUrl));
  bitrateSpin_->setValue(p.defaultBitrate);
  if (std::string(p.key) == "tiktok") {
    resolutionCombo_->setCurrentIndex(3);
    customVideoCheck_->setChecked(true);
  }
}

void TargetEditorDialog::OnToggleKeyVisibility() {
  keyEdit_->setEchoMode(keyEdit_->echoMode() == QLineEdit::Password ? QLineEdit::Normal
                                                                    : QLineEdit::Password);
}

MultistreamTarget TargetEditorDialog::BuildTarget() const {
  MultistreamTarget t;
  t.id = targetId_;
  t.platform = platformCombo_->currentData().toString().toStdString();
  t.name = nameEdit_->text().trimmed().toStdString();
  t.rtmpUrl = rtmpEdit_->text().trimmed().toStdString();
  t.streamKey = keyEdit_->text().trimmed().toStdString();
  t.enabled = enabledCheck_->isChecked();
  t.syncWithMainStream = syncCheck_->isChecked();
  t.useCustomVideo = customVideoCheck_->isChecked();
  const int resIdx = std::clamp(resolutionCombo_->currentIndex(), 0,
                                static_cast<int>(std::size(kResolutions)) - 1);
  t.width = kResolutions[resIdx].w;
  t.height = kResolutions[resIdx].h;
  t.fps = fpsCombo_->currentData().toInt();
  t.bitrateKbps = bitrateSpin_->value();
  t.encoder = encoderCombo_->currentData().toString().toStdString();
  t.audioTrack = audioTrackCombo_->currentData().toInt();
  t.orientation = (t.height > t.width) ? "vertical" : "landscape";
  return MultistreamManager::SanitizeTarget(std::move(t));
}

// ─────────────────────────────────────────────────────────────────────────────
// MultistreamDock (5 Abas: Transmissão | Multichat | Stats | COE Audio | Cenas)
// ─────────────────────────────────────────────────────────────────────────────

MultistreamDock::MultistreamDock(const QString &pluginVersion, QWidget *parent)
    : QWidget(parent),
      updater_(new PluginUpdater(pluginVersion, this)),
      studioClient_(new CoeStudioClient(this)) {
  setObjectName("coeMultistreamDockWidget");
  setMinimumWidth(310);

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(6);

  // Banner discreto de Auto-Update
  updateBanner_ = new QFrame(this);
  updateBanner_->setVisible(false);
  updateBanner_->setStyleSheet(
      "QFrame { background: rgba(108, 109, 245, 0.16); border: 1px solid #6c6df5; border-radius: 8px; }");
  auto *ubLayout = new QVBoxLayout(updateBanner_);
  ubLayout->setContentsMargins(8, 6, 8, 6);
  ubLayout->setSpacing(4);

  auto *ubRow = new QHBoxLayout();
  updateBannerLabel_ = new QLabel(updateBanner_);
  updateBannerLabel_->setStyleSheet(
      "border: none; background: transparent; color: #e0e7ff; font-size: 11px; font-weight: bold;");
  updateNowBtn_ = new QPushButton("Atualizar", updateBanner_);
  updateNowBtn_->setStyleSheet(
      "QPushButton { background: #10b981; color: #051b14; font-weight: bold; border-radius: 5px; padding: 3px 9px; font-size: 11px; }"
      "QPushButton:hover { background: #34d399; }");
  connect(updateNowBtn_, &QPushButton::clicked, this, &MultistreamDock::OnInstallUpdateClicked);
  ubRow->addWidget(updateBannerLabel_, 1);
  ubRow->addWidget(updateNowBtn_);
  ubLayout->addLayout(ubRow);

  updateProgress_ = new QProgressBar(updateBanner_);
  updateProgress_->setVisible(false);
  updateProgress_->setRange(0, 100);
  updateProgress_->setMaximumHeight(12);
  ubLayout->addWidget(updateProgress_);
  root->addWidget(updateBanner_);

  // Abas principais do COE Studio no OBS
  tabs_ = new QTabWidget(this);
  tabs_->setDocumentMode(true);
  tabs_->addTab(BuildStreamTab(), "Live");
  tabs_->addTab(BuildMultichatTab(), "Chat");
  tabs_->addTab(BuildStatsTab(), "Stats");

  audioPanel_ = new CoeAudioPanel(this);
  tabs_->addTab(audioPanel_, "Áudio");

  scenesPanel_ = new CoeScenesPanel(this);
  scenesPanel_->SetCoeOverlayConfig(studioClient_->BaseUrl(), studioClient_->AlertToken());
  tabs_->addTab(scenesPanel_, "Cenas");

  root->addWidget(tabs_, 1);

  // Rodapé com versão + botão de atualização
  auto *footerRow = new QHBoxLayout();
  versionStatusLabel_ = new QLabel(QString("v%1 • COE Studio OBS").arg(pluginVersion), this);
  versionStatusLabel_->setStyleSheet("color: #64748b; font-size: 10px;");
  checkUpdateBtn_ = new QPushButton("Atualizações", this);
  checkUpdateBtn_->setStyleSheet(
      "QPushButton { background: transparent; color: #94a3b8; border: 1px solid #334155; border-radius: 4px; padding: 2px 7px; font-size: 10px; }"
      "QPushButton:hover { color: #e2e8f0; border-color: #6c6df5; }");
  connect(checkUpdateBtn_, &QPushButton::clicked, this, &MultistreamDock::OnCheckUpdatesClicked);
  footerRow->addWidget(versionStatusLabel_, 1);
  footerRow->addWidget(checkUpdateBtn_);
  root->addLayout(footerRow);

  // Sinais do CoeStudioClient (Multichat + Audiência + Título/Categoria)
  connect(studioClient_, &CoeStudioClient::ConnectionChanged, this,
          [this](bool ok, const QString &text) {
            coeConnLabel_->setText(text);
            coeConnLabel_->setStyleSheet(
                ok ? "color: #34d399; font-size: 10px; font-weight: bold;"
                   : "color: #f59e0b; font-size: 10px;");
          });

  connect(studioClient_, &CoeStudioClient::ChatMessageReceived, this,
          [this](const ChatMessage &msg) {
            chatMessages_.push_back(msg);
            if (chatMessages_.size() > 120) {
              chatMessages_.erase(chatMessages_.begin());
            }
            RenderChatMessages();
          });

  connect(studioClient_, &CoeStudioClient::ViewerCountsUpdated, this,
          [this](const ViewerCounts &vc) {
            lastViewers_ = vc;
            UpdateStatsView();
          });

  connect(studioClient_, &CoeStudioClient::StreamMetaResult, this,
          [this](bool ok, const QString &msg) {
            metaStatusLabel_->setText(msg);
            metaStatusLabel_->setStyleSheet(
                ok ? "color: #34d399; font-size: 10px;" : "color: #fda4af; font-size: 10px;");
          });

  // Sinais do Auto-Updater
  connect(updater_, &PluginUpdater::UpdateAvailable, this,
          [this](const QString &latestVer, const QString &downloadUrl, const QString &) {
            pendingUpdateVersion_ = latestVer;
            pendingUpdateUrl_ = downloadUrl;
            updateBannerLabel_->setText(QString("Nova versão v%1 disponível!").arg(latestVer));
            updateNowBtn_->setEnabled(true);
            updateNowBtn_->setText("Atualizar");
            updateProgress_->setVisible(false);
            updateBanner_->setVisible(true);
            checkUpdateBtn_->setEnabled(true);
          });

  connect(updater_, &PluginUpdater::UpToDate, this,
          [this](const QString &ver, bool userInitiated) {
            checkUpdateBtn_->setEnabled(true);
            versionStatusLabel_->setText(QString("v%1 • Atualizado").arg(ver));
            if (userInitiated) {
              QMessageBox::information(
                  this, "COE Multistream",
                  QString("Você já está na versão mais recente (v%1).").arg(ver));
            }
          });

  connect(updater_, &PluginUpdater::UpdateError, this,
          [this](const QString &msg, bool userInitiated) {
            checkUpdateBtn_->setEnabled(true);
            updateNowBtn_->setEnabled(true);
            updateNowBtn_->setText("Atualizar");
            updateProgress_->setVisible(false);
            if (userInitiated) {
              QMessageBox::warning(this, "COE Multistream — Atualização", msg);
            }
          });

  connect(updater_, &PluginUpdater::DownloadStarted, this, [this](const QString &ver) {
    updateNowBtn_->setEnabled(false);
    updateNowBtn_->setText("Baixando...");
    updateBannerLabel_->setText(QString("Baixando v%1...").arg(ver));
    updateProgress_->setValue(0);
    updateProgress_->setVisible(true);
  });

  connect(updater_, &PluginUpdater::DownloadProgress, this, [this](int pct) {
    updateProgress_->setValue(pct);
  });

  connect(updater_, &PluginUpdater::InstallerLaunched, this, [this](const QString &ver) {
    updateBannerLabel_->setText(QString("Instalando v%1 (reiniciando OBS)...").arg(ver));
    updateProgress_->setValue(100);
  });

  // Checagem silenciosa de atualização 4s após abrir o OBS
  QTimer::singleShot(4000, this, [this]() { updater_->CheckForUpdates(false); });

  // Conecta ao Multichat SSE automaticamente se o Token já estiver salvo
  if (!studioClient_->AlertToken().isEmpty()) {
    QTimer::singleShot(1500, studioClient_, &CoeStudioClient::ConnectStream);
  }

  // Timer de telemetria (1.5s)
  statsTimer_ = new QTimer(this);
  statsTimer_->setInterval(1500);
  connect(statsTimer_, &QTimer::timeout, this, &MultistreamDock::OnPollLiveStats);
  statsTimer_->start();

  RebuildCards();
  UpdateStatsView();
}

QWidget *MultistreamDock::BuildStreamTab() {
  auto *page = new QWidget(this);
  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(4, 6, 4, 4);
  root->setSpacing(7);

  // Card de Título & Categoria por Plataforma
  auto *metaCard = new QFrame(page);
  metaCard->setStyleSheet(
      "QFrame { background: rgba(30, 41, 59, 0.5); border: 1px solid #334155; border-radius: 8px; }");
  auto *ml = new QVBoxLayout(metaCard);
  ml->setContentsMargins(8, 7, 8, 7);
  ml->setSpacing(5);

  auto *mTop = new QHBoxLayout();
  auto *mLbl = new QLabel("<b>Título & Categoria da Live</b>", metaCard);
  mLbl->setStyleSheet("border: none; background: transparent; font-size: 11px;");
  metaPlatformCombo_ = new QComboBox(metaCard);
  metaPlatformCombo_->addItem("Todas", "all");
  metaPlatformCombo_->addItem("Twitch", "twitch");
  metaPlatformCombo_->addItem("YouTube", "youtube");
  metaPlatformCombo_->addItem("Kick", "kick");
  metaPlatformCombo_->addItem("TikTok", "tiktok");
  metaPlatformCombo_->setMaximumWidth(95);
  mTop->addWidget(mLbl, 1);
  mTop->addWidget(metaPlatformCombo_);
  ml->addLayout(mTop);

  metaTitleEdit_ = new QLineEdit(metaCard);
  metaTitleEdit_->setPlaceholderText("Título da transmissão...");
  ml->addWidget(metaTitleEdit_);

  auto *catRow = new QHBoxLayout();
  metaCategoryEdit_ = new QLineEdit(metaCard);
  metaCategoryEdit_->setPlaceholderText("Categoria / Jogo (ex.: GTA V, Just Chatting)");
  auto *applyMetaBtn = new QPushButton("Aplicar", metaCard);
  applyMetaBtn->setMaximumWidth(68);
  applyMetaBtn->setStyleSheet(
      "QPushButton { background: #6c6df5; color: white; font-weight: bold; border-radius: 5px; padding: 4px 8px; font-size: 10px; }");
  connect(applyMetaBtn, &QPushButton::clicked, this, &MultistreamDock::OnApplyMetaClicked);
  catRow->addWidget(metaCategoryEdit_, 1);
  catRow->addWidget(applyMetaBtn);
  ml->addLayout(catRow);

  metaStatusLabel_ = new QLabel("", metaCard);
  metaStatusLabel_->setStyleSheet("border: none; background: transparent; font-size: 10px;");
  ml->addWidget(metaStatusLabel_);

  root->addWidget(metaCard);

  // Cabeçalho Multistream + ações
  auto *header = new QHBoxLayout();
  auto *title = new QLabel("<b>Destinos Multistream</b>", page);
  summaryLabel_ = new QLabel("0 plataformas", page);
  summaryLabel_->setStyleSheet("color: #94a3b8; font-size: 10px;");
  header->addWidget(title);
  header->addStretch(1);
  header->addWidget(summaryLabel_);
  root->addLayout(header);

  auto *actions = new QHBoxLayout();
  actions->setSpacing(5);

  auto *addBtn = new QPushButton("+ Plataforma", page);
  addBtn->setStyleSheet(
      "QPushButton { background: #6c6df5; color: white; font-weight: bold; border-radius: 6px; padding: 5px 8px; font-size: 11px; }"
      "QPushButton:hover { background: #5b5ce6; }");
  connect(addBtn, &QPushButton::clicked, this, &MultistreamDock::OnAddTargetClicked);

  auto *startAllBtn = new QPushButton("Iniciar Todas", page);
  startAllBtn->setStyleSheet(
      "QPushButton { background: #10b981; color: #051b14; font-weight: bold; border-radius: 6px; padding: 5px 8px; font-size: 11px; }");
  connect(startAllBtn, &QPushButton::clicked, this, &MultistreamDock::OnStartAllClicked);

  auto *stopAllBtn = new QPushButton("Parar", page);
  stopAllBtn->setStyleSheet(
      "QPushButton { background: #ef4444; color: white; font-weight: bold; border-radius: 6px; padding: 5px 8px; font-size: 11px; }");
  connect(stopAllBtn, &QPushButton::clicked, this, &MultistreamDock::OnStopAllClicked);

  actions->addWidget(addBtn, 1);
  actions->addWidget(startAllBtn);
  actions->addWidget(stopAllBtn);
  root->addLayout(actions);

  auto *scroll = new QScrollArea(page);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);

  cardsContainer_ = new QWidget(scroll);
  cardsLayout_ = new QVBoxLayout(cardsContainer_);
  cardsLayout_->setContentsMargins(0, 0, 0, 0);
  cardsLayout_->setSpacing(7);
  cardsLayout_->addStretch(1);

  scroll->setWidget(cardsContainer_);
  root->addWidget(scroll, 1);

  return page;
}

QWidget *MultistreamDock::BuildMultichatTab() {
  auto *page = new QWidget(this);
  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(4, 6, 4, 4);
  root->setSpacing(6);

  // Conexão rápida com servidor COE Streamers
  auto *connRow = new QHBoxLayout();
  coeUrlEdit_ = new QLineEdit(studioClient_->BaseUrl(), page);
  coeUrlEdit_->setPlaceholderText("http://127.0.0.1:3340");
  coeTokenEdit_ = new QLineEdit(studioClient_->AlertToken(), page);
  coeTokenEdit_->setEchoMode(QLineEdit::Password);
  coeTokenEdit_->setPlaceholderText("Token do COE (overlay)");
  auto *connBtn = new QPushButton("Ligar", page);
  connBtn->setMaximumWidth(56);
  connBtn->setStyleSheet(
      "QPushButton { background: #6c6df5; color: white; font-weight: bold; border-radius: 5px; padding: 4px 6px; font-size: 10px; }");
  connect(connBtn, &QPushButton::clicked, this, &MultistreamDock::OnConnectCoeClicked);

  connRow->addWidget(coeUrlEdit_, 1);
  connRow->addWidget(coeTokenEdit_, 1);
  connRow->addWidget(connBtn);
  root->addLayout(connRow);

  // Filtro: Multichat (Todos) vs Chat de 1 plataforma
  auto *filterRow = new QHBoxLayout();
  chatFilterCombo_ = new QComboBox(page);
  chatFilterCombo_->addItem("Multichat (Todas)", "all");
  chatFilterCombo_->addItem("Somente Twitch", "twitch");
  chatFilterCombo_->addItem("Somente YouTube", "youtube");
  chatFilterCombo_->addItem("Somente Kick", "kick");
  chatFilterCombo_->addItem("Somente Pix / Alertas", "pix");
  connect(chatFilterCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &MultistreamDock::OnChatFilterChanged);

  coeConnLabel_ = new QLabel(
      studioClient_->AlertToken().isEmpty() ? "Cole seu Token COE" : "Aguardando...", page);
  coeConnLabel_->setStyleSheet("color: #94a3b8; font-size: 10px;");

  filterRow->addWidget(chatFilterCombo_, 1);
  filterRow->addWidget(coeConnLabel_);
  root->addLayout(filterRow);

  chatView_ = new QTextBrowser(page);
  chatView_->setOpenExternalLinks(false);
  chatView_->setStyleSheet(
      "QTextBrowser { background: rgba(15, 23, 42, 0.85); border: 1px solid #334155; border-radius: 8px; padding: 6px; color: #e2e8f0; font-size: 11px; }");
  chatView_->setHtml(
      "<div style='color:#64748b; padding:12px;'>Conecte seu Token do COE acima para ver o chat de cada plataforma ou o Multichat unificado em tempo real.</div>");
  root->addWidget(chatView_, 1);

  return page;
}

QWidget *MultistreamDock::BuildStatsTab() {
  auto *page = new QWidget(this);
  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(4, 6, 4, 4);
  root->setSpacing(8);

  // Card de Audiência Consolidada
  auto *audCard = new QFrame(page);
  audCard->setStyleSheet(
      "QFrame { background: rgba(108, 109, 245, 0.12); border: 1px solid #4f46e5; border-radius: 8px; }");
  auto *al = new QVBoxLayout(audCard);
  al->setContentsMargins(10, 10, 10, 10);
  al->setSpacing(4);

  auto *audTitle = new QLabel("AUDIÊNCIA AO VIVO (TOTAL)", audCard);
  audTitle->setStyleSheet(
      "border: none; background: transparent; color: #a5b4fc; font-size: 10px; font-weight: bold;");
  viewersTotalLabel_ = new QLabel("0 assistindo", audCard);
  viewersTotalLabel_->setStyleSheet(
      "border: none; background: transparent; color: #f8fafc; font-size: 20px; font-weight: bold;");
  viewersBreakdownLabel_ = new QLabel("Twitch: 0  •  YouTube: 0  •  Kick: 0", audCard);
  viewersBreakdownLabel_->setStyleSheet(
      "border: none; background: transparent; color: #cbd5e1; font-size: 11px;");

  al->addWidget(audTitle);
  al->addWidget(viewersTotalLabel_);
  al->addWidget(viewersBreakdownLabel_);
  root->addWidget(audCard);

  // Card de Estatísticas Nativas do OBS
  auto *obsCard = new QFrame(page);
  obsCard->setStyleSheet(
      "QFrame { background: rgba(30, 41, 59, 0.55); border: 1px solid #334155; border-radius: 8px; }");
  auto *grid = new QGridLayout(obsCard);
  grid->setContentsMargins(10, 10, 10, 10);
  grid->setSpacing(6);

  obsFpsLabel_ = new QLabel("FPS: --", obsCard);
  obsFpsLabel_->setStyleSheet("border: none; background: transparent; color: #34d399; font-weight: bold;");
  obsSkippedLabel_ = new QLabel("Frames perdidos: 0", obsCard);
  obsSkippedLabel_->setStyleSheet("border: none; background: transparent; color: #cbd5e1;");
  obsLiveTimeLabel_ = new QLabel("Transmissão OBS: Offline", obsCard);
  obsLiveTimeLabel_->setStyleSheet("border: none; background: transparent; color: #94a3b8;");

  grid->addWidget(obsFpsLabel_, 0, 0);
  grid->addWidget(obsSkippedLabel_, 0, 1);
  grid->addWidget(obsLiveTimeLabel_, 1, 0, 1, 2);
  root->addWidget(obsCard);

  // Card de Bitrate por Destino Multistream
  auto *outCard = new QFrame(page);
  outCard->setStyleSheet(
      "QFrame { background: rgba(30, 41, 59, 0.55); border: 1px solid #334155; border-radius: 8px; }");
  auto *ol = new QVBoxLayout(outCard);
  ol->setContentsMargins(10, 10, 10, 10);
  auto *ot = new QLabel("<b>Saídas Multistream (Tempo Real)</b>", outCard);
  ot->setStyleSheet("border: none; background: transparent; font-size: 11px;");
  outputsStatsLabel_ = new QLabel("Nenhuma saída ativa.", outCard);
  outputsStatsLabel_->setWordWrap(true);
  outputsStatsLabel_->setStyleSheet("border: none; background: transparent; color: #cbd5e1; font-size: 11px;");
  ol->addWidget(ot);
  ol->addWidget(outputsStatsLabel_);
  root->addWidget(outCard);

  root->addStretch(1);
  return page;
}

void MultistreamDock::RefreshFromManager() {
  RebuildCards();
  UpdateStatsView();
}

void MultistreamDock::RefreshScenesFromObs() {
  if (scenesPanel_) scenesPanel_->RefreshScenesAndSources();
}

void MultistreamDock::OnAddTargetClicked() {
  TargetEditorDialog dlg(nullptr, this);
  if (dlg.exec() == QDialog::Accepted) {
    MultistreamManager::Instance().UpsertTarget(dlg.BuildTarget());
  }
}

void MultistreamDock::OnStartAllClicked() {
  MultistreamManager::Instance().StartAllEnabledTargets();
}

void MultistreamDock::OnStopAllClicked() {
  MultistreamManager::Instance().StopAllTargets();
}

void MultistreamDock::OnApplyMetaClicked() {
  const QString title = metaTitleEdit_->text().trimmed();
  const QString category = metaCategoryEdit_->text().trimmed();
  const QString platform = metaPlatformCombo_->currentData().toString();
  if (title.isEmpty()) {
    metaStatusLabel_->setText("Digite um título para a live.");
    metaStatusLabel_->setStyleSheet("color: #f59e0b; font-size: 10px;");
    return;
  }
  metaStatusLabel_->setText("Aplicando...");
  studioClient_->ApplyStreamMeta(platform, title, category);
}

void MultistreamDock::OnConnectCoeClicked() {
  studioClient_->SaveConfig(coeUrlEdit_->text(), coeTokenEdit_->text());
  if (scenesPanel_) {
    scenesPanel_->SetCoeOverlayConfig(studioClient_->BaseUrl(), studioClient_->AlertToken());
  }
  studioClient_->ConnectStream();
}

void MultistreamDock::OnChatFilterChanged(int) {
  RenderChatMessages();
}

void MultistreamDock::RenderChatMessages() {
  const QString filter = chatFilterCombo_->currentData().toString();
  QString html;
  for (const auto &m : chatMessages_) {
    if (filter != "all" && m.platform != filter) continue;
    const QString bg = m.isHighlight ? "background: rgba(16,185,129,0.16); padding: 4px 6px; border-radius: 5px;" : "";
    const QString badgeColor = PlatformBadgeColor(m.platform);
    const QString shortTag = PlatformShortLabel(m.platform);
    html += QString(
                "<div style='margin-bottom:5px; %1'>"
                "<span style='color:#64748b; font-size:9px;'>%2</span> "
                "<span style='background:%3; color:#05070e; font-weight:bold; font-size:9px; padding:1px 4px; border-radius:3px;'>%4</span> "
                "<b style='color:%5;'>%6:</b> %7"
                "</div>")
                .arg(bg, m.timestamp, badgeColor, shortTag,
                     m.color.isEmpty() ? "#e2e8f0" : m.color,
                     m.author.toHtmlEscaped(), m.message.toHtmlEscaped());
  }
  if (html.isEmpty()) {
    html = "<div style='color:#64748b; padding:12px;'>Nenhuma mensagem neste filtro ainda.</div>";
  }
  chatView_->setHtml(html);
  chatView_->moveCursor(QTextCursor::End);
}

void MultistreamDock::UpdateStatsView() {
  viewersTotalLabel_->setText(QString("%1 assistindo").arg(lastViewers_.total));
  viewersBreakdownLabel_->setText(QString("Twitch: %1  •  YouTube: %2  •  Kick: %3")
                                      .arg(lastViewers_.twitch)
                                      .arg(lastViewers_.youtube)
                                      .arg(lastViewers_.kick));

  const double fps = obs_get_active_fps();
  const uint32_t lagged = obs_get_lagged_frames();
  obsFpsLabel_->setText(QString("FPS: %1").arg(fps, 0, 'f', 1));
  obsSkippedLabel_->setText(QString("Lag render: %1 frames").arg(lagged));

  const bool streaming = obs_frontend_streaming_active();
  obsLiveTimeLabel_->setText(streaming ? "Transmissão Principal OBS: ● AO VIVO"
                                       : "Transmissão Principal OBS: Offline");
  obsLiveTimeLabel_->setStyleSheet(
      streaming ? "border: none; background: transparent; color: #34d399; font-weight: bold;"
                : "border: none; background: transparent; color: #94a3b8;");

  const auto statuses = MultistreamManager::Instance().GetStatuses();
  QString outLines;
  for (const auto &s : statuses) {
    outLines += QString("• <b>%1</b>: %2<br/>")
                    .arg(QString::fromStdString(s.name).toHtmlEscaped(),
                         s.active ? QString("<span style='color:#34d399;'>AO VIVO (%1 kbps, %2 drop)</span>")
                                        .arg(s.bitrateKbps)
                                        .arg(s.droppedFrames)
                                  : QString("<span style='color:#64748b;'>Offline</span>"));
  }
  outputsStatsLabel_->setText(outLines.isEmpty() ? "Nenhuma plataforma configurada." : outLines);
}

void MultistreamDock::OnCheckUpdatesClicked() {
  checkUpdateBtn_->setEnabled(false);
  versionStatusLabel_->setText("Verificando...");
  updater_->CheckForUpdates(true);
}

void MultistreamDock::OnInstallUpdateClicked() {
  if (obs_frontend_streaming_active() || MultistreamManager::Instance().HasActiveOutputs()) {
    QMessageBox::warning(
        this, "Transmissão ao vivo ativa",
        "Encerre sua transmissão antes de atualizar o plugin COE Multistream.");
    return;
  }
  if (pendingUpdateUrl_.isEmpty()) return;
  updater_->DownloadAndInstall(pendingUpdateUrl_, pendingUpdateVersion_);
}

void MultistreamDock::OnPollLiveStats() {
  UpdateStatsView();
  if (MultistreamManager::Instance().HasActiveOutputs()) {
    RebuildCards();
  }
}

void MultistreamDock::RebuildCards() {
  while (cardsLayout_->count() > 0) {
    QLayoutItem *item = cardsLayout_->takeAt(0);
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }

  const auto targets = MultistreamManager::Instance().GetTargetsSnapshot();
  const auto statuses = MultistreamManager::Instance().GetStatuses();
  std::unordered_map<std::string, TargetRuntimeStatus> statusMap;
  int liveCount = 0;
  for (const auto &st : statuses) {
    statusMap[st.id] = st;
    if (st.active) ++liveCount;
  }

  summaryLabel_->setText(
      liveCount > 0
          ? QString("%1 ao vivo / %2 total").arg(liveCount).arg(targets.size())
          : QString("%1 plataforma(s)").arg(targets.size()));

  if (targets.empty()) {
    auto *empty = new QLabel(
        "Nenhuma plataforma configurada.\nClique em '+ Plataforma' acima ou sincronize pelo painel COE Streamers.",
        cardsContainer_);
    empty->setWordWrap(true);
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet(
        "color: #94a3b8; font-size: 11px; padding: 14px 8px; border: 1px dashed #334155; border-radius: 8px;");
    cardsLayout_->addWidget(empty);
    cardsLayout_->addStretch(1);
    return;
  }

  for (const auto &t : targets) {
    const auto &preset = FindPreset(t.platform);
    const auto stIt = statusMap.find(t.id);
    const bool isLive = stIt != statusMap.end() && stIt->second.active;
    const int curBitrate = stIt != statusMap.end() ? stIt->second.bitrateKbps : 0;
    const int dropped = stIt != statusMap.end() ? stIt->second.droppedFrames : 0;

    auto *card = new QFrame(cardsContainer_);
    card->setStyleSheet(
        isLive ? "QFrame { background: rgba(16, 185, 129, 0.12); border: 1px solid #10b981; border-radius: 8px; }"
               : "QFrame { background: rgba(30, 41, 59, 0.55); border: 1px solid #334155; border-radius: 8px; }");

    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(8, 7, 8, 7);
    cl->setSpacing(5);

    auto *topRow = new QHBoxLayout();
    auto *nameLbl = new QLabel(
        QString("<span style='color:%1;'>●</span> <b>%2</b>")
            .arg(QString::fromUtf8(preset.accentHex),
                 QString::fromStdString(t.name).toHtmlEscaped()),
        card);
    nameLbl->setStyleSheet("border: none; background: transparent; font-size: 12px;");

    auto *badge = new QLabel(
        isLive ? QString("AO VIVO • %1 kbps").arg(curBitrate > 0 ? curBitrate : t.bitrateKbps)
               : (t.enabled ? "Pronto" : "Desativado"),
        card);
    badge->setStyleSheet(
        isLive ? "border: none; background: #10b981; color: #051b14; font-weight: bold; font-size: 10px; border-radius: 4px; padding: 2px 6px;"
               : "border: none; background: #334155; color: #cbd5e1; font-size: 10px; border-radius: 4px; padding: 2px 6px;");

    topRow->addWidget(nameLbl, 1);
    topRow->addWidget(badge);
    cl->addLayout(topRow);

    auto *meta = new QLabel(
        QString("%1x%2 @ %3fps • %4 kbps • %5 • Faixa %6%7")
            .arg(t.width)
            .arg(t.height)
            .arg(t.fps)
            .arg(t.bitrateKbps)
            .arg(t.encoder == "inherit" ? "Herdar OBS" : QString::fromStdString(t.encoder))
            .arg(t.audioTrack)
            .arg(isLive && dropped > 0 ? QString(" • %1 drop").arg(dropped) : QString()),
        card);
    meta->setStyleSheet("border: none; background: transparent; color: #94a3b8; font-size: 10px;");
    cl->addWidget(meta);

    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(5);

    const std::string targetId = t.id;
    auto *toggleBtn = new QPushButton(isLive ? "Parar" : "Iniciar", card);
    toggleBtn->setEnabled(t.enabled || isLive);
    toggleBtn->setStyleSheet(
        isLive ? "QPushButton { background: #ef4444; color: white; font-weight: bold; border-radius: 5px; padding: 4px 10px; font-size: 11px; }"
               : "QPushButton { background: #6c6df5; color: white; font-weight: bold; border-radius: 5px; padding: 4px 10px; font-size: 11px; }");
    connect(toggleBtn, &QPushButton::clicked, this, [targetId, isLive]() {
      if (isLive) {
        MultistreamManager::Instance().StopTarget(targetId);
      } else {
        MultistreamManager::Instance().StartTarget(targetId);
      }
    });

    auto *editBtn = new QPushButton("Configurar", card);
    editBtn->setStyleSheet(
        "QPushButton { background: #334155; color: #e2e8f0; border-radius: 5px; padding: 4px 8px; font-size: 11px; }");
    connect(editBtn, &QPushButton::clicked, this, [this, t]() {
      TargetEditorDialog dlg(&t, this);
      if (dlg.exec() == QDialog::Accepted) {
        MultistreamManager::Instance().UpsertTarget(dlg.BuildTarget());
      }
    });

    auto *delBtn = new QPushButton("✕", card);
    delBtn->setMaximumWidth(28);
    delBtn->setToolTip("Remover plataforma");
    delBtn->setStyleSheet(
        "QPushButton { background: transparent; color: #94a3b8; border: 1px solid #475569; border-radius: 5px; padding: 3px; font-size: 11px; }"
        "QPushButton:hover { color: #fda4af; border-color: #f43f5e; }");
    connect(delBtn, &QPushButton::clicked, this, [this, targetId, name = t.name]() {
      const auto answer = QMessageBox::question(
          this, "Remover plataforma",
          QString("Remover '%1' do COE Multistream?").arg(QString::fromStdString(name)));
      if (answer == QMessageBox::Yes) {
        MultistreamManager::Instance().RemoveTarget(targetId);
      }
    });

    btnRow->addWidget(toggleBtn, 1);
    btnRow->addWidget(editBtn);
    btnRow->addWidget(delBtn);
    cl->addLayout(btnRow);

    cardsLayout_->addWidget(card);
  }

  cardsLayout_->addStretch(1);
}

} // namespace coe

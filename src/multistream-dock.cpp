#include "multistream-dock.hpp"
#include "coe-mixer-enhancer.hpp"
#include "coe-scenes-builder.hpp"
#include "coe-style.hpp"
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
#include <QStackedWidget>
#include <QStyle>
#include <QTextBrowser>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>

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
    {"youtube", "YouTube", "rtmp://a.rtmp.youtube.com/live2", 9000, "#ff2e4c"},
    {"kick", "Kick", "rtmps://fa723fc1b171.global-contribute.live-video.net/app", 6000, "#53fc18"},
    {"tiktok", "TikTok (Celular 9:16)", "rtmp://push-rtmp-l11-sg.tiktokcdn.com/stage", 4500, "#22d3ee"},
    {"custom", "Outra Rede (RTMP)", "rtmp://", 6000, "#6c6df5"},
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
    {"Full HD Horizontal (1920x1080)", 1920, 1080},
    {"Nitidez Ideal Twitch (1664x936)", 1664, 936},
    {"HD Leve Horizontal (1280x720)", 1280, 720},
    {"Formato Celular Full HD (1080x1920)", 1080, 1920},
    {"Formato Celular Leve (720x1280)", 720, 1280},
};

struct EncoderOption {
  const char *key;
  const char *label;
};

constexpr EncoderOption kEncoders[] = {
    {"inherit", "Aproveitar vídeo do OBS (0% peso extra no PC)"},
    {"nvenc_h264", "Placa de Vídeo NVIDIA (NVENC)"},
    {"nvenc_hevc", "Placa NVIDIA Alta Nitidez (HEVC YouTube)"},
    {"amf_h264", "Placa de Vídeo AMD"},
    {"qsv_h264", "Vídeo Integrado Intel"},
    {"x264", "Processador (CPU)"},
};

QString PlatformBadgeColor(const QString &platform) {
  if (platform == QStringLiteral("twitch")) return QStringLiteral("#9146ff");
  if (platform == QStringLiteral("youtube")) return QStringLiteral("#ff2e4c");
  if (platform == QStringLiteral("kick")) return QStringLiteral("#53fc18");
  if (platform == QStringLiteral("pix")) return QStringLiteral("#10b981");
  return QStringLiteral("#6c6df5");
}

QString PlatformShortLabel(const QString &platform) {
  if (platform == QStringLiteral("twitch")) return QStringLiteral("TW");
  if (platform == QStringLiteral("youtube")) return QStringLiteral("YT");
  if (platform == QStringLiteral("kick")) return QStringLiteral("KK");
  if (platform == QStringLiteral("pix")) return QStringLiteral("PIX");
  return QStringLiteral("COE");
}

QString FriendlyTargetSummary(const MultistreamTarget &t) {
  const bool isVertical = t.height > t.width;
  if (!t.useCustomVideo && t.encoder == "inherit") {
    return t.audioTrack == 2
               ? QStringLiteral("Mesma imagem do OBS (0% peso extra) • Sem música no VOD")
               : QStringLiteral("Mesma imagem do OBS (0% peso extra no PC)");
  }
  return QStringLiteral("%1 (%2x%3) • %4fps • %5 kbps")
      .arg(isVertical ? QStringLiteral("Formato Celular") : QStringLiteral("Qualidade Própria"))
      .arg(t.width)
      .arg(t.height)
      .arg(t.fps)
      .arg(t.bitrateKbps);
}

void RepolishWidget(QWidget *w) {
  if (!w || !w->style()) return;
  w->style()->unpolish(w);
  w->style()->polish(w);
  w->update();
}

} // namespace

// ─────────────────────────────────────────────────────────────────────────────
// TargetEditorDialog — Linguagem humana + modo avançado recolhível
// ─────────────────────────────────────────────────────────────────────────────

TargetEditorDialog::TargetEditorDialog(const MultistreamTarget *existing, QWidget *parent)
    : QDialog(parent) {
  setWindowTitle(existing ? QStringLiteral("Configurar Rede — COE Studio")
                          : QStringLiteral("Conectar Nova Rede — COE Studio"));
  setMinimumWidth(450);
  setStyleSheet(style::DialogStyleSheet());

  targetId_ = existing && !existing->id.empty()
                  ? existing->id
                  : QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(14, 14, 14, 14);
  root->setSpacing(10);

  auto *titleLbl = new QLabel(
      existing ? QStringLiteral("<b style='font-size:14px; color:#ffffff;'>Ajustar plataforma de transmissão</b>")
               : QStringLiteral("<b style='font-size:14px; color:#ffffff;'>Transmitir em mais uma plataforma</b>"),
      this);
  auto *subLbl = new QLabel(
      QStringLiteral("Cole a Chave de Transmissão da sua conta. Por padrão o COE reaproveita o vídeo pronto do OBS sem pesar no seu PC."),
      this);
  subLbl->setWordWrap(true);
  subLbl->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 11px;"));
  root->addWidget(titleLbl);
  root->addWidget(subLbl);

  auto *mainCard = new QFrame(this);
  mainCard->setObjectName(QStringLiteral("coeDialogCard"));
  auto *form = new QFormLayout(mainCard);
  form->setContentsMargins(12, 12, 12, 12);
  form->setSpacing(8);
  form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

  platformCombo_ = new QComboBox(mainCard);
  for (const auto &p : kPresets) {
    platformCombo_->addItem(QString::fromUtf8(p.label), QString::fromUtf8(p.key));
  }

  nameEdit_ = new QLineEdit(mainCard);
  nameEdit_->setPlaceholderText(QStringLiteral("Ex.: YouTube Principal"));

  rtmpEdit_ = new QLineEdit(mainCard);
  rtmpEdit_->setPlaceholderText(QStringLiteral("rtmp://..."));

  auto *keyRow = new QHBoxLayout();
  keyEdit_ = new QLineEdit(mainCard);
  keyEdit_->setEchoMode(QLineEdit::Password);
  keyEdit_->setPlaceholderText(QStringLiteral("Cole aqui a Chave de Transmissão (Stream Key)"));
  auto *eyeBtn = new QPushButton(QStringLiteral("Ver"), mainCard);
  eyeBtn->setObjectName(QStringLiteral("coeSecondaryBtn"));
  eyeBtn->setMaximumWidth(56);
  eyeBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: #181d38; color: #d6daef; border: 1px solid #2e355a; border-radius: 7px; padding: 5px 8px; font-size: 10px; font-weight: 700; }"));
  connect(eyeBtn, &QPushButton::clicked, this, &TargetEditorDialog::OnToggleKeyVisibility);
  keyRow->addWidget(keyEdit_, 1);
  keyRow->addWidget(eyeBtn);

  videoModeCombo_ = new QComboBox(mainCard);
  videoModeCombo_->addItem(QStringLiteral("⚡ Mesma imagem do OBS (Zero peso extra no PC)"),
                           QStringLiteral("inherit"));
  videoModeCombo_->addItem(QStringLiteral("📱 Formato Celular Vertical (TikTok / Shorts 9:16)"),
                           QStringLiteral("vertical"));
  videoModeCombo_->addItem(QStringLiteral("🎛️ Qualidade personalizada para esta rede"),
                           QStringLiteral("custom"));

  audioTrackCombo_ = new QComboBox(mainCard);
  audioTrackCombo_->addItem(QStringLiteral("Som completo da Live (Faixa 1)"), 1);
  audioTrackCombo_->addItem(QStringLiteral("Som sem música de fundo / Sem DMCA (Faixa 2)"), 2);
  audioTrackCombo_->addItem(QStringLiteral("Canal isolado 3"), 3);
  audioTrackCombo_->addItem(QStringLiteral("Canal isolado 4"), 4);

  enabledCheck_ = new QCheckBox(QStringLiteral("Deixar esta rede pronta para entrar no ar"), mainCard);
  enabledCheck_->setChecked(true);

  syncCheck_ = new QCheckBox(
      QStringLiteral("Entrar e sair do ar automaticamente junto com o botão 'Iniciar Transmissão' do OBS"),
      mainCard);
  syncCheck_->setChecked(true);

  form->addRow(QStringLiteral("Rede:"), platformCombo_);
  form->addRow(QStringLiteral("Nome no painel:"), nameEdit_);
  form->addRow(QStringLiteral("Servidor:"), rtmpEdit_);
  form->addRow(QStringLiteral("Sua Chave:"), keyRow);
  form->addRow(QStringLiteral("Formato de Vídeo:"), videoModeCombo_);
  form->addRow(QStringLiteral("Áudio enviado:"), audioTrackCombo_);
  form->addRow(QString(), enabledCheck_);
  form->addRow(QString(), syncCheck_);

  root->addWidget(mainCard);

  // Quadro recolhível automático para quem escolhe Celular 9:16 ou Qualidade Personalizada
  advancedFrame_ = new QFrame(this);
  advancedFrame_->setObjectName(QStringLiteral("coeDialogCard"));
  auto *advForm = new QFormLayout(advancedFrame_);
  advForm->setContentsMargins(12, 10, 12, 10);
  advForm->setSpacing(7);

  resolutionCombo_ = new QComboBox(advancedFrame_);
  for (const auto &r : kResolutions) {
    resolutionCombo_->addItem(QString::fromUtf8(r.label));
  }

  fpsCombo_ = new QComboBox(advancedFrame_);
  fpsCombo_->addItem(QStringLiteral("60 quadros (Fluidez máxima)"), 60);
  fpsCombo_->addItem(QStringLiteral("30 quadros (Mais leve)"), 30);

  bitrateSpin_ = new QSpinBox(advancedFrame_);
  bitrateSpin_->setRange(500, 25000);
  bitrateSpin_->setSingleStep(500);
  bitrateSpin_->setSuffix(QStringLiteral(" kbps"));
  bitrateSpin_->setValue(6000);

  encoderCombo_ = new QComboBox(advancedFrame_);
  for (const auto &e : kEncoders) {
    encoderCombo_->addItem(QString::fromUtf8(e.label), QString::fromUtf8(e.key));
  }

  advForm->addRow(QStringLiteral("Tamanho da tela:"), resolutionCombo_);
  advForm->addRow(QStringLiteral("Fluidez:"), fpsCombo_);
  advForm->addRow(QStringLiteral("Força da internet:"), bitrateSpin_);
  advForm->addRow(QStringLiteral("Placa usada:"), encoderCombo_);
  advancedFrame_->setVisible(false);
  root->addWidget(advancedFrame_);

  // Botões Salvar / Cancelar estilizados
  auto *btnRow = new QHBoxLayout();
  btnRow->addStretch(1);
  auto *cancelBtn = new QPushButton(QStringLiteral("Cancelar"), this);
  cancelBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: #181d38; color: #d6daef; border: 1px solid #2e355a; border-radius: 8px; padding: 7px 14px; font-size: 11px; font-weight: 600; }"));
  auto *saveBtn = new QPushButton(QStringLiteral("Salvar Plataforma"), this);
  saveBtn->setStyleSheet(
      QStringLiteral("QPushButton { background: #6c6df5; color: #ffffff; border: none; border-radius: 8px; padding: 7px 16px; font-size: 11px; font-weight: 700; }"
                     "QPushButton:hover { background: #5855e4; }"));
  connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
  connect(saveBtn, &QPushButton::clicked, this, [this]() {
    const std::string rtmp = rtmpEdit_->text().trimmed().toStdString();
    if (!MultistreamManager::IsValidRtmpUrl(rtmp)) {
      QMessageBox::warning(this, QStringLiteral("Endereço do servidor inválido"),
                           QStringLiteral("O servidor precisa começar com rtmp:// ou rtmps://"));
      return;
    }
    accept();
  });
  btnRow->addWidget(cancelBtn);
  btnRow->addWidget(saveBtn);
  root->addLayout(btnRow);

  connect(videoModeCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
          &TargetEditorDialog::OnVideoModeChanged);

  if (existing) {
    const int pIdx = platformCombo_->findData(QString::fromStdString(existing->platform));
    if (pIdx >= 0) platformCombo_->setCurrentIndex(pIdx);
    nameEdit_->setText(QString::fromStdString(existing->name));
    rtmpEdit_->setText(QString::fromStdString(existing->rtmpUrl));
    keyEdit_->setText(QString::fromStdString(existing->streamKey));
    enabledCheck_->setChecked(existing->enabled);
    syncCheck_->setChecked(existing->syncWithMainStream);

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

    if (!existing->useCustomVideo && existing->encoder == "inherit") {
      videoModeCombo_->setCurrentIndex(0);
    } else if (existing->height > existing->width) {
      videoModeCombo_->setCurrentIndex(1);
    } else {
      videoModeCombo_->setCurrentIndex(2);
    }
    OnVideoModeChanged(videoModeCombo_->currentIndex());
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
    videoModeCombo_->setCurrentIndex(1); // Formato Celular Vertical
  } else {
    videoModeCombo_->setCurrentIndex(0); // Mesma imagem do OBS (0% peso extra)
  }
}

void TargetEditorDialog::OnVideoModeChanged(int index) {
  const QString mode = videoModeCombo_->itemData(index).toString();
  if (mode == QStringLiteral("inherit")) {
    advancedFrame_->setVisible(false);
    encoderCombo_->setCurrentIndex(0);
  } else if (mode == QStringLiteral("vertical")) {
    advancedFrame_->setVisible(true);
    resolutionCombo_->setCurrentIndex(3); // 1080x1920
    if (encoderCombo_->currentIndex() == 0) {
      encoderCombo_->setCurrentIndex(1); // NVENC padrão (com fallback automático x264 no manager)
    }
  } else {
    advancedFrame_->setVisible(true);
  }
  adjustSize();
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

  const QString mode = videoModeCombo_->currentData().toString();
  t.useCustomVideo = (mode != QStringLiteral("inherit"));

  const int resIdx = std::clamp(resolutionCombo_->currentIndex(), 0,
                                static_cast<int>(std::size(kResolutions)) - 1);
  t.width = t.useCustomVideo ? kResolutions[resIdx].w : 1920;
  t.height = t.useCustomVideo ? kResolutions[resIdx].h : 1080;
  t.fps = fpsCombo_->currentData().toInt();
  t.bitrateKbps = bitrateSpin_->value();
  t.encoder = t.useCustomVideo ? encoderCombo_->currentData().toString().toStdString()
                               : std::string("inherit");
  t.audioTrack = audioTrackCombo_->currentData().toInt();
  t.orientation = (t.height > t.width) ? "vertical" : "landscape";
  return MultistreamManager::SanitizeTarget(std::move(t));
}

// ─────────────────────────────────────────────────────────────────────────────
// MultistreamDock — Visual Broadcast OS (3 Abas: Transmissão | Multichat | Estúdio)
// ─────────────────────────────────────────────────────────────────────────────

MultistreamDock::MultistreamDock(const QString &pluginVersion, CoeMixerEnhancer *mixerEnhancer,
                                 QWidget *parent)
    : QWidget(parent),
      updater_(new PluginUpdater(pluginVersion, this)),
      studioClient_(new CoeStudioClient(this)),
      mixerEnhancer_(mixerEnhancer) {
  setObjectName(QStringLiteral("coeMultistreamDockWidget"));
  setAttribute(Qt::WA_StyledBackground, true);
  setMinimumWidth(320);
  setStyleSheet(style::MainDockStyleSheet());

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(8, 8, 8, 8);
  root->setSpacing(8);

  // 1. Cabeçalho Broadcast OS (espelhando o painel do website!)
  auto *topHud = new QHBoxLayout();
  topHud->setContentsMargins(2, 0, 2, 0);
  topHud->setSpacing(6);

  headerLiveDot_ = new QLabel(QStringLiteral("●"), this);
  headerLiveDot_->setStyleSheet(QStringLiteral("color: #10b981; font-size: 11px;"));

  auto *brandTitle = new QLabel(
      QStringLiteral("<b style='color:#ffffff; font-size:12px;'>COE Studio</b> "
                     "<span style='color:#6d749c; font-size:10px;'>• Ecossistema OBS</span>"),
      this);

  headerStatusPill_ = new QLabel(QStringLiteral("Pronto"), this);
  headerStatusPill_->setStyleSheet(QStringLiteral(
      "background-color: #11152b; color: #b7bddc; border: 1px solid #212747; "
      "border-radius: 9px; padding: 2px 8px; font-size: 10px; font-weight: 700;"));

  topHud->addWidget(headerLiveDot_);
  topHud->addWidget(brandTitle, 1);
  topHud->addWidget(headerStatusPill_);
  root->addLayout(topHud);

  // 2. Banner de Auto-Update 1-Clique (visível apenas quando há nova release no GitHub)
  updateBanner_ = new QFrame(this);
  updateBanner_->setObjectName(QStringLiteral("coeGlowCard"));
  updateBanner_->setVisible(false);
  auto *ubLayout = new QVBoxLayout(updateBanner_);
  ubLayout->setContentsMargins(10, 7, 10, 7);
  ubLayout->setSpacing(5);

  auto *ubRow = new QHBoxLayout();
  updateBannerLabel_ = new QLabel(updateBanner_);
  updateBannerLabel_->setStyleSheet(
      QStringLiteral("color: #e0e3ff; font-size: 11px; font-weight: 700; border: none; background: transparent;"));
  updateNowBtn_ = new QPushButton(QStringLiteral("Atualizar Agora"), updateBanner_);
  updateNowBtn_->setObjectName(QStringLiteral("coeEmeraldBtn"));
  connect(updateNowBtn_, &QPushButton::clicked, this, &MultistreamDock::OnInstallUpdateClicked);
  ubRow->addWidget(updateBannerLabel_, 1);
  ubRow->addWidget(updateNowBtn_);
  ubLayout->addLayout(ubRow);

  updateProgress_ = new QProgressBar(updateBanner_);
  updateProgress_->setVisible(false);
  updateProgress_->setRange(0, 100);
  updateProgress_->setMaximumHeight(10);
  ubLayout->addWidget(updateProgress_);
  root->addWidget(updateBanner_);

  // 3. Cápsula Segmentada de 3 Abas (idêntica ao website: Transmissão | Multichat | Estúdio)
  auto *capsuleBar = new QFrame(this);
  capsuleBar->setObjectName(QStringLiteral("coeCapsuleBar"));
  auto *capLayout = new QHBoxLayout(capsuleBar);
  capLayout->setContentsMargins(4, 4, 4, 4);
  capLayout->setSpacing(4);

  const QStringList tabTitles = {
      QStringLiteral("Transmissão"),
      QStringLiteral("Multichat"),
      QStringLiteral("Estúdio"),
  };

  for (int i = 0; i < tabTitles.size(); ++i) {
    auto *btn = new QPushButton(tabTitles[i], capsuleBar);
    btn->setObjectName(QStringLiteral("coeCapsuleTab"));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setProperty("active", i == 0);
    connect(btn, &QPushButton::clicked, this, [this, i]() { OnSwitchTab(i); });
    tabButtons_.push_back(btn);
    capLayout->addWidget(btn, 1);
  }
  root->addWidget(capsuleBar);

  // 4. Páginas empilhadas
  pages_ = new QStackedWidget(this);
  pages_->addWidget(BuildStreamTab());
  pages_->addWidget(BuildMultichatTab());
  pages_->addWidget(BuildStudioTab());
  root->addWidget(pages_, 1);

  // 5. Rodapé limpo com versão + botão Atualizações + atalho pro Mixer Nativo do OBS
  auto *footerRow = new QHBoxLayout();
  footerRow->setContentsMargins(2, 0, 2, 0);
  footerRow->setSpacing(6);

  versionStatusLabel_ =
      new QLabel(QStringLiteral("v%1 • COE Áudio no Mixer do OBS").arg(pluginVersion), this);
  versionStatusLabel_->setStyleSheet(QStringLiteral("color: #6d749c; font-size: 10px;"));

  checkUpdateBtn_ = new QPushButton(QStringLiteral("Atualizações"), this);
  checkUpdateBtn_->setObjectName(QStringLiteral("coeSecondaryBtn"));
  checkUpdateBtn_->setStyleSheet(QStringLiteral(
      "QPushButton { background: #0b0e20; color: #9198bf; border: 1px solid #212747; "
      "border-radius: 6px; padding: 3px 8px; font-size: 10px; font-weight: 600; }"
      "QPushButton:hover { color: #ffffff; border-color: #6c6df5; }"));
  connect(checkUpdateBtn_, &QPushButton::clicked, this, &MultistreamDock::OnCheckUpdatesClicked);

  footerRow->addWidget(versionStatusLabel_, 1);
  footerRow->addWidget(checkUpdateBtn_);
  root->addLayout(footerRow);

  // Sinais do CoeStudioClient (WinHTTP SSE + REST)
  connect(studioClient_, &CoeStudioClient::ConnectionChanged, this,
          [this](bool ok, const QString &text) {
            coeConnLabel_->setText(text);
            coeConnLabel_->setStyleSheet(
                ok ? QStringLiteral("color: #34d399; font-size: 10px; font-weight: 700;")
                   : QStringLiteral("color: #fbbf24; font-size: 10px; font-weight: 600;"));
            if (ok && connCard_) {
              connCard_->setVisible(false);
              if (toggleConnSetupBtn_) {
                toggleConnSetupBtn_->setText(QStringLiteral("Token ✓"));
              }
            }
          });

  connect(studioClient_, &CoeStudioClient::ChatMessageReceived, this,
          [this](const ChatMessage &msg) {
            chatMessages_.push_back(msg);
            if (chatMessages_.size() > 140) {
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
                ok ? QStringLiteral("color: #34d399; font-size: 10px; font-weight: 600;")
                   : QStringLiteral("color: #fda4af; font-size: 10px;"));
            metaStatusLabel_->setVisible(!msg.isEmpty());
          });

  // Sinais do Auto-Updater (WinHTTP)
  connect(updater_, &PluginUpdater::UpdateAvailable, this,
          [this](const QString &latestVer, const QString &downloadUrl, const QString &) {
            pendingUpdateVersion_ = latestVer;
            pendingUpdateUrl_ = downloadUrl;
            updateBannerLabel_->setText(
                QStringLiteral("✨ Nova versão v%1 pronta para instalar").arg(latestVer));
            updateNowBtn_->setEnabled(true);
            updateNowBtn_->setText(QStringLiteral("Atualizar"));
            updateProgress_->setVisible(false);
            updateBanner_->setVisible(true);
            checkUpdateBtn_->setEnabled(true);
          });

  connect(updater_, &PluginUpdater::UpToDate, this,
          [this](const QString &ver, bool userInitiated) {
            checkUpdateBtn_->setEnabled(true);
            versionStatusLabel_->setText(QStringLiteral("v%1 • Atualizado").arg(ver));
            if (userInitiated) {
              QMessageBox::information(
                  this, QStringLiteral("COE Studio OBS"),
                  QStringLiteral("Você já está na versão mais recente (v%1).").arg(ver));
            }
          });

  connect(updater_, &PluginUpdater::UpdateError, this,
          [this](const QString &msg, bool userInitiated) {
            checkUpdateBtn_->setEnabled(true);
            updateNowBtn_->setEnabled(true);
            updateNowBtn_->setText(QStringLiteral("Atualizar"));
            updateProgress_->setVisible(false);
            if (userInitiated) {
              QMessageBox::warning(this, QStringLiteral("COE Studio — Atualização"), msg);
            }
          });

  connect(updater_, &PluginUpdater::DownloadStarted, this, [this](const QString &ver) {
    updateNowBtn_->setEnabled(false);
    updateNowBtn_->setText(QStringLiteral("Baixando..."));
    updateBannerLabel_->setText(QStringLiteral("Baixando atualização v%1...").arg(ver));
    updateProgress_->setValue(0);
    updateProgress_->setVisible(true);
  });

  connect(updater_, &PluginUpdater::DownloadProgress, this, [this](int pct) {
    updateProgress_->setValue(pct);
  });

  connect(updater_, &PluginUpdater::InstallerLaunched, this, [this](const QString &ver) {
    updateBannerLabel_->setText(QStringLiteral("Instalando v%1 (reiniciando OBS)...").arg(ver));
    updateProgress_->setValue(100);
  });

  QTimer::singleShot(4000, this, [this]() { updater_->CheckForUpdates(false); });

  if (!studioClient_->AlertToken().isEmpty()) {
    QTimer::singleShot(1500, studioClient_, &CoeStudioClient::ConnectStream);
  }

  statsTimer_ = new QTimer(this);
  statsTimer_->setInterval(1500);
  connect(statsTimer_, &QTimer::timeout, this, &MultistreamDock::OnPollLiveStats);
  statsTimer_->start();

  SyncCardsStructure();
  UpdateStatsView();
}

void MultistreamDock::SetMixerEnhancer(CoeMixerEnhancer *enhancer) {
  mixerEnhancer_ = enhancer;
}

void MultistreamDock::OnSwitchTab(int index) {
  if (!pages_ || index < 0 || index >= pages_->count()) return;
  pages_->setCurrentIndex(index);
  for (int i = 0; i < static_cast<int>(tabButtons_.size()); ++i) {
    tabButtons_[i]->setProperty("active", i == index);
    RepolishWidget(tabButtons_[i]);
  }
}

QWidget *MultistreamDock::BuildStreamTab() {
  auto *page = new QWidget(this);
  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(0, 2, 0, 0);
  root->setSpacing(8);

  // Card 1: Título & Jogo da Live (linguagem idêntica ao site)
  auto *metaCard = new QFrame(page);
  metaCard->setObjectName(QStringLiteral("coeSurfaceCard"));
  auto *ml = new QVBoxLayout(metaCard);
  ml->setContentsMargins(10, 9, 10, 9);
  ml->setSpacing(6);

  auto *mTop = new QHBoxLayout();
  auto *mLbl = new QLabel(
      QStringLiteral("<b style='color:#ffffff; font-size:11px;'>Título e Jogo da Live</b>"),
      metaCard);
  metaPlatformCombo_ = new QComboBox(metaCard);
  metaPlatformCombo_->addItem(QStringLiteral("Todas as Redes"), QStringLiteral("all"));
  metaPlatformCombo_->addItem(QStringLiteral("Twitch"), QStringLiteral("twitch"));
  metaPlatformCombo_->addItem(QStringLiteral("YouTube"), QStringLiteral("youtube"));
  metaPlatformCombo_->addItem(QStringLiteral("Kick"), QStringLiteral("kick"));
  metaPlatformCombo_->addItem(QStringLiteral("TikTok"), QStringLiteral("tiktok"));
  metaPlatformCombo_->setMaximumWidth(122);
  mTop->addWidget(mLbl, 1);
  mTop->addWidget(metaPlatformCombo_);
  ml->addLayout(mTop);

  metaTitleEdit_ = new QLineEdit(metaCard);
  metaTitleEdit_->setPlaceholderText(
      QStringLiteral("Ex.: MARATONA AO VIVO! Cada apoio soma tempo..."));
  ml->addWidget(metaTitleEdit_);

  auto *catRow = new QHBoxLayout();
  catRow->setSpacing(6);
  metaCategoryEdit_ = new QLineEdit(metaCard);
  metaCategoryEdit_->setPlaceholderText(QStringLiteral("Jogo ou assunto (ex.: GTA VI, Conversando)"));
  auto *applyMetaBtn = new QPushButton(QStringLiteral("Salvar"), metaCard);
  applyMetaBtn->setObjectName(QStringLiteral("coePrimaryBtn"));
  connect(applyMetaBtn, &QPushButton::clicked, this, &MultistreamDock::OnApplyMetaClicked);
  catRow->addWidget(metaCategoryEdit_, 1);
  catRow->addWidget(applyMetaBtn);
  ml->addLayout(catRow);

  metaStatusLabel_ = new QLabel(QString(), metaCard);
  metaStatusLabel_->setVisible(false);
  ml->addWidget(metaStatusLabel_);

  root->addWidget(metaCard);

  // Cabeçalho Multistream + Controles Globais
  auto *header = new QHBoxLayout();
  header->setContentsMargins(2, 2, 2, 0);
  auto *title = new QLabel(
      QStringLiteral("<b style='color:#ffffff; font-size:11px;'>Suas Redes Simultâneas</b>"), page);
  summaryLabel_ = new QLabel(QStringLiteral("0 conectadas"), page);
  summaryLabel_->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 10px; font-weight: 600;"));
  header->addWidget(title);
  header->addStretch(1);
  header->addWidget(summaryLabel_);
  root->addLayout(header);

  auto *actions = new QHBoxLayout();
  actions->setSpacing(6);

  auto *addBtn = new QPushButton(QStringLiteral("+ Adicionar Rede"), page);
  addBtn->setObjectName(QStringLiteral("coePrimaryBtn"));
  connect(addBtn, &QPushButton::clicked, this, &MultistreamDock::OnAddTargetClicked);

  auto *startAllBtn = new QPushButton(QStringLiteral("Entrar em Todas"), page);
  startAllBtn->setObjectName(QStringLiteral("coeEmeraldBtn"));
  connect(startAllBtn, &QPushButton::clicked, this, &MultistreamDock::OnStartAllClicked);

  auto *stopAllBtn = new QPushButton(QStringLiteral("Parar"), page);
  stopAllBtn->setObjectName(QStringLiteral("coeDangerBtn"));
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
  root->setContentsMargins(0, 2, 0, 0);
  root->setSpacing(7);

  // Barra superior de status + botão para abrir/recolher configuração do Token COE
  auto *statusBar = new QHBoxLayout();
  statusBar->setContentsMargins(2, 0, 2, 0);

  coeConnLabel_ = new QLabel(
      studioClient_->AlertToken().isEmpty() ? QStringLiteral("Cole seu Token do Estúdio abaixo")
                                            : QStringLiteral("Conectando ao Estúdio..."),
      page);
  coeConnLabel_->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 10px; font-weight: 600;"));

  toggleConnSetupBtn_ = new QPushButton(
      studioClient_->AlertToken().isEmpty() ? QStringLiteral("Configurar") : QStringLiteral("Token"),
      page);
  toggleConnSetupBtn_->setObjectName(QStringLiteral("coeSecondaryBtn"));
  toggleConnSetupBtn_->setStyleSheet(QStringLiteral(
      "QPushButton { background: #11152b; color: #c6cbff; border: 1px solid #212747; "
      "border-radius: 6px; padding: 3px 8px; font-size: 10px; font-weight: 700; }"
      "QPushButton:hover { border-color: #6c6df5; color: #ffffff; }"));

  statusBar->addWidget(coeConnLabel_, 1);
  statusBar->addWidget(toggleConnSetupBtn_);
  root->addLayout(statusBar);

  // Card retrátil de conexão com o COE Streamers (some automaticamente assim que conecta!)
  connCard_ = new QFrame(page);
  connCard_->setObjectName(QStringLiteral("coeSurfaceCard"));
  connCard_->setVisible(studioClient_->AlertToken().isEmpty());
  auto *cl = new QVBoxLayout(connCard_);
  cl->setContentsMargins(9, 8, 9, 8);
  cl->setSpacing(6);

  coeUrlEdit_ = new QLineEdit(studioClient_->BaseUrl(), connCard_);
  coeUrlEdit_->setPlaceholderText(QStringLiteral("Endereço do Estúdio (ex.: http://127.0.0.1:3340)"));

  auto *tokRow = new QHBoxLayout();
  tokRow->setSpacing(6);
  coeTokenEdit_ = new QLineEdit(studioClient_->AlertToken(), connCard_);
  coeTokenEdit_->setEchoMode(QLineEdit::Password);
  coeTokenEdit_->setPlaceholderText(QStringLiteral("Cole seu Token único do COE"));
  auto *connBtn = new QPushButton(QStringLiteral("Conectar"), connCard_);
  connBtn->setObjectName(QStringLiteral("coePrimaryBtn"));
  connect(connBtn, &QPushButton::clicked, this, &MultistreamDock::OnConnectCoeClicked);
  tokRow->addWidget(coeTokenEdit_, 1);
  tokRow->addWidget(connBtn);

  cl->addWidget(coeUrlEdit_);
  cl->addLayout(tokRow);
  root->addWidget(connCard_);

  connect(toggleConnSetupBtn_, &QPushButton::clicked, this, [this]() {
    connCard_->setVisible(!connCard_->isVisible());
  });

  // Pílulas de filtro clicáveis iguais ao website ("Todos Juntos", "Twitch", "YouTube", "Kick", "Pix")
  auto *pillsRow = new QHBoxLayout();
  pillsRow->setSpacing(4);

  const std::vector<std::pair<QString, QString>> filters = {
      {QStringLiteral("all"), QStringLiteral("Todos Juntos")},
      {QStringLiteral("twitch"), QStringLiteral("Twitch")},
      {QStringLiteral("youtube"), QStringLiteral("YouTube")},
      {QStringLiteral("kick"), QStringLiteral("Kick")},
      {QStringLiteral("pix"), QStringLiteral("Pix")},
  };

  for (const auto &f : filters) {
    auto *pill = new QPushButton(f.second, page);
    pill->setObjectName(QStringLiteral("coeFilterPill"));
    pill->setCursor(Qt::PointingHandCursor);
    pill->setProperty("active", f.first == activeChatFilter_);
    const QString key = f.first;
    connect(pill, &QPushButton::clicked, this, [this, key]() { OnSelectChatFilter(key); });
    chatFilterPills_.emplace_back(key, pill);
    pillsRow->addWidget(pill);
  }
  pillsRow->addStretch(1);
  root->addLayout(pillsRow);

  // Área de mensagens com o mesmo visual dark glass do site
  chatView_ = new QTextBrowser(page);
  chatView_->setObjectName(QStringLiteral("coeChatBrowser"));
  chatView_->setOpenExternalLinks(false);
  chatView_->setHtml(QStringLiteral(
      "<div style='color:#9198bf; padding:14px 10px; line-height:1.45;'>"
      "<b style='color:#ffffff;'>Todos os seus chats em um só lugar</b><br/>"
      "Cole o Token do seu Estúdio COE para ler mensagens da Twitch, YouTube, Kick e alertas de Pix com Susto sem trocar de janela."
      "</div>"));
  root->addWidget(chatView_, 1);

  return page;
}

QWidget *MultistreamDock::BuildStudioTab() {
  auto *page = new QWidget(this);
  auto *root = new QVBoxLayout(page);
  root->setContentsMargins(0, 2, 0, 0);
  root->setSpacing(8);

  // 1. Placar de Audiência Somada (Glow Card igual ao cockpit do website)
  auto *audCard = new QFrame(page);
  audCard->setObjectName(QStringLiteral("coeGlowCard"));
  auto *al = new QVBoxLayout(audCard);
  al->setContentsMargins(12, 10, 12, 10);
  al->setSpacing(4);

  auto *audEyebrow = new QLabel(QStringLiteral("PÚBLICO TOTAL ASSISTINDO AGORA"), audCard);
  audEyebrow->setStyleSheet(
      QStringLiteral("color: #8a8fff; font-size: 9px; font-weight: 800; letter-spacing: 0.6px;"));
  viewersTotalLabel_ = new QLabel(QStringLiteral("0 pessoas ao vivo"), audCard);
  viewersTotalLabel_->setStyleSheet(
      QStringLiteral("color: #ffffff; font-size: 20px; font-weight: 800;"));
  viewersBreakdownLabel_ =
      new QLabel(QStringLiteral("Twitch: 0  •  YouTube: 0  •  Kick: 0"), audCard);
  viewersBreakdownLabel_->setStyleSheet(QStringLiteral("color: #b7bddc; font-size: 11px;"));

  al->addWidget(audEyebrow);
  al->addWidget(viewersTotalLabel_);
  al->addWidget(viewersBreakdownLabel_);
  root->addWidget(audCard);

  // 2. Automação 1-Clique do OBS (sem duplicar os painéis nativos de Mixer, Cenas e Fontes!)
  auto *autoCard = new QFrame(page);
  autoCard->setObjectName(QStringLiteral("coeSurfaceCard"));
  auto *acl = new QVBoxLayout(autoCard);
  acl->setContentsMargins(11, 10, 11, 10);
  acl->setSpacing(7);

  auto *autoHeader = new QHBoxLayout();
  auto *autoTitle = new QLabel(
      QStringLiteral("<b style='color:#ffffff; font-size:11px;'>Preparar OBS em 1 Clique</b>"),
      autoCard);
  activeScenePillLabel_ = new QLabel(QStringLiteral("Cena: -"), autoCard);
  activeScenePillLabel_->setStyleSheet(
      QStringLiteral("color: #34d399; font-size: 10px; font-weight: 700;"));
  autoHeader->addWidget(autoTitle);
  autoHeader->addStretch(1);
  autoHeader->addWidget(activeScenePillLabel_);
  acl->addLayout(autoHeader);

  auto *autoDesc = new QLabel(
      QStringLiteral("Usamos os próprios painéis nativos de Cenas, Fontes e Mixer de Áudio do seu OBS — turbinados com automação inteligente:"),
      autoCard);
  autoDesc->setWordWrap(true);
  autoDesc->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 10px;"));
  acl->addWidget(autoDesc);

  auto *scenesBtn =
      new QPushButton(QStringLiteral("🎬 Montar Cenas (Pré Live → Live → Encerramento)"), autoCard);
  scenesBtn->setObjectName(QStringLiteral("coePrimaryBtn"));
  connect(scenesBtn, &QPushButton::clicked, this, &MultistreamDock::OnBuildStandardScenesClicked);
  acl->addWidget(scenesBtn);

  auto *mixerBtn = new QPushButton(
      QStringLiteral("🎛️ Abrir COE Áudio no Mixer Nativo do OBS (-1 dB & VOD)"), autoCard);
  mixerBtn->setObjectName(QStringLiteral("coeSecondaryBtn"));
  connect(mixerBtn, &QPushButton::clicked, this, &MultistreamDock::OnOpenNativeObsMixerClicked);
  acl->addWidget(mixerBtn);

  root->addWidget(autoCard);

  // 3. Saúde da Transmissão no OBS + Redes Ativas
  auto *healthCard = new QFrame(page);
  healthCard->setObjectName(QStringLiteral("coeSurfaceCard"));
  auto *hl = new QVBoxLayout(healthCard);
  hl->setContentsMargins(11, 10, 11, 10);
  hl->setSpacing(6);

  auto *grid = new QGridLayout();
  grid->setSpacing(6);
  obsFpsLabel_ = new QLabel(QStringLiteral("Fluidez: -- FPS"), healthCard);
  obsFpsLabel_->setStyleSheet(QStringLiteral("color: #34d399; font-size: 11px; font-weight: 700;"));
  obsSkippedLabel_ = new QLabel(QStringLiteral("Quedas: 0"), healthCard);
  obsSkippedLabel_->setStyleSheet(QStringLiteral("color: #d6daef; font-size: 11px;"));
  obsLiveTimeLabel_ = new QLabel(QStringLiteral("OBS Principal: Pronto para iniciar"), healthCard);
  obsLiveTimeLabel_->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 10px;"));

  grid->addWidget(obsFpsLabel_, 0, 0);
  grid->addWidget(obsSkippedLabel_, 0, 1);
  grid->addWidget(obsLiveTimeLabel_, 1, 0, 1, 2);
  hl->addLayout(grid);

  outputsStatsLabel_ = new QLabel(QStringLiteral("Nenhuma plataforma transmitindo no momento."), healthCard);
  outputsStatsLabel_->setWordWrap(true);
  outputsStatsLabel_->setStyleSheet(QStringLiteral(
      "color: #b7bddc; font-size: 10px; border-top: 1px solid #212747; padding-top: 6px;"));
  hl->addWidget(outputsStatsLabel_);

  root->addWidget(healthCard);
  root->addStretch(1);
  return page;
}

void MultistreamDock::RefreshFromManager() {
  SyncCardsStructure();
  UpdateStatsView();
}

void MultistreamDock::RefreshScenesFromObs() {
  if (activeScenePillLabel_) {
    activeScenePillLabel_->setText(
        QStringLiteral("No Ar: %1").arg(CoeScenesBuilder::CurrentSceneName()));
  }
  if (mixerEnhancer_) {
    mixerEnhancer_->ScheduleRefreshChannels();
  }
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
    metaStatusLabel_->setText(QStringLiteral("Escreva um título para sua live primeiro."));
    metaStatusLabel_->setStyleSheet(QStringLiteral("color: #fbbf24; font-size: 10px;"));
    metaStatusLabel_->setVisible(true);
    return;
  }
  metaStatusLabel_->setText(QStringLiteral("Salvando título e jogo..."));
  metaStatusLabel_->setStyleSheet(QStringLiteral("color: #9198bf; font-size: 10px;"));
  metaStatusLabel_->setVisible(true);
  studioClient_->ApplyStreamMeta(platform, title, category);
}

void MultistreamDock::OnConnectCoeClicked() {
  studioClient_->SaveConfig(coeUrlEdit_->text(), coeTokenEdit_->text());
  studioClient_->ConnectStream();
}

void MultistreamDock::OnSelectChatFilter(const QString &filterKey) {
  activeChatFilter_ = filterKey;
  for (auto &pair : chatFilterPills_) {
    pair.second->setProperty("active", pair.first == filterKey);
    RepolishWidget(pair.second);
  }
  RenderChatMessages();
}

void MultistreamDock::OnBuildStandardScenesClicked() {
  const auto res = CoeScenesBuilder::BuildStandardBroadcastScenes(studioClient_->BaseUrl(),
                                                                  studioClient_->AlertToken());
  RefreshScenesFromObs();
  QMessageBox::information(
      this, QStringLiteral("Cenas Prontas no OBS"),
      res.overlaysAttached
          ? QStringLiteral(
                "Criamos 'Pré Live', 'Live' e 'Encerramento' na ordem certa no painel Cenas do seu OBS, "
                "já com seus Overlays COE conectados!")
          : QStringLiteral(
                "Criamos 'Pré Live', 'Live' e 'Encerramento' na ordem certa no painel Cenas do seu OBS!\n\n"
                "Dica: conecte seu Token na aba Multichat e clique novamente quando quiser inserir seus Overlays automaticamente."));
}

void MultistreamDock::OnOpenNativeObsMixerClicked() {
  if (mixerEnhancer_) {
    mixerEnhancer_->RevealObsNativeMixer(true);
  }
}

void MultistreamDock::RenderChatMessages() {
  QString html;
  for (const auto &m : chatMessages_) {
    if (activeChatFilter_ != QStringLiteral("all") && m.platform != activeChatFilter_) continue;
    const QString rowStyle =
        m.isHighlight
            ? QStringLiteral(
                  "background: rgba(16,185,129,0.16); border: 1px solid rgba(16,185,129,0.40); "
                  "padding: 5px 7px; border-radius: 7px; margin-bottom: 6px;")
            : QStringLiteral(
                  "background: #11152b; padding: 5px 7px; border-radius: 7px; margin-bottom: 5px;");
    const QString badgeColor = PlatformBadgeColor(m.platform);
    const QString shortTag = PlatformShortLabel(m.platform);
    html += QStringLiteral(
                "<div style='%1'>"
                "<span style='color:#6d749c; font-size:9px;'>%2</span> "
                "<span style='background:%3; color:#050713; font-weight:800; font-size:9px; "
                "padding:1px 5px; border-radius:3px;'>%4</span> "
                "<b style='color:%5;'>%6:</b> <span style='color:#e9ebf8;'>%7</span>"
                "</div>")
                .arg(rowStyle, m.timestamp, badgeColor, shortTag,
                     m.color.isEmpty() ? QStringLiteral("#ffffff") : m.color,
                     m.author.toHtmlEscaped(), m.message.toHtmlEscaped());
  }
  if (html.isEmpty()) {
    html = QStringLiteral(
        "<div style='color:#6d749c; padding:14px 10px;'>Nenhuma mensagem recebida neste filtro ainda.</div>");
  }
  chatView_->setHtml(html);
  chatView_->moveCursor(QTextCursor::End);
}

void MultistreamDock::UpdateStatsView() {
  viewersTotalLabel_->setText(QStringLiteral("%1 pessoas ao vivo").arg(lastViewers_.total));
  viewersBreakdownLabel_->setText(
      QStringLiteral("Twitch: %1  •  YouTube: %2  •  Kick: %3")
          .arg(lastViewers_.twitch)
          .arg(lastViewers_.youtube)
          .arg(lastViewers_.kick));

  const double fps = obs_get_active_fps();
  const uint32_t lagged = obs_get_lagged_frames();
  obsFpsLabel_->setText(QStringLiteral("Fluidez: %1 FPS").arg(fps, 0, 'f', 1));
  obsSkippedLabel_->setText(QStringLiteral("Quedas de vídeo: %1").arg(lagged));

  const bool obsStreaming = obs_frontend_streaming_active();
  obsLiveTimeLabel_->setText(
      obsStreaming ? QStringLiteral("Transmissão Principal do OBS: ● NO AR")
                   : QStringLiteral("Transmissão Principal do OBS: Pronta"));
  obsLiveTimeLabel_->setStyleSheet(
      obsStreaming ? QStringLiteral("color: #34d399; font-size: 10px; font-weight: 700;")
                   : QStringLiteral("color: #9198bf; font-size: 10px;"));

  if (activeScenePillLabel_) {
    activeScenePillLabel_->setText(
        QStringLiteral("No Ar: %1").arg(CoeScenesBuilder::CurrentSceneName()));
  }

  const auto statuses = MultistreamManager::Instance().GetStatuses();
  int liveCount = 0;
  QString outLines;
  for (const auto &s : statuses) {
    if (s.active) ++liveCount;
    outLines +=
        QStringLiteral("• <b style='color:#e9ebf8;'>%1</b>: %2<br/>")
            .arg(QString::fromStdString(s.name).toHtmlEscaped(),
                 s.active
                     ? QStringLiteral("<span style='color:#34d399; font-weight:700;'>NO AR (%1 kbps)</span>")
                           .arg(s.bitrateKbps)
                     : QStringLiteral("<span style='color:#6d749c;'>Aguardando</span>"));
  }
  outputsStatsLabel_->setText(
      outLines.isEmpty() ? QStringLiteral("Adicione suas redes na aba Transmissão.") : outLines);

  // Atualiza pílula de status no topo do Dock
  const bool anyLive = obsStreaming || liveCount > 0;
  headerLiveDot_->setStyleSheet(anyLive ? QStringLiteral("color: #10b981; font-size: 12px;")
                                        : QStringLiteral("color: #6c6df5; font-size: 11px;"));
  headerStatusPill_->setText(
      liveCount > 0 ? QStringLiteral("NO AR • %1 rede(s)").arg(liveCount)
                    : (obsStreaming ? QStringLiteral("OBS NO AR") : QStringLiteral("Estúdio Pronto")));
  headerStatusPill_->setStyleSheet(
      anyLive
          ? QStringLiteral(
                "background-color: rgba(16,185,129,0.18); color: #6ee7b7; "
                "border: 1px solid rgba(16,185,129,0.55); border-radius: 9px; padding: 2px 8px; "
                "font-size: 10px; font-weight: 800;")
          : QStringLiteral(
                "background-color: #11152b; color: #b7bddc; border: 1px solid #212747; "
                "border-radius: 9px; padding: 2px 8px; font-size: 10px; font-weight: 700;"));
}

void MultistreamDock::OnCheckUpdatesClicked() {
  checkUpdateBtn_->setEnabled(false);
  versionStatusLabel_->setText(QStringLiteral("Buscando atualização..."));
  updater_->CheckForUpdates(true);
}

void MultistreamDock::OnInstallUpdateClicked() {
  if (obs_frontend_streaming_active() || MultistreamManager::Instance().HasActiveOutputs()) {
    QMessageBox::warning(
        this, QStringLiteral("Transmissão ao vivo ativa"),
        QStringLiteral("Encerre sua live antes de atualizar o plugin COE Studio."));
    return;
  }
  if (pendingUpdateUrl_.isEmpty()) return;
  updater_->DownloadAndInstall(pendingUpdateUrl_, pendingUpdateVersion_);
}

void MultistreamDock::OnPollLiveStats() {
  UpdateStatsView();
  // Atualização IN-PLACE: nunca destrói botões sob o cursor durante o polling de 1.5s!
  UpdateCardsLiveMetricsInPlace();
}

void MultistreamDock::SyncCardsStructure() {
  const auto targets = MultistreamManager::Instance().GetTargetsSnapshot();

  // Fingerprint estrutural para saber se precisamos reconstruir widgets ou apenas atualizar textos in-place
  std::vector<std::string> nextFingerprint;
  nextFingerprint.reserve(targets.size());
  for (const auto &t : targets) {
    nextFingerprint.push_back(t.id + "|" + t.platform + "|" + t.name + "|" +
                              (t.enabled ? "1" : "0") + "|" +
                              FriendlyTargetSummary(t).toStdString());
  }

  if (nextFingerprint == renderedTargetFingerprint_ &&
      cardWidgetsById_.size() == targets.size() && !targets.empty()) {
    UpdateCardsLiveMetricsInPlace();
    return;
  }

  renderedTargetFingerprint_ = std::move(nextFingerprint);
  cardWidgetsById_.clear();

  while (cardsLayout_->count() > 0) {
    QLayoutItem *item = cardsLayout_->takeAt(0);
    if (item->widget()) item->widget()->deleteLater();
    delete item;
  }

  if (targets.empty()) {
    summaryLabel_->setText(QStringLiteral("0 conectadas"));
    auto *empty = new QLabel(
        QStringLiteral(
            "<b style='color:#ffffff;'>Transmita em várias redes ao mesmo tempo</b><br/>"
            "<span style='color:#9198bf;'>Clique em <b>+ Adicionar Rede</b> acima para ligar Twitch, YouTube, Kick ou TikTok sem pesar no seu PC.</span>"),
        cardsContainer_);
    empty->setWordWrap(true);
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet(QStringLiteral(
        "background: #0b0e20; padding: 16px 12px; border: 1px dashed #2e355a; "
        "border-radius: 12px; font-size: 11px;"));
    cardsLayout_->addWidget(empty);
    cardsLayout_->addStretch(1);
    return;
  }

  for (const auto &t : targets) {
    const auto &preset = FindPreset(t.platform);

    auto *card = new QFrame(cardsContainer_);
    card->setObjectName(QStringLiteral("coeIdleCard"));

    auto *cl = new QVBoxLayout(card);
    cl->setContentsMargins(10, 9, 10, 9);
    cl->setSpacing(6);

    auto *topRow = new QHBoxLayout();
    auto *nameLbl = new QLabel(
        QStringLiteral("<span style='color:%1; font-size:13px;'>●</span> "
                       "<b style='color:#ffffff; font-size:12px;'>%2</b>")
            .arg(QString::fromUtf8(preset.accentHex),
                 QString::fromStdString(t.name).toHtmlEscaped()),
        card);
    nameLbl->setStyleSheet(QStringLiteral("border: none; background: transparent;"));

    auto *badge = new QLabel(t.enabled ? QStringLiteral("Pronta") : QStringLiteral("Pausada"), card);
    topRow->addWidget(nameLbl, 1);
    topRow->addWidget(badge);
    cl->addLayout(topRow);

    auto *meta = new QLabel(FriendlyTargetSummary(t), card);
    meta->setWordWrap(true);
    meta->setStyleSheet(
        QStringLiteral("border: none; background: transparent; color: #9198bf; font-size: 10px;"));
    cl->addWidget(meta);

    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(6);

    const std::string targetId = t.id;
    auto *toggleBtn = new QPushButton(QStringLiteral("Entrar no Ar"), card);
    toggleBtn->setCursor(Qt::PointingHandCursor);
    connect(toggleBtn, &QPushButton::clicked, this, [targetId]() {
      const auto statuses = MultistreamManager::Instance().GetStatuses();
      bool currentlyActive = false;
      for (const auto &s : statuses) {
        if (s.id == targetId) {
          currentlyActive = s.active;
          break;
        }
      }
      if (currentlyActive) {
        MultistreamManager::Instance().StopTarget(targetId);
      } else {
        MultistreamManager::Instance().StartTarget(targetId);
      }
    });

    auto *editBtn = new QPushButton(QStringLiteral("Ajustar"), card);
    editBtn->setObjectName(QStringLiteral("coeSecondaryBtn"));
    connect(editBtn, &QPushButton::clicked, this, [this, targetId]() {
      const auto snap = MultistreamManager::Instance().GetTargetsSnapshot();
      const MultistreamTarget *found = nullptr;
      for (const auto &item : snap) {
        if (item.id == targetId) {
          found = &item;
          break;
        }
      }
      if (!found) return;
      TargetEditorDialog dlg(found, this);
      if (dlg.exec() == QDialog::Accepted) {
        MultistreamManager::Instance().UpsertTarget(dlg.BuildTarget());
      }
    });

    auto *delBtn = new QPushButton(QStringLiteral("✕"), card);
    delBtn->setObjectName(QStringLiteral("coeGhostIconBtn"));
    delBtn->setMaximumWidth(28);
    delBtn->setToolTip(QStringLiteral("Remover esta rede"));
    connect(delBtn, &QPushButton::clicked, this, [this, targetId, name = t.name]() {
      const auto answer = QMessageBox::question(
          this, QStringLiteral("Remover plataforma"),
          QStringLiteral("Remover '%1' das suas redes no OBS?").arg(QString::fromStdString(name)));
      if (answer == QMessageBox::Yes) {
        MultistreamManager::Instance().RemoveTarget(targetId);
      }
    });

    btnRow->addWidget(toggleBtn, 1);
    btnRow->addWidget(editBtn);
    btnRow->addWidget(delBtn);
    cl->addLayout(btnRow);

    cardsLayout_->addWidget(card);

    TargetCardWidgets refs;
    refs.card = card;
    refs.statusBadge = badge;
    refs.metaLabel = meta;
    refs.toggleBtn = toggleBtn;
    refs.lastLiveState = false;
    refs.lastEnabledState = t.enabled;
    cardWidgetsById_[targetId] = refs;
  }

  cardsLayout_->addStretch(1);
  UpdateCardsLiveMetricsInPlace();
}

void MultistreamDock::UpdateCardsLiveMetricsInPlace() {
  const auto targets = MultistreamManager::Instance().GetTargetsSnapshot();
  if (targets.size() != cardWidgetsById_.size()) {
    SyncCardsStructure();
    return;
  }

  const auto statuses = MultistreamManager::Instance().GetStatuses();
  std::unordered_map<std::string, TargetRuntimeStatus> statusMap;
  int liveCount = 0;
  for (const auto &st : statuses) {
    statusMap[st.id] = st;
    if (st.active) ++liveCount;
  }

  summaryLabel_->setText(
      liveCount > 0
          ? QStringLiteral("%1 no ar de %2").arg(liveCount).arg(targets.size())
          : QStringLiteral("%1 configurada(s)").arg(targets.size()));

  for (const auto &t : targets) {
    auto wIt = cardWidgetsById_.find(t.id);
    if (wIt == cardWidgetsById_.end()) continue;
    TargetCardWidgets &w = wIt->second;

    const auto stIt = statusMap.find(t.id);
    const bool isLive = stIt != statusMap.end() && stIt->second.active;
    const bool reconnecting = stIt != statusMap.end() && stIt->second.reconnecting;
    const int curBitrate = stIt != statusMap.end() ? stIt->second.bitrateKbps : 0;
    const int dropped = stIt != statusMap.end() ? stIt->second.droppedFrames : 0;

    const QString desiredObjName =
        isLive ? QStringLiteral("coeLiveCard") : QStringLiteral("coeIdleCard");
    if (w.card->objectName() != desiredObjName) {
      w.card->setObjectName(desiredObjName);
      RepolishWidget(w.card);
    }

    if (isLive) {
      w.statusBadge->setText(
          reconnecting
              ? QStringLiteral("Reconectando...")
              : QStringLiteral("● NO AR • %1 kbps").arg(curBitrate > 0 ? curBitrate : t.bitrateKbps));
      w.statusBadge->setStyleSheet(QStringLiteral(
          "background: #10b981; color: #051b14; font-weight: 800; font-size: 10px; "
          "border-radius: 5px; padding: 2px 7px; border: none;"));
    } else {
      w.statusBadge->setText(t.enabled ? QStringLiteral("Pronta") : QStringLiteral("Desativada"));
      w.statusBadge->setStyleSheet(QStringLiteral(
          "background: #181d38; color: #b7bddc; font-weight: 600; font-size: 10px; "
          "border-radius: 5px; padding: 2px 7px; border: 1px solid #2e355a;"));
    }

    QString metaText = FriendlyTargetSummary(t);
    if (isLive && dropped > 0) {
      metaText += QStringLiteral(" • %1 quadros perdidos").arg(dropped);
    }
    w.metaLabel->setText(metaText);

    w.toggleBtn->setEnabled(t.enabled || isLive);
    w.toggleBtn->setText(isLive ? QStringLiteral("Encerrar Rede") : QStringLiteral("Entrar no Ar"));
    const QString desiredBtnObj =
        isLive ? QStringLiteral("coeDangerBtn") : QStringLiteral("coePrimaryBtn");
    if (w.toggleBtn->objectName() != desiredBtnObj) {
      w.toggleBtn->setObjectName(desiredBtnObj);
      RepolishWidget(w.toggleBtn);
    }
  }
}

} // namespace coe

#include "multistream-dock.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QUuid>
#include <QVBoxLayout>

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
    resolutionCombo_->setCurrentIndex(3); // 1080x1920 vertical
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
// MultistreamDock
// ─────────────────────────────────────────────────────────────────────────────

MultistreamDock::MultistreamDock(QWidget *parent) : QWidget(parent) {
  setObjectName("coeMultistreamDockWidget");
  setMinimumWidth(280);

  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(8, 8, 8, 8);
  root->setSpacing(8);

  // Cabeçalho
  auto *header = new QHBoxLayout();
  auto *title = new QLabel("<b>COE Multistream</b>", this);
  summaryLabel_ = new QLabel("0 plataformas", this);
  summaryLabel_->setStyleSheet("color: #94a3b8; font-size: 11px;");
  header->addWidget(title);
  header->addStretch(1);
  header->addWidget(summaryLabel_);
  root->addLayout(header);

  // Barra de ações principais
  auto *actions = new QHBoxLayout();
  actions->setSpacing(6);

  auto *addBtn = new QPushButton("+ Plataforma", this);
  addBtn->setStyleSheet(
      "QPushButton { background: #6c6df5; color: white; font-weight: bold; border-radius: 6px; padding: 5px 10px; }"
      "QPushButton:hover { background: #5b5ce6; }");
  connect(addBtn, &QPushButton::clicked, this, &MultistreamDock::OnAddTargetClicked);

  auto *startAllBtn = new QPushButton("Iniciar Todas", this);
  startAllBtn->setStyleSheet(
      "QPushButton { background: #10b981; color: #051b14; font-weight: bold; border-radius: 6px; padding: 5px 8px; }"
      "QPushButton:hover { background: #34d399; }");
  connect(startAllBtn, &QPushButton::clicked, this, &MultistreamDock::OnStartAllClicked);

  auto *stopAllBtn = new QPushButton("Parar", this);
  stopAllBtn->setStyleSheet(
      "QPushButton { background: #ef4444; color: white; font-weight: bold; border-radius: 6px; padding: 5px 8px; }"
      "QPushButton:hover { background: #f87171; }");
  connect(stopAllBtn, &QPushButton::clicked, this, &MultistreamDock::OnStopAllClicked);

  actions->addWidget(addBtn, 1);
  actions->addWidget(startAllBtn);
  actions->addWidget(stopAllBtn);
  root->addLayout(actions);

  // Área rolável de cards de plataformas
  auto *scroll = new QScrollArea(this);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);

  cardsContainer_ = new QWidget(scroll);
  cardsLayout_ = new QVBoxLayout(cardsContainer_);
  cardsLayout_->setContentsMargins(0, 0, 0, 0);
  cardsLayout_->setSpacing(8);
  cardsLayout_->addStretch(1);

  scroll->setWidget(cardsContainer_);
  root->addWidget(scroll, 1);

  // Dica rodapé
  auto *footer = new QLabel(
      "Sincronizado com o painel COE Streamers (/painel/multistream)", this);
  footer->setWordWrap(true);
  footer->setStyleSheet("color: #64748b; font-size: 10px;");
  root->addWidget(footer);

  // Timer leve de 1.5s para atualizar bitrate/status ao vivo
  statsTimer_ = new QTimer(this);
  statsTimer_->setInterval(1500);
  connect(statsTimer_, &QTimer::timeout, this, &MultistreamDock::OnPollLiveStats);
  statsTimer_->start();

  RebuildCards();
}

void MultistreamDock::RefreshFromManager() {
  RebuildCards();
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

void MultistreamDock::OnPollLiveStats() {
  const auto statuses = MultistreamManager::Instance().GetStatuses();
  bool anyActive = false;
  for (const auto &s : statuses) {
    if (s.active || s.reconnecting) {
      anyActive = true;
      break;
    }
  }
  if (anyActive) {
    RebuildCards();
  }
}

void MultistreamDock::RebuildCards() {
  // Limpa cards antigos com segurança
  while (cardsLayout_->count() > 0) {
    QLayoutItem *item = cardsLayout_->takeAt(0);
    if (item->widget()) {
      item->widget()->deleteLater();
    }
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
        "color: #94a3b8; font-size: 11px; padding: 18px 8px; border: 1px dashed #334155; border-radius: 8px;");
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
    cl->setContentsMargins(8, 8, 8, 8);
    cl->setSpacing(5);

    // Linha 1: Nome + status badge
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

    // Linha 2: Resumo técnico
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

    // Linha 3: Botões (Iniciar/Parar, Editar, Remover)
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

#include "coe-scenes-panel.hpp"

#include <obs.h>
#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

#include <string>
#include <vector>

namespace coe {

namespace {

struct SceneItemInfo {
  int64_t itemId = 0;
  std::string name;
  bool visible = false;
  bool locked = false;
};

bool EnumSceneItemsCallback(obs_scene_t *, obs_sceneitem_t *item, void *param) {
  auto *list = static_cast<std::vector<SceneItemInfo> *>(param);
  if (!item) return true;
  obs_source_t *src = obs_sceneitem_get_source(item);
  if (!src) return true;

  SceneItemInfo info;
  info.itemId = obs_sceneitem_get_id(item);
  const char *n = obs_source_get_name(src);
  info.name = n ? n : "Fonte";
  info.visible = obs_sceneitem_visible(item);
  info.locked = obs_sceneitem_locked(item);
  list->push_back(std::move(info));
  return true;
}

obs_scene_t *EnsureSceneByName(const char *sceneName) {
  obs_source_t *existing = obs_get_source_by_name(sceneName);
  if (existing) {
    obs_scene_t *scene = obs_scene_from_source(existing);
    if (scene) {
      obs_scene_get_ref(scene);
      obs_source_release(existing);
      return scene;
    }
    obs_source_release(existing);
  }
  return obs_scene_create(sceneName);
}

void EnsureBrowserSourceInScene(obs_scene_t *scene, const char *sourceName,
                                const std::string &url) {
  if (!scene || url.empty()) return;

  obs_source_t *src = obs_get_source_by_name(sourceName);
  if (src) {
    obs_data_t *settings = obs_source_get_settings(src);
    obs_data_set_string(settings, "url", url.c_str());
    obs_data_set_int(settings, "width", 1920);
    obs_data_set_int(settings, "height", 1080);
    obs_source_update(src, settings);
    obs_data_release(settings);

    if (!obs_scene_find_source(scene, sourceName)) {
      obs_scene_add(scene, src);
    }
    obs_source_release(src);
    return;
  }

  obs_data_t *settings = obs_data_create();
  obs_data_set_string(settings, "url", url.c_str());
  obs_data_set_int(settings, "width", 1920);
  obs_data_set_int(settings, "height", 1080);
  obs_data_set_bool(settings, "reroute_audio", true);
  obs_source_t *created = obs_source_create("browser_source", sourceName, settings, nullptr);
  obs_data_release(settings);
  if (created) {
    obs_scene_add(scene, created);
    obs_source_release(created);
  }
}

} // namespace

CoeScenesPanel::CoeScenesPanel(QWidget *parent) : QWidget(parent) {
  auto *root = new QVBoxLayout(this);
  root->setContentsMargins(6, 6, 6, 6);
  root->setSpacing(8);

  auto *header = new QHBoxLayout();
  auto *title = new QLabel("<b>Cenas & Fontes do OBS</b>", this);
  activeSceneLabel_ = new QLabel("Cena: -", this);
  activeSceneLabel_->setStyleSheet("color: #34d399; font-size: 10px; font-weight: bold;");
  header->addWidget(title);
  header->addStretch(1);
  header->addWidget(activeSceneLabel_);
  root->addLayout(header);

  auto *actions = new QHBoxLayout();
  actions->setSpacing(6);

  auto *setupBtn = new QPushButton("Criar Cenas na Ordem (Pré Live → Live → Fim)", this);
  setupBtn->setStyleSheet(
      "QPushButton { background: #6c6df5; color: white; font-weight: bold; border-radius: 6px; padding: 6px 8px; font-size: 10px; }"
      "QPushButton:hover { background: #5b5ce6; }");
  connect(setupBtn, &QPushButton::clicked, this, &CoeScenesPanel::OnSetupStandardScenesClicked);

  auto *refreshBtn = new QPushButton("↻", this);
  refreshBtn->setMaximumWidth(30);
  refreshBtn->setToolTip("Atualizar cenas e fontes");
  refreshBtn->setStyleSheet(
      "QPushButton { background: #334155; color: #e2e8f0; border-radius: 6px; padding: 6px; font-size: 11px; }");
  connect(refreshBtn, &QPushButton::clicked, this, &CoeScenesPanel::RefreshScenesAndSources);

  actions->addWidget(setupBtn, 1);
  actions->addWidget(refreshBtn);
  root->addLayout(actions);

  // Seção 1: Cenas disponíveis
  auto *scenesTitle = new QLabel("Cenas (clique para colocar NO AR):", this);
  scenesTitle->setStyleSheet("color: #94a3b8; font-size: 10px; font-weight: bold;");
  root->addWidget(scenesTitle);

  scenesContainer_ = new QWidget(this);
  scenesLayout_ = new QVBoxLayout(scenesContainer_);
  scenesLayout_->setContentsMargins(0, 0, 0, 0);
  scenesLayout_->setSpacing(4);
  root->addWidget(scenesContainer_);

  // Seção 2: Fontes da cena ativa (Abertas vs Fechadas)
  auto *sourcesTitle = new QLabel("Fontes da cena ativa (Aberta / Fechada):", this);
  sourcesTitle->setStyleSheet("color: #94a3b8; font-size: 10px; font-weight: bold;");
  root->addWidget(sourcesTitle);

  auto *scroll = new QScrollArea(this);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);

  sourcesContainer_ = new QWidget(scroll);
  sourcesLayout_ = new QVBoxLayout(sourcesContainer_);
  sourcesLayout_->setContentsMargins(0, 0, 0, 0);
  sourcesLayout_->setSpacing(5);
  sourcesLayout_->addStretch(1);

  scroll->setWidget(sourcesContainer_);
  root->addWidget(scroll, 1);

  RefreshScenesAndSources();
}

void CoeScenesPanel::SetCoeOverlayConfig(const QString &baseUrl, const QString &alertToken) {
  overlayBaseUrl_ = baseUrl.trimmed();
  while (overlayBaseUrl_.endsWith('/')) overlayBaseUrl_.chop(1);
  alertToken_ = alertToken.trimmed();
}

void CoeScenesPanel::OnSetupStandardScenesClicked() {
  // Cria na ordem exata de transmissão: Pré Live -> Live -> Encerramento
  obs_scene_t *preLive = EnsureSceneByName("Pré Live");
  obs_scene_t *live = EnsureSceneByName("Live");
  obs_scene_t *ending = EnsureSceneByName("Encerramento");

  const bool hasOverlay = !overlayBaseUrl_.isEmpty() && !alertToken_.isEmpty();
  if (hasOverlay) {
    const std::string base = overlayBaseUrl_.toStdString();
    const std::string tok = alertToken_.toStdString();
    if (preLive) {
      EnsureBrowserSourceInScene(preLive, "COE • Tela Pré-Live",
                                 base + "/overlay/scene/" + tok + "?mode=prelive");
    }
    if (live) {
      EnsureBrowserSourceInScene(live, "COE Streamers Overlay",
                                 base + "/overlay/scene/" + tok);
    }
    if (ending) {
      EnsureBrowserSourceInScene(ending, "COE • Tela Encerramento",
                                 base + "/overlay/scene/" + tok + "?mode=ending");
    }
  }

  // Seleciona Pré Live como cena inicial pronta para abrir a transmissão
  if (preLive) {
    obs_frontend_set_current_scene(obs_scene_get_source(preLive));
  }

  if (preLive) obs_scene_release(preLive);
  if (live) obs_scene_release(live);
  if (ending) obs_scene_release(ending);

  blog(LOG_INFO, "[coe-multistream] Cenas padrão criadas na ordem: Pré Live -> Live -> Encerramento.");
  RefreshScenesAndSources();

  QMessageBox::information(
      this, "Cenas Profissionais Prontas",
      hasOverlay
          ? "Cenas 'Pré Live', 'Live' e 'Encerramento' criadas na ordem certa com seus overlays COE!"
          : "Cenas 'Pré Live', 'Live' e 'Encerramento' criadas na ordem certa! Conecte seu Token COE na aba Multichat para adicionar seus overlays automaticamente.");
}

void CoeScenesPanel::RefreshScenesAndSources() {
  // Limpa listas
  while (scenesLayout_->count() > 0) {
    QLayoutItem *it = scenesLayout_->takeAt(0);
    if (it->widget()) it->widget()->deleteLater();
    delete it;
  }
  while (sourcesLayout_->count() > 0) {
    QLayoutItem *it = sourcesLayout_->takeAt(0);
    if (it->widget()) it->widget()->deleteLater();
    delete it;
  }

  obs_source_t *currentSceneSrc = obs_frontend_get_current_scene();
  std::string currentSceneName;
  if (currentSceneSrc) {
    const char *n = obs_source_get_name(currentSceneSrc);
    if (n) currentSceneName = n;
  }
  activeSceneLabel_->setText(
      currentSceneName.empty() ? "Cena: -" : QString("NO AR: %1").arg(QString::fromStdString(currentSceneName)));

  // 1. Lista cenas do OBS
  struct obs_frontend_source_list scenes = {};
  obs_frontend_get_scenes(&scenes);
  for (size_t i = 0; i < scenes.sources.num; ++i) {
    obs_source_t *sc = scenes.sources.array[i];
    if (!sc) continue;
    const char *rawName = obs_source_get_name(sc);
    if (!rawName) continue;
    const std::string sName = rawName;
    const bool isActive = (sName == currentSceneName);

    auto *btn = new QPushButton(
        isActive ? QString("● %1  (NO AR)").arg(QString::fromStdString(sName))
                 : QString::fromStdString(sName),
        scenesContainer_);
    btn->setStyleSheet(
        isActive ? "QPushButton { text-align: left; background: rgba(16, 185, 129, 0.22); color: #6ee7b7; border: 1px solid #10b981; font-weight: bold; border-radius: 6px; padding: 5px 8px; font-size: 11px; }"
                 : "QPushButton { text-align: left; background: rgba(30, 41, 59, 0.55); color: #cbd5e1; border: 1px solid #334155; border-radius: 6px; padding: 5px 8px; font-size: 11px; }");
    connect(btn, &QPushButton::clicked, this, [this, sName]() {
      obs_source_t *target = obs_get_source_by_name(sName.c_str());
      if (target) {
        obs_frontend_set_current_scene(target);
        obs_source_release(target);
      }
      RefreshScenesAndSources();
    });
    scenesLayout_->addWidget(btn);
  }
  obs_frontend_source_list_free(&scenes);

  // 2. Lista fontes da cena ativa (Abertas vs Fechadas)
  std::vector<SceneItemInfo> items;
  if (currentSceneSrc) {
    obs_scene_t *scene = obs_scene_from_source(currentSceneSrc);
    if (scene) {
      obs_scene_enum_items(scene, EnumSceneItemsCallback, &items);
    }
    obs_source_release(currentSceneSrc);
  }

  if (items.empty()) {
    auto *empty = new QLabel("Nenhuma fonte nesta cena ainda.", sourcesContainer_);
    empty->setAlignment(Qt::AlignCenter);
    empty->setStyleSheet("color: #64748b; font-size: 11px; padding: 12px;");
    sourcesLayout_->addWidget(empty);
    sourcesLayout_->addStretch(1);
    return;
  }

  // Mostra do topo para a base (mesma ordem visual do OBS)
  for (auto it = items.rbegin(); it != items.rend(); ++it) {
    const auto &si = *it;
    auto *row = new QFrame(sourcesContainer_);
    row->setStyleSheet(
        si.visible ? "QFrame { background: rgba(16, 185, 129, 0.08); border: 1px solid #1e3a34; border-radius: 6px; }"
                   : "QFrame { background: rgba(15, 23, 42, 0.55); border: 1px solid #1e293b; border-radius: 6px; }");
    auto *rl = new QHBoxLayout(row);
    rl->setContentsMargins(7, 5, 7, 5);
    rl->setSpacing(6);

    auto *nameLbl = new QLabel(QString::fromStdString(si.name), row);
    nameLbl->setStyleSheet(
        si.visible ? "border: none; background: transparent; color: #f1f5f9; font-size: 11px; font-weight: bold;"
                   : "border: none; background: transparent; color: #64748b; font-size: 11px;");

    const int64_t itemId = si.itemId;
    const bool curVis = si.visible;
    auto *visBtn = new QPushButton(curVis ? "Aberta" : "Fechada", row);
    visBtn->setMaximumWidth(64);
    visBtn->setStyleSheet(
        curVis ? "QPushButton { background: #10b981; color: #051b14; font-weight: bold; border-radius: 4px; padding: 2px 6px; font-size: 10px; }"
               : "QPushButton { background: #334155; color: #94a3b8; border-radius: 4px; padding: 2px 6px; font-size: 10px; }");
    connect(visBtn, &QPushButton::clicked, this, [this, itemId, curVis]() {
      obs_source_t *scSrc = obs_frontend_get_current_scene();
      if (scSrc) {
        obs_scene_t *scene = obs_scene_from_source(scSrc);
        obs_sceneitem_t *found = scene ? obs_scene_find_sceneitem_by_id(scene, itemId) : nullptr;
        if (found) {
          obs_sceneitem_set_visible(found, !curVis);
        }
        obs_source_release(scSrc);
      }
      RefreshScenesAndSources();
    });

    const bool curLock = si.locked;
    auto *lockBtn = new QPushButton(curLock ? "🔒" : "🔓", row);
    lockBtn->setMaximumWidth(26);
    lockBtn->setToolTip(curLock ? "Desbloquear fonte" : "Bloquear fonte");
    lockBtn->setStyleSheet(
        "QPushButton { background: transparent; border: 1px solid #334155; border-radius: 4px; padding: 2px; font-size: 10px; }");
    connect(lockBtn, &QPushButton::clicked, this, [this, itemId, curLock]() {
      obs_source_t *scSrc = obs_frontend_get_current_scene();
      if (scSrc) {
        obs_scene_t *scene = obs_scene_from_source(scSrc);
        obs_sceneitem_t *found = scene ? obs_scene_find_sceneitem_by_id(scene, itemId) : nullptr;
        if (found) {
          obs_sceneitem_set_locked(found, !curLock);
        }
        obs_source_release(scSrc);
      }
      RefreshScenesAndSources();
    });

    rl->addWidget(nameLbl, 1);
    rl->addWidget(visBtn);
    rl->addWidget(lockBtn);
    sourcesLayout_->addWidget(row);
  }

  sourcesLayout_->addStretch(1);
}

} // namespace coe

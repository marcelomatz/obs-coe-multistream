#include "coe-scenes-builder.hpp"

#include <obs.h>
#include <obs-frontend-api.h>
#include <obs-module.h>

#include <string>

namespace coe {

namespace {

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

CoeScenesBuilder::BuildResult CoeScenesBuilder::BuildStandardBroadcastScenes(
    const QString &baseUrl, const QString &alertToken) {
  BuildResult res;

  QString cleanUrl = baseUrl.trimmed();
  while (cleanUrl.endsWith('/')) cleanUrl.chop(1);
  const QString cleanTok = alertToken.trimmed();

  obs_scene_t *preLive = EnsureSceneByName("Pré Live");
  obs_scene_t *live = EnsureSceneByName("Live");
  obs_scene_t *ending = EnsureSceneByName("Encerramento");

  const bool hasOverlay = !cleanUrl.isEmpty() && !cleanTok.isEmpty();
  if (hasOverlay) {
    const std::string base = cleanUrl.toStdString();
    const std::string tok = cleanTok.toStdString();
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

  if (preLive) {
    obs_frontend_set_current_scene(obs_scene_get_source(preLive));
  }

  if (preLive) obs_scene_release(preLive);
  if (live) obs_scene_release(live);
  if (ending) obs_scene_release(ending);

  res.ok = true;
  res.overlaysAttached = hasOverlay;
  res.activeSceneName = CurrentSceneName();

  blog(LOG_INFO,
       "[coe-multistream] Cenas prontas na ordem Pré Live -> Live -> Encerramento (overlays=%s).",
       hasOverlay ? "sim" : "nao");
  return res;
}

QString CoeScenesBuilder::CurrentSceneName() {
  obs_source_t *cur = obs_frontend_get_current_scene();
  if (!cur) return QStringLiteral("-");
  const char *n = obs_source_get_name(cur);
  QString out = n ? QString::fromUtf8(n) : QStringLiteral("-");
  obs_source_release(cur);
  return out;
}

} // namespace coe

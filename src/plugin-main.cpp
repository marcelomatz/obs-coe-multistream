#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs-websocket-api.h>

#include <QMetaObject>
#include <QPointer>

#include "coe-audio-panel.hpp"
#include "multistream-dock.hpp"
#include "multistream-manager.hpp"

#include <algorithm>
#include <string>
#include <vector>

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("obs-coe-multistream", "en-US")

namespace {

constexpr const char *kDockId = "coe_multistream_dock";
constexpr const char *kAudioDockId = "coe_audio_dock";
constexpr const char *kPluginVersion = "1.3.1";

obs_websocket_vendor g_vendor = nullptr;
QPointer<coe::MultistreamDock> g_dock;
QPointer<coe::CoeAudioPanel> g_audioDock;

inline std::string SafeStr(const char *ptr) {
  return ptr ? std::string(ptr) : std::string();
}

void on_frontend_event(enum obs_frontend_event event, void *) {
  if (event == OBS_FRONTEND_EVENT_STREAMING_STARTED) {
    coe::MultistreamManager::Instance().OnMainStreamStarted();
  } else if (event == OBS_FRONTEND_EVENT_STREAMING_STOPPING ||
             event == OBS_FRONTEND_EVENT_STREAMING_STOPPED) {
    coe::MultistreamManager::Instance().OnMainStreamStopping();
  } else if (event == OBS_FRONTEND_EVENT_SCENE_CHANGED ||
             event == OBS_FRONTEND_EVENT_SCENE_LIST_CHANGED) {
    if (g_dock) {
      QMetaObject::invokeMethod(g_dock, "RefreshScenesFromObs", Qt::QueuedConnection);
    }
  } else if (event == OBS_FRONTEND_EVENT_EXIT) {
    coe::MultistreamManager::Instance().SetOnChangedCallback(nullptr);
    coe::MultistreamManager::Instance().Shutdown();
  }
}

void handle_sync_targets(obs_data_t *request_data, obs_data_t *response_data, void *) {
  if (!request_data || !response_data) return;

  obs_data_array_t *arr = obs_data_get_array(request_data, "targets");
  std::vector<coe::MultistreamTarget> parsed;
  if (arr) {
    const size_t count = std::min<size_t>(obs_data_array_count(arr), 32);
    parsed.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      obs_data_t *item = obs_data_array_item(arr, i);
      if (!item) continue;

      coe::MultistreamTarget t;
      t.id = SafeStr(obs_data_get_string(item, "id"));
      t.platform = SafeStr(obs_data_get_string(item, "platform"));
      t.name = SafeStr(obs_data_get_string(item, "name"));
      t.rtmpUrl = SafeStr(obs_data_get_string(item, "rtmpUrl"));
      t.streamKey = SafeStr(obs_data_get_string(item, "streamKey"));
      t.enabled = obs_data_get_bool(item, "enabled");
      t.syncWithMainStream = obs_data_get_bool(item, "syncWithMainStream");
      t.useCustomVideo = obs_data_get_bool(item, "useCustomVideo");
      t.width = static_cast<int>(obs_data_get_int(item, "width"));
      t.height = static_cast<int>(obs_data_get_int(item, "height"));
      t.fps = static_cast<int>(obs_data_get_int(item, "fps"));
      t.bitrateKbps = static_cast<int>(obs_data_get_int(item, "bitrateKbps"));
      t.encoder = SafeStr(obs_data_get_string(item, "encoder"));
      t.audioTrack = static_cast<int>(obs_data_get_int(item, "audioTrack"));
      t.orientation = SafeStr(obs_data_get_string(item, "orientation"));

      if (!t.id.empty() && coe::MultistreamManager::IsValidRtmpUrl(t.rtmpUrl)) {
        parsed.push_back(std::move(t));
      }
      obs_data_release(item);
    }
    obs_data_array_release(arr);
  }

  const size_t synced = coe::MultistreamManager::Instance().SyncTargets(parsed);
  obs_data_set_bool(response_data, "ok", true);
  obs_data_set_int(response_data, "syncedCount", static_cast<long long>(synced));
}

void handle_start_target(obs_data_t *request_data, obs_data_t *response_data, void *) {
  if (!request_data || !response_data) return;
  const std::string targetId = SafeStr(obs_data_get_string(request_data, "targetId"));
  const bool ok = !targetId.empty() && coe::MultistreamManager::Instance().StartTarget(targetId);
  obs_data_set_bool(response_data, "ok", ok);
}

void handle_stop_target(obs_data_t *request_data, obs_data_t *response_data, void *) {
  if (!request_data || !response_data) return;
  const std::string targetId = SafeStr(obs_data_get_string(request_data, "targetId"));
  const bool ok = !targetId.empty() && coe::MultistreamManager::Instance().StopTarget(targetId);
  obs_data_set_bool(response_data, "ok", ok);
}

void handle_get_status(obs_data_t *, obs_data_t *response_data, void *) {
  if (!response_data) return;
  const auto statuses = coe::MultistreamManager::Instance().GetStatuses();
  obs_data_array_t *arr = obs_data_array_create();
  if (!arr) return;

  for (const auto &st : statuses) {
    obs_data_t *item = obs_data_create();
    if (!item) continue;
    obs_data_set_string(item, "id", st.id.c_str());
    obs_data_set_string(item, "name", st.name.c_str());
    obs_data_set_bool(item, "active", st.active);
    obs_data_set_bool(item, "reconnecting", st.reconnecting);
    obs_data_set_int(item, "bitrateKbps", st.bitrateKbps);
    obs_data_set_int(item, "droppedFrames", st.droppedFrames);
    obs_data_array_push_back(arr, item);
    obs_data_release(item);
  }
  obs_data_set_string(response_data, "version", kPluginVersion);
  obs_data_set_array(response_data, "targets", arr);
  obs_data_array_release(arr);
}

} // namespace

bool obs_module_load(void) {
  coe::MultistreamManager::Instance().Initialize();
  obs_frontend_add_event_callback(on_frontend_event, nullptr);
  blog(LOG_INFO, "[coe-multistream] Plugin COE Streamers Studio & Multistream v%s carregado.",
       kPluginVersion);
  return true;
}

void obs_module_post_load(void) {
  // 1. Dock principal (5 abas: Live, Chat/Multichat, Stats, Áudio, Cenas)
  auto *dock = new coe::MultistreamDock(QString::fromLatin1(kPluginVersion), nullptr);
  g_dock = dock;
  if (obs_frontend_add_dock_by_id(kDockId, "COE Multistream", dock)) {
    coe::MultistreamManager::Instance().SetOnChangedCallback([]() {
      if (g_dock) {
        QMetaObject::invokeMethod(g_dock, "RefreshFromManager", Qt::QueuedConnection);
      }
    });
    blog(LOG_INFO, "[coe-multistream] Dock principal 'COE Multistream' registrado no OBS.");
  } else {
    delete dock;
    g_dock = nullptr;
  }

  // 2. Dock destacável independente "COE Audio" (estilo mtzAudio embutido no OBS)
  auto *audioDock = new coe::CoeAudioPanel(nullptr);
  g_audioDock = audioDock;
  if (obs_frontend_add_dock_by_id(kAudioDockId, "COE Audio", audioDock)) {
    blog(LOG_INFO, "[coe-multistream] Dock destacável 'COE Audio' registrado no OBS.");
  } else {
    delete audioDock;
    g_audioDock = nullptr;
  }

  // 3. Vendor obs-websocket
  g_vendor = obs_websocket_register_vendor("coe-multistream");
  if (!g_vendor) {
    blog(LOG_WARNING, "[coe-multistream] obs-websocket não encontrado; controle remoto desativado.");
    return;
  }

  obs_websocket_vendor_register_request(g_vendor, "SyncTargets", handle_sync_targets, nullptr);
  obs_websocket_vendor_register_request(g_vendor, "StartTarget", handle_start_target, nullptr);
  obs_websocket_vendor_register_request(g_vendor, "StopTarget", handle_stop_target, nullptr);
  obs_websocket_vendor_register_request(g_vendor, "GetTargetsStatus", handle_get_status, nullptr);
  blog(LOG_INFO, "[coe-multistream] Vendor obs-websocket 'coe-multistream' registrado.");
}

void obs_module_unload(void) {
  coe::MultistreamManager::Instance().SetOnChangedCallback(nullptr);
  obs_frontend_remove_event_callback(on_frontend_event, nullptr);
  if (g_dock) {
    obs_frontend_remove_dock(kDockId);
    g_dock = nullptr;
  }
  if (g_audioDock) {
    obs_frontend_remove_dock(kAudioDockId);
    g_audioDock = nullptr;
  }
  g_vendor = nullptr;
  coe::MultistreamManager::Instance().Shutdown();
}

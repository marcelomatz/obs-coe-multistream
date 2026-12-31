#include "multistream-manager.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <algorithm>
#include <unordered_set>

namespace coe {

namespace {

constexpr size_t kMaxTargets = 32;

inline std::string SafeStr(const char *ptr) {
  return ptr ? std::string(ptr) : std::string();
}

template <typename T, void (*ReleaseFn)(T *)>
class ObsHandle {
public:
  ObsHandle() = default;
  explicit ObsHandle(T *ptr) noexcept : ptr_(ptr) {}
  ~ObsHandle() { reset(); }

  ObsHandle(const ObsHandle &) = delete;
  ObsHandle &operator=(const ObsHandle &) = delete;

  ObsHandle(ObsHandle &&other) noexcept : ptr_(other.ptr_) { other.ptr_ = nullptr; }
  ObsHandle &operator=(ObsHandle &&other) noexcept {
    if (this != &other) {
      reset();
      ptr_ = other.ptr_;
      other.ptr_ = nullptr;
    }
    return *this;
  }

  T *get() const noexcept { return ptr_; }
  explicit operator bool() const noexcept { return ptr_ != nullptr; }

  T *release() noexcept {
    T *tmp = ptr_;
    ptr_ = nullptr;
    return tmp;
  }

  void reset(T *next = nullptr) noexcept {
    if (ptr_) {
      ReleaseFn(ptr_);
    }
    ptr_ = next;
  }

private:
  T *ptr_ = nullptr;
};

using ObsDataPtr = ObsHandle<obs_data_t, obs_data_release>;
using ObsDataArrayPtr = ObsHandle<obs_data_array_t, obs_data_array_release>;
using ObsServicePtr = ObsHandle<obs_service_t, obs_service_release>;
using ObsOutputPtr = ObsHandle<obs_output_t, obs_output_release>;
using ObsEncoderPtr = ObsHandle<obs_encoder_t, obs_encoder_release>;

struct BfreeDeleter {
  char *ptr = nullptr;
  explicit BfreeDeleter(char *p) noexcept : ptr(p) {}
  ~BfreeDeleter() {
    if (ptr) bfree(ptr);
  }
  BfreeDeleter(const BfreeDeleter &) = delete;
  BfreeDeleter &operator=(const BfreeDeleter &) = delete;
};

} // namespace

MultistreamManager &MultistreamManager::Instance() {
  static MultistreamManager inst;
  return inst;
}

void MultistreamManager::Initialize() {
  shuttingDown_.store(false, std::memory_order_release);
  LoadFromDisk();
}

void MultistreamManager::Shutdown() {
  shuttingDown_.store(true, std::memory_order_release);
  SetOnChangedCallback(nullptr);
  StopAllTargets();
  std::lock_guard<std::mutex> lock(mutex_);
  targets_.clear();
}

void MultistreamManager::SetOnChangedCallback(std::function<void()> cb) {
  std::lock_guard<std::mutex> lock(callbackMutex_);
  onChanged_ = std::move(cb);
}

void MultistreamManager::NotifyChanged() {
  if (shuttingDown_.load(std::memory_order_acquire)) return;
  std::function<void()> cbCopy;
  {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    cbCopy = onChanged_;
  }
  if (cbCopy) {
    cbCopy();
  }
}

bool MultistreamManager::IsValidRtmpUrl(const std::string &url) {
  return url.rfind("rtmp://", 0) == 0 || url.rfind("rtmps://", 0) == 0;
}

MultistreamTarget MultistreamManager::SanitizeTarget(MultistreamTarget t) {
  t.width = std::clamp(t.width > 0 ? t.width : 1920, 320, 3840) & ~1;
  t.height = std::clamp(t.height > 0 ? t.height : 1080, 240, 3840) & ~1;
  t.fps = std::clamp(t.fps > 0 ? t.fps : 60, 15, 120);
  t.bitrateKbps = std::clamp(t.bitrateKbps > 0 ? t.bitrateKbps : 6000, 300, 50000);
  t.audioTrack = std::clamp(t.audioTrack > 0 ? t.audioTrack : 1, 1, 6);
  if (t.encoder.empty()) t.encoder = "inherit";
  t.orientation = (t.height > t.width) ? "vertical" : "landscape";
  if (t.name.empty()) t.name = t.platform.empty() ? "Destino RTMP" : t.platform;
  return t;
}

std::string MultistreamManager::ResolveObsVideoEncoderId(const std::string &encoderKey) {
  if (encoderKey == "nvenc_h264") return "jim_nvenc";
  if (encoderKey == "nvenc_hevc") return "jim_hevc_nvenc";
  if (encoderKey == "amf_h264") return "h264_texture_amf";
  if (encoderKey == "qsv_h264") return "obs_qsv11";
  if (encoderKey == "x264") return "obs_x264";
  return "";
}

void MultistreamManager::ReleaseOutputObjects(ActiveOutput &ao) noexcept {
  if (ao.output) {
    if (obs_output_active(ao.output)) {
      obs_output_stop(ao.output);
    }
    obs_output_release(ao.output);
    ao.output = nullptr;
  }
  if (ao.videoEncoder) {
    obs_encoder_release(ao.videoEncoder);
    ao.videoEncoder = nullptr;
  }
  if (ao.audioEncoder) {
    obs_encoder_release(ao.audioEncoder);
    ao.audioEncoder = nullptr;
  }
  if (ao.service) {
    obs_service_release(ao.service);
    ao.service = nullptr;
  }
}

void MultistreamManager::LoadFromDisk() {
  BfreeDeleter path(obs_module_config_path("targets.json"));
  if (!path.ptr) return;

  ObsDataPtr root(obs_data_create_from_json_file(path.ptr));
  if (!root) return;

  ObsDataArrayPtr arr(obs_data_get_array(root.get(), "targets"));
  std::vector<MultistreamTarget> loaded;
  std::unordered_set<std::string> seenIds;

  if (arr) {
    const size_t count = std::min(obs_data_array_count(arr.get()), kMaxTargets);
    loaded.reserve(count);
    for (size_t i = 0; i < count; ++i) {
      ObsDataPtr item(obs_data_array_item(arr.get(), i));
      if (!item) continue;

      MultistreamTarget t;
      t.id = SafeStr(obs_data_get_string(item.get(), "id"));
      t.platform = SafeStr(obs_data_get_string(item.get(), "platform"));
      t.name = SafeStr(obs_data_get_string(item.get(), "name"));
      t.rtmpUrl = SafeStr(obs_data_get_string(item.get(), "rtmpUrl"));
      t.streamKey = SafeStr(obs_data_get_string(item.get(), "streamKey"));
      t.enabled = obs_data_get_bool(item.get(), "enabled");
      t.syncWithMainStream = obs_data_get_bool(item.get(), "syncWithMainStream");
      t.useCustomVideo = obs_data_get_bool(item.get(), "useCustomVideo");
      t.width = static_cast<int>(obs_data_get_int(item.get(), "width"));
      t.height = static_cast<int>(obs_data_get_int(item.get(), "height"));
      t.fps = static_cast<int>(obs_data_get_int(item.get(), "fps"));
      t.bitrateKbps = static_cast<int>(obs_data_get_int(item.get(), "bitrateKbps"));
      t.encoder = SafeStr(obs_data_get_string(item.get(), "encoder"));
      t.audioTrack = static_cast<int>(obs_data_get_int(item.get(), "audioTrack"));
      t.orientation = SafeStr(obs_data_get_string(item.get(), "orientation"));

      if (!t.id.empty() && IsValidRtmpUrl(t.rtmpUrl) && seenIds.insert(t.id).second) {
        loaded.push_back(SanitizeTarget(std::move(t)));
      }
    }
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    targets_ = std::move(loaded);
  }
  blog(LOG_INFO, "[coe-multistream] %zu destino(s) carregado(s) do disco.", targets_.size());
}

void MultistreamManager::SaveToDisk() {
  BfreeDeleter dir(obs_module_config_path(""));
  if (dir.ptr) {
    os_mkdirs(dir.ptr);
  }
  BfreeDeleter path(obs_module_config_path("targets.json"));
  if (!path.ptr) return;

  std::vector<MultistreamTarget> snapshot = GetTargetsSnapshot();

  ObsDataPtr root(obs_data_create());
  ObsDataArrayPtr arr(obs_data_array_create());
  if (!root || !arr) return;

  for (const auto &t : snapshot) {
    ObsDataPtr item(obs_data_create());
    if (!item) continue;
    obs_data_set_string(item.get(), "id", t.id.c_str());
    obs_data_set_string(item.get(), "platform", t.platform.c_str());
    obs_data_set_string(item.get(), "name", t.name.c_str());
    obs_data_set_string(item.get(), "rtmpUrl", t.rtmpUrl.c_str());
    obs_data_set_string(item.get(), "streamKey", t.streamKey.c_str());
    obs_data_set_bool(item.get(), "enabled", t.enabled);
    obs_data_set_bool(item.get(), "syncWithMainStream", t.syncWithMainStream);
    obs_data_set_bool(item.get(), "useCustomVideo", t.useCustomVideo);
    obs_data_set_int(item.get(), "width", t.width);
    obs_data_set_int(item.get(), "height", t.height);
    obs_data_set_int(item.get(), "fps", t.fps);
    obs_data_set_int(item.get(), "bitrateKbps", t.bitrateKbps);
    obs_data_set_string(item.get(), "encoder", t.encoder.c_str());
    obs_data_set_int(item.get(), "audioTrack", t.audioTrack);
    obs_data_set_string(item.get(), "orientation", t.orientation.c_str());
    obs_data_array_push_back(arr.get(), item.get());
  }

  obs_data_set_array(root.get(), "targets", arr.get());
  obs_data_save_json_safe(root.get(), path.ptr, "tmp", "bak");
}

std::vector<MultistreamTarget> MultistreamManager::GetTargetsSnapshot() {
  std::lock_guard<std::mutex> lock(mutex_);
  return targets_;
}

size_t MultistreamManager::SyncTargets(const std::vector<MultistreamTarget> &targets) {
  if (shuttingDown_.load(std::memory_order_acquire)) return 0;

  std::vector<MultistreamTarget> cleaned;
  std::unordered_set<std::string> seenIds;
  std::unordered_set<std::string> enabledIds;
  cleaned.reserve(std::min(targets.size(), kMaxTargets));

  for (const auto &raw : targets) {
    if (cleaned.size() >= kMaxTargets) break;
    if (raw.id.empty() || !IsValidRtmpUrl(raw.rtmpUrl)) continue;
    if (!seenIds.insert(raw.id).second) continue;
    MultistreamTarget sanitized = SanitizeTarget(raw);
    if (sanitized.enabled) {
      enabledIds.insert(sanitized.id);
    }
    cleaned.push_back(std::move(sanitized));
  }

  // Identifica saídas ativas cujo destino foi removido ou desativado para encerrá-las sem órfãos
  std::vector<std::string> orphanedOutputs;
  const size_t count = cleaned.size();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &ao : activeOutputs_) {
      if (enabledIds.find(ao.targetId) == enabledIds.end()) {
        orphanedOutputs.push_back(ao.targetId);
      }
    }
    targets_ = std::move(cleaned);
  }

  for (const auto &orphanId : orphanedOutputs) {
    StopTarget(orphanId);
  }

  SaveToDisk();
  NotifyChanged();
  blog(LOG_INFO, "[coe-multistream] %zu destino(s) sincronizado(s) via COE Streamers.", count);
  return count;
}

bool MultistreamManager::UpsertTarget(MultistreamTarget target) {
  if (shuttingDown_.load(std::memory_order_acquire)) return false;
  if (target.id.empty() || !IsValidRtmpUrl(target.rtmpUrl)) return false;

  target = SanitizeTarget(std::move(target));
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(targets_.begin(), targets_.end(),
                           [&](const MultistreamTarget &t) { return t.id == target.id; });
    if (it != targets_.end()) {
      *it = std::move(target);
    } else {
      if (targets_.size() >= kMaxTargets) return false;
      targets_.push_back(std::move(target));
    }
  }

  SaveToDisk();
  NotifyChanged();
  return true;
}

bool MultistreamManager::RemoveTarget(const std::string &targetId) {
  if (targetId.empty()) return false;

  StopTarget(targetId);
  bool removed = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::remove_if(targets_.begin(), targets_.end(),
                             [&](const MultistreamTarget &t) { return t.id == targetId; });
    if (it != targets_.end()) {
      targets_.erase(it, targets_.end());
      removed = true;
    }
  }

  if (removed) {
    SaveToDisk();
    NotifyChanged();
  }
  return removed;
}

bool MultistreamManager::SetTargetEnabled(const std::string &targetId, bool enabled) {
  if (targetId.empty()) return false;

  bool found = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto &t : targets_) {
      if (t.id == targetId) {
        t.enabled = enabled;
        found = true;
        break;
      }
    }
  }
  if (found) {
    if (!enabled) StopTarget(targetId);
    SaveToDisk();
    NotifyChanged();
  }
  return found;
}

bool MultistreamManager::StartTarget(const std::string &targetId) {
  if (shuttingDown_.load(std::memory_order_acquire) || targetId.empty()) {
    return false;
  }

  MultistreamTarget target;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &ao : activeOutputs_) {
      if (ao.targetId == targetId && ao.output && obs_output_active(ao.output)) {
        return true;
      }
    }
    auto it = std::find_if(targets_.begin(), targets_.end(),
                           [&](const MultistreamTarget &t) { return t.id == targetId; });
    if (it == targets_.end() || !it->enabled || !IsValidRtmpUrl(it->rtmpUrl)) {
      return false;
    }
    target = *it;
  }

  ObsDataPtr svcSettings(obs_data_create());
  if (!svcSettings) return false;
  obs_data_set_string(svcSettings.get(), "server", target.rtmpUrl.c_str());
  obs_data_set_string(svcSettings.get(), "key", target.streamKey.c_str());

  ObsServicePtr service(obs_service_create(
      "rtmp_custom", ("coe_svc_" + target.id).c_str(), svcSettings.get(), nullptr));
  if (!service) {
    blog(LOG_ERROR, "[coe-multistream] Falha ao criar obs_service para %s", target.name.c_str());
    return false;
  }

  ObsOutputPtr output(
      obs_output_create("rtmp_output", ("coe_out_" + target.id).c_str(), nullptr, nullptr));
  if (!output) {
    blog(LOG_ERROR, "[coe-multistream] Falha ao criar rtmp_output para %s", target.name.c_str());
    return false;
  }
  obs_output_set_service(output.get(), service.get());

  ObsOutputPtr mainStream(obs_frontend_get_streaming_output());
  ObsEncoderPtr videoEncoder;
  ObsEncoderPtr audioEncoder;

  const std::string customEncId = ResolveObsVideoEncoderId(target.encoder);
  if (!target.useCustomVideo && customEncId.empty() && mainStream) {
    obs_encoder_t *borrowedVideo = obs_output_get_video_encoder(mainStream.get());
    if (borrowedVideo) {
      videoEncoder.reset(obs_encoder_get_ref(borrowedVideo));
    }
  }

  if (!videoEncoder) {
    const std::string encId = customEncId.empty() ? "obs_x264" : customEncId;
    ObsDataPtr vSettings(obs_data_create());
    if (!vSettings) return false;
    obs_data_set_int(vSettings.get(), "bitrate", target.bitrateKbps);
    obs_data_set_int(vSettings.get(), "keyint_sec", 2);
    obs_data_set_string(vSettings.get(), "rate_control", "CBR");

    videoEncoder.reset(obs_video_encoder_create(
        encId.c_str(), ("coe_venc_" + target.id).c_str(), vSettings.get(), nullptr));
    if (!videoEncoder && encId != "obs_x264") {
      blog(LOG_WARNING,
           "[coe-multistream] Encoder %s indisponível para %s; usando fallback obs_x264.",
           encId.c_str(), target.name.c_str());
      videoEncoder.reset(obs_video_encoder_create(
          "obs_x264", ("coe_venc_" + target.id).c_str(), vSettings.get(), nullptr));
    }
    if (!videoEncoder) {
      blog(LOG_ERROR, "[coe-multistream] Falha ao criar encoder de vídeo para %s",
           target.name.c_str());
      return false;
    }

    video_t *obsVideo = obs_get_video();
    if (!obsVideo) {
      blog(LOG_ERROR, "[coe-multistream] Contexto de vídeo do OBS indisponível.");
      return false;
    }
    obs_encoder_set_video(videoEncoder.get(), obsVideo);
    obs_encoder_set_scaled_size(videoEncoder.get(), static_cast<uint32_t>(target.width),
                                static_cast<uint32_t>(target.height));
  }

  const size_t mixerIdx = static_cast<size_t>(std::clamp(target.audioTrack - 1, 0, 5));
  if (!target.useCustomVideo && target.audioTrack == 1 && mainStream) {
    obs_encoder_t *borrowedAudio = obs_output_get_audio_encoder(mainStream.get(), 0);
    if (borrowedAudio) {
      audioEncoder.reset(obs_encoder_get_ref(borrowedAudio));
    }
  }

  if (!audioEncoder) {
    ObsDataPtr aSettings(obs_data_create());
    if (!aSettings) return false;
    obs_data_set_int(aSettings.get(), "bitrate", 160);

    audioEncoder.reset(obs_audio_encoder_create(
        "ffmpeg_aac", ("coe_aenc_" + target.id).c_str(), aSettings.get(), mixerIdx, nullptr));
    if (!audioEncoder) {
      blog(LOG_ERROR, "[coe-multistream] Falha ao criar encoder de áudio para %s",
           target.name.c_str());
      return false;
    }
    audio_t *obsAudio = obs_get_audio();
    if (!obsAudio) {
      blog(LOG_ERROR, "[coe-multistream] Contexto de áudio do OBS indisponível.");
      return false;
    }
    obs_encoder_set_audio(audioEncoder.get(), obsAudio);
  }

  obs_output_set_video_encoder(output.get(), videoEncoder.get());
  obs_output_set_audio_encoder(output.get(), audioEncoder.get(), 0);

  if (!obs_output_start(output.get())) {
    blog(LOG_ERROR, "[coe-multistream] Falha ao iniciar saída RTMP para %s", target.name.c_str());
    return false;
  }

  ActiveOutput ao;
  ao.targetId = target.id;
  ao.output = output.release();
  ao.service = service.release();
  ao.videoEncoder = videoEncoder.release();
  ao.audioEncoder = audioEncoder.release();
  ao.lastCheckNs = os_gettime_ns();

  bool discardDuplicate = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool alreadyExists = std::any_of(
        activeOutputs_.begin(), activeOutputs_.end(),
        [&](const ActiveOutput &x) { return x.targetId == target.id; });
    if (shuttingDown_.load(std::memory_order_acquire) || alreadyExists) {
      discardDuplicate = true;
    } else {
      activeOutputs_.push_back(ao);
    }
  }

  if (discardDuplicate) {
    ReleaseOutputObjects(ao);
    return !shuttingDown_.load(std::memory_order_acquire);
  }

  NotifyChanged();
  blog(LOG_INFO, "[coe-multistream] Transmissão iniciada para %s (%dx%d @ %d kbps, Faixa %d)",
       target.name.c_str(), target.width, target.height, target.bitrateKbps, target.audioTrack);
  return true;
}

bool MultistreamManager::StopTarget(const std::string &targetId) {
  if (targetId.empty()) return false;

  ActiveOutput detached;
  bool found = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(activeOutputs_.begin(), activeOutputs_.end(),
                           [&](const ActiveOutput &ao) { return ao.targetId == targetId; });
    if (it != activeOutputs_.end()) {
      detached = *it;
      activeOutputs_.erase(it);
      found = true;
    }
  }

  if (!found) return false;

  ReleaseOutputObjects(detached);
  NotifyChanged();
  blog(LOG_INFO, "[coe-multistream] Transmissão encerrada para destino %s", targetId.c_str());
  return true;
}

void MultistreamManager::StartAllEnabledTargets() {
  if (shuttingDown_.load(std::memory_order_acquire)) return;
  std::vector<std::string> ids;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &t : targets_) {
      if (t.enabled) ids.push_back(t.id);
    }
  }
  for (const auto &id : ids) {
    StartTarget(id);
  }
}

void MultistreamManager::StopAllTargets() {
  std::vector<ActiveOutput> detached;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    detached.swap(activeOutputs_);
  }
  for (auto &ao : detached) {
    ReleaseOutputObjects(ao);
  }
  NotifyChanged();
}

void MultistreamManager::OnMainStreamStarted() {
  if (shuttingDown_.load(std::memory_order_acquire)) return;

  std::vector<std::string> toStart;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &t : targets_) {
      if (t.enabled && t.syncWithMainStream) {
        toStart.push_back(t.id);
      }
    }
  }
  for (const auto &id : toStart) {
    StartTarget(id);
  }
}

void MultistreamManager::OnMainStreamStopping() {
  std::vector<std::string> toStop;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto &t : targets_) {
      if (t.syncWithMainStream) {
        toStop.push_back(t.id);
      }
    }
  }
  for (const auto &id : toStop) {
    StopTarget(id);
  }
}

std::vector<TargetRuntimeStatus> MultistreamManager::GetStatuses() {
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<TargetRuntimeStatus> result;
  result.reserve(targets_.size());
  const uint64_t nowNs = os_gettime_ns();

  for (const auto &t : targets_) {
    TargetRuntimeStatus st;
    st.id = t.id;
    st.name = t.name;

    auto it = std::find_if(activeOutputs_.begin(), activeOutputs_.end(),
                           [&](const ActiveOutput &ao) { return ao.targetId == t.id; });
    if (it != activeOutputs_.end() && it->output) {
      st.active = obs_output_active(it->output);
      st.reconnecting = obs_output_reconnecting(it->output);
      st.droppedFrames = obs_output_get_frames_dropped(it->output);

      const uint64_t bytes = obs_output_get_total_bytes(it->output);
      if (nowNs > it->lastCheckNs && bytes >= it->lastBytesSent) {
        const double secs = static_cast<double>(nowNs - it->lastCheckNs) / 1e9;
        if (secs > 0.2) {
          st.bitrateKbps =
              static_cast<int>((static_cast<double>(bytes - it->lastBytesSent) * 8.0) /
                               (secs * 1000.0));
          it->lastBytesSent = bytes;
          it->lastCheckNs = nowNs;
        }
      }
    }
    result.push_back(std::move(st));
  }
  return result;
}

bool MultistreamManager::HasActiveOutputs() {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto &ao : activeOutputs_) {
    if (ao.output && obs_output_active(ao.output)) {
      return true;
    }
  }
  return false;
}

} // namespace coe

#pragma once

#include <obs.h>
#include <obs-frontend-api.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace coe {

struct MultistreamTarget {
  std::string id;
  std::string platform;
  std::string name;
  std::string rtmpUrl;
  std::string streamKey;
  bool enabled = true;
  bool syncWithMainStream = true;
  bool useCustomVideo = false;
  int width = 1920;
  int height = 1080;
  int fps = 60;
  int bitrateKbps = 6000;
  std::string encoder = "inherit"; // inherit | nvenc_h264 | nvenc_hevc | amf_h264 | qsv_h264 | x264
  int audioTrack = 1;              // 1..6 (ex.: 2 = VOD sem música)
  std::string orientation = "landscape";
};

struct TargetRuntimeStatus {
  std::string id;
  std::string name;
  bool active = false;
  bool reconnecting = false;
  int bitrateKbps = 0;
  int droppedFrames = 0;
};

/**
 * Gerenciador thread-safe de múltiplas saídas RTMP no OBS Studio.
 *
 * Regras de segurança C++ aplicadas:
 * - Zero pointers nus sem dono: todas as referências libobs usam RAII (ObsHandle)
 *   e referências explícitas (obs_encoder_get_ref) quando compartilhando encoders.
 * - Zero deadlocks: mutex_ nunca é mantido durante chamadas bloqueantes do libobs
 *   (obs_output_start / obs_output_stop / obs_output_release).
 * - Shutdown determinístico em obs_module_unload() antes da destruição do libobs
 *   (evita crash-on-exit do OBS em destrutores estáticos).
 */
class MultistreamManager {
public:
  static MultistreamManager &Instance();

  MultistreamManager(const MultistreamManager &) = delete;
  MultistreamManager &operator=(const MultistreamManager &) = delete;

  void Initialize();
  void Shutdown();

  void LoadFromDisk();
  void SaveToDisk();

  size_t SyncTargets(const std::vector<MultistreamTarget> &targets);
  bool StartTarget(const std::string &targetId);
  bool StopTarget(const std::string &targetId);
  void StopAllTargets();

  void OnMainStreamStarted();
  void OnMainStreamStopping();

  std::vector<TargetRuntimeStatus> GetStatuses();

  static MultistreamTarget SanitizeTarget(MultistreamTarget raw);
  static bool IsValidRtmpUrl(const std::string &url);

private:
  MultistreamManager() = default;
  ~MultistreamManager() = default;

  struct ActiveOutput {
    std::string targetId;
    obs_output_t *output = nullptr;
    obs_service_t *service = nullptr;
    obs_encoder_t *videoEncoder = nullptr;
    obs_encoder_t *audioEncoder = nullptr;
    uint64_t lastBytesSent = 0;
    uint64_t lastCheckNs = 0;
  };

  static void ReleaseOutputObjects(ActiveOutput &ao) noexcept;
  static std::string ResolveObsVideoEncoderId(const std::string &encoderKey);

  std::atomic<bool> shuttingDown_{false};
  std::mutex mutex_;
  std::vector<MultistreamTarget> targets_;
  std::vector<ActiveOutput> activeOutputs_;
};

} // namespace coe

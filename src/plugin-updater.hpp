#pragma once

#include <QObject>
#include <QString>
#include <QUrl>

#include <atomic>
#include <thread>

namespace coe {

struct SemVer {
  int major = 0;
  int minor = 0;
  int patch = 0;
  bool valid = false;
};

/**
 * Auto-updater assíncrono usando WinHTTP nativo do Windows (TLS 1.2/1.3 via SChannel),
 * eliminando qualquer dependência de OpenSSL ou plugins TLS do Qt6 no OBS Studio.
 *
 * Garantias de segurança C++:
 * - Allowlist estrita de domínios HTTPS (github.com/marcelomatz/obs-coe-multistream + CDN GitHub).
 * - RAII em todos os handles WinHTTP (zero leaks).
 * - Nunca bloqueia a thread UI do OBS; resultados entregues via Qt::QueuedConnection + QPointer.
 */
class PluginUpdater : public QObject {
  Q_OBJECT

public:
  explicit PluginUpdater(const QString &currentVersion, QObject *parent = nullptr);
  ~PluginUpdater() override;

  QString CurrentVersion() const { return currentVersion_; }

  static SemVer ParseSemVer(const QString &raw);
  static bool IsNewerVersion(const QString &candidate, const QString &current);
  static bool IsAllowedReleaseUrl(const QUrl &url);

public slots:
  void CheckForUpdates(bool userInitiated = false);
  void DownloadAndInstall(const QString &downloadUrl, const QString &targetVersion);

signals:
  void UpdateAvailable(const QString &latestVersion, const QString &downloadUrl,
                       const QString &releasePageUrl);
  void UpToDate(const QString &currentVersion, bool userInitiated);
  void UpdateError(const QString &message, bool userInitiated);
  void DownloadStarted(const QString &targetVersion);
  void DownloadProgress(int percent);
  void InstallerLaunched(const QString &targetVersion);

private:
  void JoinWorker(std::thread &t);

  QString currentVersion_;
  std::atomic<bool> cancelled_{false};
  std::atomic<bool> checking_{false};
  std::atomic<bool> downloading_{false};
  std::thread checkThread_;
  std::thread downloadThread_;
};

} // namespace coe

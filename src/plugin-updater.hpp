#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>

class QFile;
class QNetworkReply;

namespace coe {

struct SemVer {
  int major = 0;
  int minor = 0;
  int patch = 0;
  bool valid = false;
};

/**
 * Auto-updater assíncrono via Qt6::Network para GitHub Releases.
 *
 * Garantias de segurança C++:
 * - Allowlist estrita de domínios HTTPS (somente github.com/marcelomatz/obs-coe-multistream
 *   e CDN oficial de assets do GitHub).
 * - Nunca bloqueia a thread UI do OBS e nunca interrompe live ativa.
 * - QPointer + deleteLater() garantem zero leaks/crashes caso o OBS feche no meio do download.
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
  void CleanupDownload();

  QString currentVersion_;
  QNetworkAccessManager *nam_ = nullptr;
  QPointer<QNetworkReply> checkReply_;
  QPointer<QNetworkReply> downloadReply_;
  QFile *downloadFile_ = nullptr;
  QString downloadPath_;
  QString pendingVersion_;
};

} // namespace coe

#include "plugin-updater.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace coe {

namespace {

constexpr const char *kLatestReleaseApi =
    "https://api.github.com/repos/marcelomatz/obs-coe-multistream/releases/latest";
constexpr const char *kExpectedRepoPrefix = "/marcelomatz/obs-coe-multistream/";
constexpr qint64 kMinInstallerBytes = 100 * 1024; // 100 KB mínimo de sanidade

} // namespace

PluginUpdater::PluginUpdater(const QString &currentVersion, QObject *parent)
    : QObject(parent),
      currentVersion_(currentVersion),
      nam_(new QNetworkAccessManager(this)) {}

PluginUpdater::~PluginUpdater() {
  if (checkReply_) {
    checkReply_->abort();
    checkReply_->deleteLater();
  }
  CleanupDownload();
}

SemVer PluginUpdater::ParseSemVer(const QString &raw) {
  SemVer sv;
  QString cleaned = raw.trimmed();
  if (cleaned.startsWith('v') || cleaned.startsWith('V')) {
    cleaned.remove(0, 1);
  }
  static const QRegularExpression re(QStringLiteral("^(\\d+)\\.(\\d+)(?:\\.(\\d+))?"));
  const auto match = re.match(cleaned);
  if (!match.hasMatch()) return sv;

  sv.major = match.captured(1).toInt();
  sv.minor = match.captured(2).toInt();
  sv.patch = match.captured(3).isEmpty() ? 0 : match.captured(3).toInt();
  sv.valid = true;
  return sv;
}

bool PluginUpdater::IsNewerVersion(const QString &candidate, const QString &current) {
  const SemVer c = ParseSemVer(candidate);
  const SemVer cur = ParseSemVer(current);
  if (!c.valid || !cur.valid) return false;
  if (c.major != cur.major) return c.major > cur.major;
  if (c.minor != cur.minor) return c.minor > cur.minor;
  return c.patch > cur.patch;
}

bool PluginUpdater::IsAllowedReleaseUrl(const QUrl &url) {
  if (!url.isValid() || url.scheme() != QStringLiteral("https")) {
    return false;
  }
  const QString host = url.host().toLower();
  if (host == QStringLiteral("github.com")) {
    return url.path().startsWith(QString::fromLatin1(kExpectedRepoPrefix));
  }
  return host == QStringLiteral("objects.githubusercontent.com") ||
         host == QStringLiteral("release-assets.githubusercontent.com") ||
         host == QStringLiteral("github-releases.githubusercontent.com");
}

void PluginUpdater::CheckForUpdates(bool userInitiated) {
  if (checkReply_) return; // Já há uma verificação em andamento

  QNetworkRequest req{QUrl(QString::fromLatin1(kLatestReleaseApi))};
  req.setHeader(QNetworkRequest::UserAgentHeader,
                QStringLiteral("obs-coe-multistream/%1").arg(currentVersion_));
  req.setRawHeader("Accept", "application/vnd.github+json");
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::NoLessSafeRedirectPolicy);
  req.setTransferTimeout(12000);

  QNetworkReply *reply = nam_->get(req);
  checkReply_ = reply;

  connect(reply, &QNetworkReply::finished, this, [this, reply, userInitiated]() {
    if (checkReply_ == reply) {
      checkReply_ = nullptr;
    }
    const auto err = reply->error();
    const QString errStr = reply->errorString();
    const QByteArray payload = reply->readAll();
    reply->deleteLater();

    if (err != QNetworkReply::NoError) {
      blog(LOG_WARNING, "[coe-multistream] Falha ao verificar atualização: %s",
           errStr.toUtf8().constData());
      emit UpdateError(QStringLiteral("Não foi possível verificar atualizações (%1).").arg(errStr),
                       userInitiated);
      return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject()) {
      emit UpdateError(QStringLiteral("Resposta inválida da API de releases."), userInitiated);
      return;
    }

    const QJsonObject root = doc.object();
    const QString tagName = root.value(QStringLiteral("tag_name")).toString().trimmed();
    const QString releaseUrl = root.value(QStringLiteral("html_url")).toString().trimmed();

    QString setupDownloadUrl;
    const QJsonArray assets = root.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue &val : assets) {
      const QJsonObject asset = val.toObject();
      const QString name = asset.value(QStringLiteral("name")).toString();
      if (name.startsWith(QStringLiteral("COE-Multistream-Setup"), Qt::CaseInsensitive) &&
          name.endsWith(QStringLiteral(".exe"), Qt::CaseInsensitive)) {
        setupDownloadUrl = asset.value(QStringLiteral("browser_download_url")).toString().trimmed();
        break;
      }
    }

    if (IsNewerVersion(tagName, currentVersion_) &&
        IsAllowedReleaseUrl(QUrl(setupDownloadUrl))) {
      QString cleanVer = tagName;
      if (cleanVer.startsWith('v') || cleanVer.startsWith('V')) cleanVer.remove(0, 1);
      blog(LOG_INFO, "[coe-multistream] Nova versão disponível: v%s (atual: v%s)",
           cleanVer.toUtf8().constData(), currentVersion_.toUtf8().constData());
      emit UpdateAvailable(cleanVer, setupDownloadUrl, releaseUrl);
    } else {
      emit UpToDate(currentVersion_, userInitiated);
    }
  });
}

void PluginUpdater::CleanupDownload() {
  if (downloadReply_) {
    downloadReply_->abort();
    downloadReply_->deleteLater();
    downloadReply_ = nullptr;
  }
  if (downloadFile_) {
    if (downloadFile_->isOpen()) downloadFile_->close();
    delete downloadFile_;
    downloadFile_ = nullptr;
  }
}

void PluginUpdater::DownloadAndInstall(const QString &downloadUrl, const QString &targetVersion) {
  if (downloadReply_) return;

  const QUrl url(downloadUrl);
  if (!IsAllowedReleaseUrl(url)) {
    emit UpdateError(QStringLiteral("URL de download rejeitada pela política de segurança."), true);
    return;
  }

  const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
  if (tempDir.isEmpty()) {
    emit UpdateError(QStringLiteral("Pasta temporária do Windows indisponível."), true);
    return;
  }

  QString safeVer = targetVersion;
  safeVer.remove(QRegularExpression(QStringLiteral("[^0-9A-Za-z._-]")));
  if (safeVer.isEmpty()) safeVer = QStringLiteral("latest");

  downloadPath_ = QDir(tempDir).filePath(
      QStringLiteral("COE-Multistream-Setup-v%1.exe").arg(safeVer));
  pendingVersion_ = safeVer;

  downloadFile_ = new QFile(downloadPath_, this);
  if (!downloadFile_->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    CleanupDownload();
    emit UpdateError(QStringLiteral("Não foi possível gravar o instalador em TEMP."), true);
    return;
  }

  QNetworkRequest req(url);
  req.setHeader(QNetworkRequest::UserAgentHeader,
                QStringLiteral("obs-coe-multistream/%1").arg(currentVersion_));
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::NoLessSafeRedirectPolicy);
  req.setTransferTimeout(60000);

  QNetworkReply *reply = nam_->get(req);
  downloadReply_ = reply;
  emit DownloadStarted(safeVer);

  connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
    if (downloadFile_ && downloadFile_->isOpen()) {
      downloadFile_->write(reply->readAll());
    }
  });

  connect(reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
    if (total > 0) {
      const int pct = static_cast<int>((received * 100) / total);
      emit DownloadProgress(std::clamp(pct, 0, 100));
    }
  });

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const auto err = reply->error();
    const QString errStr = reply->errorString();
    const QUrl finalUrl = reply->url();

    if (downloadFile_ && downloadFile_->isOpen()) {
      const QByteArray tail = reply->readAll();
      if (!tail.isEmpty()) downloadFile_->write(tail);
      downloadFile_->flush();
    }

    const qint64 fileSize = downloadFile_ ? downloadFile_->size() : 0;
    const QString savedPath = downloadPath_;
    const QString targetVer = pendingVersion_;

    if (downloadReply_ == reply) downloadReply_ = nullptr;
    reply->deleteLater();
    if (downloadFile_) {
      downloadFile_->close();
      delete downloadFile_;
      downloadFile_ = nullptr;
    }

    if (err != QNetworkReply::NoError) {
      QFile::remove(savedPath);
      emit UpdateError(QStringLiteral("Erro ao baixar atualização: %1").arg(errStr), true);
      return;
    }

    if (!IsAllowedReleaseUrl(finalUrl) || fileSize < kMinInstallerBytes) {
      QFile::remove(savedPath);
      emit UpdateError(QStringLiteral("Download inválido ou bloqueado por segurança."), true);
      return;
    }

    blog(LOG_INFO, "[coe-multistream] Instalador v%s baixado (%lld bytes). Executando atualização...",
         targetVer.toUtf8().constData(), static_cast<long long>(fileSize));

#ifdef _WIN32
    const std::wstring wPath = QDir::toNativeSeparators(savedPath).toStdWString();
    const std::wstring wArgs = L"/SILENT /CLOSEAPPLICATIONS /RESTARTAPPLICATIONS";
    const HINSTANCE res =
        ShellExecuteW(nullptr, L"runas", wPath.c_str(), wArgs.c_str(), nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
      emit UpdateError(
          QStringLiteral("Atualização cancelada ou sem permissão de administrador (UAC)."), true);
      return;
    }
    emit InstallerLaunched(targetVer);
#else
    emit UpdateError(QStringLiteral("Auto-update automático disponível apenas no Windows."), true);
#endif
  });
}

} // namespace coe

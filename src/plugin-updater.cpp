#include "plugin-updater.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <winhttp.h>
#endif

namespace coe {

namespace {

constexpr const char *kExpectedRepoPrefix = "/marcelomatz/obs-coe-multistream/";
constexpr qint64 kMinInstallerBytes = 100 * 1024;

#ifdef _WIN32
struct WinHttpHandle {
  HINTERNET h = nullptr;
  WinHttpHandle() = default;
  explicit WinHttpHandle(HINTERNET handle) noexcept : h(handle) {}
  ~WinHttpHandle() {
    if (h) WinHttpCloseHandle(h);
  }
  WinHttpHandle(const WinHttpHandle &) = delete;
  WinHttpHandle &operator=(const WinHttpHandle &) = delete;
  explicit operator bool() const noexcept { return h != nullptr; }
};

bool WinHttpGetToBuffer(const QUrl &url, const std::wstring &userAgent,
                        const std::wstring &extraHeaders, std::atomic<bool> &cancelled,
                        QByteArray &outData, QString &outError) {
  if (!url.isValid() || url.scheme() != QStringLiteral("https")) {
    outError = QStringLiteral("URL HTTPS inválida.");
    return false;
  }

  WinHttpHandle session(WinHttpOpen(userAgent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
  if (!session) {
    outError = QStringLiteral("Falha ao inicializar WinHTTP.");
    return false;
  }
  WinHttpSetTimeouts(session.h, 10000, 10000, 15000, 20000);

  const std::wstring host = url.host().toStdWString();
  const INTERNET_PORT port = static_cast<INTERNET_PORT>(url.port(443));
  WinHttpHandle connect(WinHttpConnect(session.h, host.c_str(), port, 0));
  if (!connect) {
    outError = QStringLiteral("Falha ao conectar ao GitHub.");
    return false;
  }

  QString pathAndQuery = url.path(QUrl::FullyEncoded);
  if (pathAndQuery.isEmpty()) pathAndQuery = QStringLiteral("/");
  if (url.hasQuery()) {
    pathAndQuery += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
  }
  const std::wstring wPath = pathAndQuery.toStdWString();

  WinHttpHandle request(WinHttpOpenRequest(connect.h, L"GET", wPath.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE));
  if (!request) {
    outError = QStringLiteral("Falha ao criar requisição HTTPS.");
    return false;
  }

  DWORD redirPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
  WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirPolicy, sizeof(redirPolicy));

  const LPCWSTR hdrPtr = extraHeaders.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : extraHeaders.c_str();
  const DWORD hdrLen = extraHeaders.empty() ? 0 : static_cast<DWORD>(extraHeaders.size());

  if (!WinHttpSendRequest(request.h, hdrPtr, hdrLen, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
      !WinHttpReceiveResponse(request.h, nullptr)) {
    outError = QStringLiteral("Sem resposta do servidor (erro WinHTTP %1).").arg(GetLastError());
    return false;
  }

  DWORD statusCode = 0;
  DWORD statusSize = sizeof(statusCode);
  WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                      WINHTTP_NO_HEADER_INDEX);
  if (statusCode < 200 || statusCode >= 300) {
    outError = QStringLiteral("GitHub retornou HTTP %1.").arg(statusCode);
    return false;
  }

  outData.clear();
  char buf[16384];
  while (!cancelled.load(std::memory_order_acquire)) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(request.h, &avail)) break;
    if (avail == 0) break;
    DWORD toRead = std::min<DWORD>(avail, sizeof(buf));
    DWORD readBytes = 0;
    if (!WinHttpReadData(request.h, buf, toRead, &readBytes) || readBytes == 0) break;
    outData.append(buf, static_cast<int>(readBytes));
  }
  return !cancelled.load(std::memory_order_acquire);
}

bool WinHttpDownloadToFile(const QUrl &url, const std::wstring &userAgent, const QString &destPath,
                           std::atomic<bool> &cancelled,
                           const std::function<void(int)> &onProgress, qint64 &outBytes,
                           QString &outError) {
  outBytes = 0;
  WinHttpHandle session(WinHttpOpen(userAgent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
  if (!session) {
    outError = QStringLiteral("Falha ao inicializar WinHTTP.");
    return false;
  }
  WinHttpSetTimeouts(session.h, 10000, 15000, 30000, 60000);

  const std::wstring host = url.host().toStdWString();
  const INTERNET_PORT port = static_cast<INTERNET_PORT>(url.port(443));
  WinHttpHandle connect(WinHttpConnect(session.h, host.c_str(), port, 0));
  if (!connect) {
    outError = QStringLiteral("Falha ao conectar para download.");
    return false;
  }

  QString pathAndQuery = url.path(QUrl::FullyEncoded);
  if (pathAndQuery.isEmpty()) pathAndQuery = QStringLiteral("/");
  if (url.hasQuery()) {
    pathAndQuery += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
  }
  const std::wstring wPath = pathAndQuery.toStdWString();

  WinHttpHandle request(WinHttpOpenRequest(connect.h, L"GET", wPath.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE));
  if (!request) {
    outError = QStringLiteral("Falha ao abrir requisição de download.");
    return false;
  }

  DWORD redirPolicy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
  WinHttpSetOption(request.h, WINHTTP_OPTION_REDIRECT_POLICY, &redirPolicy, sizeof(redirPolicy));

  if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0,
                          0, 0) ||
      !WinHttpReceiveResponse(request.h, nullptr)) {
    outError = QStringLiteral("Falha no download (erro WinHTTP %1).").arg(GetLastError());
    return false;
  }

  DWORD statusCode = 0;
  DWORD statusSize = sizeof(statusCode);
  WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                      WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                      WINHTTP_NO_HEADER_INDEX);
  if (statusCode < 200 || statusCode >= 300) {
    outError = QStringLiteral("Download retornou HTTP %1.").arg(statusCode);
    return false;
  }

  wchar_t lenBuf[64] = {};
  DWORD lenBufSize = sizeof(lenBuf);
  qint64 totalBytes = 0;
  if (WinHttpQueryHeaders(request.h, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX,
                          lenBuf, &lenBufSize, WINHTTP_NO_HEADER_INDEX)) {
    totalBytes = QString::fromWCharArray(lenBuf).toLongLong();
  }

  QFile file(destPath);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    outError = QStringLiteral("Não foi possível gravar o instalador em TEMP.");
    return false;
  }

  char buf[32768];
  int lastPct = -1;
  while (!cancelled.load(std::memory_order_acquire)) {
    DWORD avail = 0;
    if (!WinHttpQueryDataAvailable(request.h, &avail)) break;
    if (avail == 0) break;
    DWORD toRead = std::min<DWORD>(avail, sizeof(buf));
    DWORD readBytes = 0;
    if (!WinHttpReadData(request.h, buf, toRead, &readBytes) || readBytes == 0) break;
    file.write(buf, static_cast<qint64>(readBytes));
    outBytes += static_cast<qint64>(readBytes);
    if (totalBytes > 0) {
      const int pct = std::clamp(static_cast<int>((outBytes * 100) / totalBytes), 0, 100);
      if (pct != lastPct) {
        lastPct = pct;
        onProgress(pct);
      }
    }
  }

  file.flush();
  file.close();
  if (cancelled.load(std::memory_order_acquire)) {
    QFile::remove(destPath);
    return false;
  }
  return true;
}
#endif

} // namespace

PluginUpdater::PluginUpdater(const QString &currentVersion, QObject *parent)
    : QObject(parent), currentVersion_(currentVersion) {}

PluginUpdater::~PluginUpdater() {
  cancelled_.store(true, std::memory_order_release);
  JoinWorker(checkThread_);
  JoinWorker(downloadThread_);
}

void PluginUpdater::JoinWorker(std::thread &t) {
  if (t.joinable()) {
    t.join();
  }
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
  if (checking_.exchange(true)) return;
  JoinWorker(checkThread_);

  QPointer<PluginUpdater> self(this);
  const QString curVer = currentVersion_;

  checkThread_ = std::thread([this, self, curVer, userInitiated]() {
#ifdef _WIN32
    QByteArray payload;
    QString errMsg;
    const std::wstring ua =
        QStringLiteral("obs-coe-multistream/%1").arg(curVer).toStdWString();
    const std::wstring hdrs = L"Accept: application/vnd.github+json\r\n";

    const bool ok = WinHttpGetToBuffer(
        QUrl(QStringLiteral("https://api.github.com/repos/marcelomatz/obs-coe-multistream/releases/latest")),
        ua, hdrs, cancelled_, payload, errMsg);
    checking_.store(false);

    if (cancelled_.load(std::memory_order_acquire) || !self) return;

    if (!ok) {
      blog(LOG_WARNING, "[coe-multistream] Falha ao verificar atualização: %s",
           errMsg.toUtf8().constData());
      QMetaObject::invokeMethod(
          self,
          [self, errMsg, userInitiated]() {
            if (self) emit self->UpdateError(errMsg, userInitiated);
          },
          Qt::QueuedConnection);
      return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(payload);
    if (!doc.isObject()) {
      QMetaObject::invokeMethod(
          self,
          [self, userInitiated]() {
            if (self) emit self->UpdateError(QStringLiteral("Resposta inválida da API de releases."), userInitiated);
          },
          Qt::QueuedConnection);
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

    if (IsNewerVersion(tagName, curVer) && IsAllowedReleaseUrl(QUrl(setupDownloadUrl))) {
      QString cleanVer = tagName;
      if (cleanVer.startsWith('v') || cleanVer.startsWith('V')) cleanVer.remove(0, 1);
      QMetaObject::invokeMethod(
          self,
          [self, cleanVer, setupDownloadUrl, releaseUrl]() {
            if (self) emit self->UpdateAvailable(cleanVer, setupDownloadUrl, releaseUrl);
          },
          Qt::QueuedConnection);
    } else {
      QMetaObject::invokeMethod(
          self,
          [self, curVer, userInitiated]() {
            if (self) emit self->UpToDate(curVer, userInitiated);
          },
          Qt::QueuedConnection);
    }
#else
    checking_.store(false);
    if (self) {
      QMetaObject::invokeMethod(
          self,
          [self, userInitiated]() {
            if (self) emit self->UpdateError(QStringLiteral("Auto-update disponível apenas no Windows."), userInitiated);
          },
          Qt::QueuedConnection);
    }
#endif
  });
}

void PluginUpdater::DownloadAndInstall(const QString &downloadUrl, const QString &targetVersion) {
  if (downloading_.exchange(true)) return;
  JoinWorker(downloadThread_);

  const QUrl url(downloadUrl);
  if (!IsAllowedReleaseUrl(url)) {
    downloading_.store(false);
    emit UpdateError(QStringLiteral("URL de download rejeitada pela política de segurança."), true);
    return;
  }

  const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
  if (tempDir.isEmpty()) {
    downloading_.store(false);
    emit UpdateError(QStringLiteral("Pasta temporária do Windows indisponível."), true);
    return;
  }

  QString safeVer = targetVersion;
  safeVer.remove(QRegularExpression(QStringLiteral("[^0-9A-Za-z._-]")));
  if (safeVer.isEmpty()) safeVer = QStringLiteral("latest");

  const QString destPath = QDir(tempDir).filePath(
      QStringLiteral("COE-Multistream-Setup-v%1.exe").arg(safeVer));

  emit DownloadStarted(safeVer);
  QPointer<PluginUpdater> self(this);
  const QString curVer = currentVersion_;

  downloadThread_ = std::thread([this, self, url, curVer, destPath, safeVer]() {
#ifdef _WIN32
    qint64 bytes = 0;
    QString errMsg;
    const std::wstring ua =
        QStringLiteral("obs-coe-multistream/%1").arg(curVer).toStdWString();

    const bool ok = WinHttpDownloadToFile(
        url, ua, destPath, cancelled_,
        [self](int pct) {
          if (self) {
            QMetaObject::invokeMethod(
                self,
                [self, pct]() {
                  if (self) emit self->DownloadProgress(pct);
                },
                Qt::QueuedConnection);
          }
        },
        bytes, errMsg);
    downloading_.store(false);

    if (cancelled_.load(std::memory_order_acquire) || !self) return;

    if (!ok || bytes < kMinInstallerBytes) {
      QFile::remove(destPath);
      const QString msg = errMsg.isEmpty() ? QStringLiteral("Arquivo de atualização incompleto.") : errMsg;
      QMetaObject::invokeMethod(
          self,
          [self, msg]() {
            if (self) emit self->UpdateError(msg, true);
          },
          Qt::QueuedConnection);
      return;
    }

    QMetaObject::invokeMethod(
        self,
        [self, destPath, safeVer]() {
          if (!self) return;
          const std::wstring wPath = QDir::toNativeSeparators(destPath).toStdWString();
          const std::wstring wArgs = L"/SILENT";
          // Usa "open" primeiro (o manifesto do Inno Setup solicita UAC mantendo o stub do usuário original)
          HINSTANCE res = ShellExecuteW(nullptr, L"open", wPath.c_str(), wArgs.c_str(),
                                        nullptr, SW_SHOWNORMAL);
          if (reinterpret_cast<INT_PTR>(res) <= 32) {
            res = ShellExecuteW(nullptr, L"runas", wPath.c_str(), wArgs.c_str(),
                                nullptr, SW_SHOWNORMAL);
          }
          if (reinterpret_cast<INT_PTR>(res) <= 32) {
            emit self->UpdateError(
                QStringLiteral("Atualização cancelada ou sem permissão de administrador (UAC)."),
                true);
            return;
          }
          emit self->InstallerLaunched(safeVer);
          // Fecha a janela principal do OBS graciosamente para liberar obs-coe-multistream.dll imediatamente
          QTimer::singleShot(350, []() {
            if (auto *mainWin = static_cast<QWidget *>(obs_frontend_get_main_window())) {
              mainWin->close();
            }
          });
        },
        Qt::QueuedConnection);
#else
    downloading_.store(false);
#endif
  });
}

} // namespace coe

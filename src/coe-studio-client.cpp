#include "coe-studio-client.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QTime>
#include <QUrl>

#include <algorithm>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#endif

namespace coe {

namespace {

#ifdef _WIN32
struct ScopedWinHttp {
  HINTERNET h = nullptr;
  ScopedWinHttp() = default;
  explicit ScopedWinHttp(HINTERNET handle) noexcept : h(handle) {}
  ~ScopedWinHttp() {
    if (h) WinHttpCloseHandle(h);
  }
  ScopedWinHttp(const ScopedWinHttp &) = delete;
  ScopedWinHttp &operator=(const ScopedWinHttp &) = delete;
  explicit operator bool() const noexcept { return h != nullptr; }
};
#endif

} // namespace

CoeStudioClient::CoeStudioClient(QObject *parent)
    : QObject(parent), reconnectTimer_(new QTimer(this)) {
  qRegisterMetaType<coe::ChatMessage>("coe::ChatMessage");
  qRegisterMetaType<coe::ViewerCounts>("coe::ViewerCounts");

  reconnectTimer_->setSingleShot(true);
  reconnectTimer_->setInterval(5000);
  connect(reconnectTimer_, &QTimer::timeout, this, &CoeStudioClient::ConnectStream);
  LoadConfig();
}

CoeStudioClient::~CoeStudioClient() {
  reconnectTimer_->stop();
  StopSseWorker();
  JoinMetaWorker();
}

void CoeStudioClient::LoadConfig() {
  char *path = obs_module_config_path("studio.json");
  if (!path) return;
  obs_data_t *root = obs_data_create_from_json_file(path);
  bfree(path);
  if (!root) return;

  const char *u = obs_data_get_string(root, "baseUrl");
  const char *t = obs_data_get_string(root, "alertToken");
  if (u && *u) baseUrl_ = QString::fromUtf8(u).trimmed();
  if (t && *t) alertToken_ = QString::fromUtf8(t).trimmed();
  obs_data_release(root);
}

void CoeStudioClient::SaveConfig(const QString &baseUrl, const QString &alertToken) {
  baseUrl_ = baseUrl.trimmed();
  while (baseUrl_.endsWith('/')) baseUrl_.chop(1);
  if (baseUrl_.isEmpty()) baseUrl_ = QStringLiteral("http://127.0.0.1:3340");
  alertToken_ = alertToken.trimmed();

  char *dir = obs_module_config_path("");
  if (dir) {
    os_mkdirs(dir);
    bfree(dir);
  }
  char *path = obs_module_config_path("studio.json");
  if (!path) return;

  obs_data_t *root = obs_data_create();
  if (root) {
    obs_data_set_string(root, "baseUrl", baseUrl_.toUtf8().constData());
    obs_data_set_string(root, "alertToken", alertToken_.toUtf8().constData());
    obs_data_save_json_safe(root, path, "tmp", "bak");
    obs_data_release(root);
  }
  bfree(path);
}

#ifdef _WIN32
void CoeStudioClient::AbortActiveSseHandles() {
  HINTERNET req = nullptr;
  HINTERNET conn = nullptr;
  HINTERNET sess = nullptr;
  {
    std::lock_guard<std::mutex> lock(handleMutex_);
    req = static_cast<HINTERNET>(activeSseRequest_);
    conn = static_cast<HINTERNET>(activeSseConnect_);
    sess = static_cast<HINTERNET>(activeSseSession_);
    activeSseRequest_ = nullptr;
    activeSseConnect_ = nullptr;
    activeSseSession_ = nullptr;
  }
  // Fechar os handles do WinHTTP desbloqueia imediatamente WinHttpReceiveResponse / WinHttpReadData!
  if (req) WinHttpCloseHandle(req);
  if (conn) WinHttpCloseHandle(conn);
  if (sess) WinHttpCloseHandle(sess);
}
#endif

void CoeStudioClient::StopSseWorker() {
  sseStopRequested_.store(true, std::memory_order_release);
  sseGeneration_.fetch_add(1, std::memory_order_acq_rel);
#ifdef _WIN32
  AbortActiveSseHandles();
#endif
  if (sseThread_.joinable()) {
    sseThread_.join();
  }
}

void CoeStudioClient::JoinMetaWorker() {
  if (metaThread_.joinable()) {
    metaThread_.join();
  }
}

void CoeStudioClient::DisconnectStream() {
  reconnectTimer_->stop();
  StopSseWorker();
  sseBuffer_.clear();
  if (connected_.exchange(false, std::memory_order_acq_rel)) {
    emit ConnectionChanged(false, QStringLiteral("Desconectado"));
  }
}

void CoeStudioClient::ConnectStream() {
  reconnectTimer_->stop();
  StopSseWorker();
  sseBuffer_.clear();

  if (alertToken_.isEmpty() || baseUrl_.isEmpty()) {
    connected_.store(false, std::memory_order_release);
    emit ConnectionChanged(false, QStringLiteral("Cole seu Token do Estúdio"));
    return;
  }

  const QUrl url(QStringLiteral("%1/api/overlay/%2/stream")
                     .arg(baseUrl_, QString::fromUtf8(QUrl::toPercentEncoding(alertToken_))));
  const QString scheme = url.scheme().toLower();
  if (!url.isValid() || (scheme != QStringLiteral("http") && scheme != QStringLiteral("https"))) {
    connected_.store(false, std::memory_order_release);
    emit ConnectionChanged(false, QStringLiteral("Endereço inválido"));
    return;
  }

  sseStopRequested_.store(false, std::memory_order_release);
  const uint64_t gen = sseGeneration_.fetch_add(1, std::memory_order_acq_rel) + 1;
  emit ConnectionChanged(false, QStringLiteral("Conectando..."));

  QPointer<CoeStudioClient> self(this);

  sseThread_ = std::thread([this, self, url, gen]() {
#ifdef _WIN32
    const bool isHttps = (url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0);
    const std::wstring host = url.host().toStdWString();
    const INTERNET_PORT port =
        static_cast<INTERNET_PORT>(url.port(isHttps ? 443 : 80));

    QString pathAndQuery = url.path(QUrl::FullyEncoded);
    if (pathAndQuery.isEmpty()) pathAndQuery = QStringLiteral("/");
    if (url.hasQuery()) {
      pathAndQuery += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
    }
    const std::wstring wPath = pathAndQuery.toStdWString();

    HINTERNET hSess = WinHttpOpen(L"obs-coe-studio/1.4.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                  WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSess) {
      if (self && !sseStopRequested_.load(std::memory_order_acquire)) {
        QMetaObject::invokeMethod(
            self,
            [self, gen]() {
              if (!self || self->sseGeneration_.load() != gen) return;
              self->connected_.store(false);
              emit self->ConnectionChanged(false, QStringLiteral("Falha de rede local"));
            },
            Qt::QueuedConnection);
      }
      return;
    }

    // Timeouts: resolve 8s, connect 8s, send 10s, receive longo (90s — servidor envia heartbeat SSE)
    WinHttpSetTimeouts(hSess, 8000, 8000, 10000, 90000);

    HINTERNET hConn = WinHttpConnect(hSess, host.c_str(), port, 0);
    HINTERNET hReq = hConn
                         ? WinHttpOpenRequest(hConn, L"GET", wPath.c_str(), nullptr,
                                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              isHttps ? WINHTTP_FLAG_SECURE : 0)
                         : nullptr;

    {
      std::lock_guard<std::mutex> lock(handleMutex_);
      if (sseStopRequested_.load(std::memory_order_acquire)) {
        if (hReq) WinHttpCloseHandle(hReq);
        if (hConn) WinHttpCloseHandle(hConn);
        if (hSess) WinHttpCloseHandle(hSess);
        return;
      }
      activeSseSession_ = hSess;
      activeSseConnect_ = hConn;
      activeSseRequest_ = hReq;
    }

    bool shouldReconnect = false;
    QString failStatus = QStringLiteral("Reconectando...");

    if (hReq) {
      const std::wstring hdrs = L"Accept: text/event-stream\r\nCache-Control: no-cache\r\n";
      const BOOL sent = WinHttpSendRequest(hReq, hdrs.c_str(), static_cast<DWORD>(hdrs.size()),
                                           WINHTTP_NO_REQUEST_DATA, 0, 0, 0);
      const BOOL recvd = sent ? WinHttpReceiveResponse(hReq, nullptr) : FALSE;

      DWORD statusCode = 0;
      DWORD statusSize = sizeof(statusCode);
      if (recvd) {
        WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                            WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                            WINHTTP_NO_HEADER_INDEX);
      }

      if (recvd && statusCode >= 200 && statusCode < 300) {
        if (self && !sseStopRequested_.load(std::memory_order_acquire)) {
          QMetaObject::invokeMethod(
              self,
              [self, gen]() {
                if (!self || self->sseGeneration_.load() != gen) return;
                self->connected_.store(true, std::memory_order_release);
                emit self->ConnectionChanged(true, QStringLiteral("● Conectado ao Estúdio"));
              },
              Qt::QueuedConnection);
        }

        char buf[8192];
        while (!sseStopRequested_.load(std::memory_order_acquire)) {
          DWORD readBytes = 0;
          if (!WinHttpReadData(hReq, buf, sizeof(buf), &readBytes) || readBytes == 0) {
            break;
          }
          QByteArray chunk(buf, static_cast<int>(readBytes));
          if (self && !sseStopRequested_.load(std::memory_order_acquire)) {
            QMetaObject::invokeMethod(
                self,
                [self, gen, chunk]() {
                  if (!self || self->sseGeneration_.load() != gen) return;
                  self->ProcessSseChunkOnUi(chunk);
                },
                Qt::QueuedConnection);
          }
        }
        shouldReconnect = !sseStopRequested_.load(std::memory_order_acquire);
      } else if (!sseStopRequested_.load(std::memory_order_acquire)) {
        if (statusCode == 401 || statusCode == 403 || statusCode == 404) {
          failStatus = QStringLiteral("Token não encontrado (HTTP %1)").arg(statusCode);
          shouldReconnect = false;
        } else {
          failStatus = statusCode > 0 ? QStringLiteral("Servidor HTTP %1").arg(statusCode)
                                      : QStringLiteral("Estúdio offline • tentando...");
          shouldReconnect = true;
        }
      }
    } else {
      shouldReconnect = !sseStopRequested_.load(std::memory_order_acquire);
    }

    AbortActiveSseHandles();

    if (self && !sseStopRequested_.load(std::memory_order_acquire)) {
      QMetaObject::invokeMethod(
          self,
          [self, gen, shouldReconnect, failStatus]() {
            if (!self || self->sseGeneration_.load() != gen) return;
            self->connected_.store(false, std::memory_order_release);
            emit self->ConnectionChanged(false, failStatus);
            if (shouldReconnect) {
              self->reconnectTimer_->start();
            }
          },
          Qt::QueuedConnection);
    }
#endif
  });
}

void CoeStudioClient::ProcessSseChunkOnUi(const QByteArray &chunk) {
  sseBuffer_.append(chunk);
  sseBuffer_.replace("\r\n", "\n");
  while (true) {
    const int sep = sseBuffer_.indexOf("\n\n");
    if (sep < 0) break;

    const QByteArray frame = sseBuffer_.left(sep);
    sseBuffer_.remove(0, sep + 2);

    QString eventName = QStringLiteral("message");
    QByteArray data;
    const QList<QByteArray> lines = frame.split('\n');
    for (const QByteArray &line : lines) {
      if (line.startsWith(':')) continue;
      if (line.startsWith("event:")) {
        eventName = QString::fromUtf8(line.mid(6)).trimmed();
      } else if (line.startsWith("data:")) {
        if (!data.isEmpty()) data.append('\n');
        data.append(line.mid(5).trimmed());
      }
    }
    if (!data.isEmpty()) {
      HandleSseEvent(eventName, data);
    }
  }
}

void CoeStudioClient::HandleSseEvent(const QString &eventName, const QByteArray &data) {
  const QJsonDocument doc = QJsonDocument::fromJson(data);
  if (!doc.isObject()) return;
  const QJsonObject obj = doc.object();

  if (eventName == QStringLiteral("chat_message")) {
    ChatMessage msg;
    msg.id = obj.value(QStringLiteral("id")).toString();
    msg.platform = obj.value(QStringLiteral("platform")).toString(QStringLiteral("twitch"));
    msg.author = obj.value(QStringLiteral("author")).toString(QStringLiteral("Viewer"));
    msg.color = obj.value(QStringLiteral("color")).toString(QStringLiteral("#b7bddc"));
    msg.message = obj.value(QStringLiteral("message")).toString();
    msg.badge = obj.value(QStringLiteral("badge")).toString();
    msg.isHighlight = obj.value(QStringLiteral("isHighlight")).toBool(false);
    msg.timestamp = QTime::currentTime().toString(QStringLiteral("HH:mm"));
    emit ChatMessageReceived(msg);
  } else if (eventName == QStringLiteral("viewer_counts")) {
    ViewerCounts vc;
    vc.total = obj.value(QStringLiteral("total")).toInt(0);
    vc.twitch = obj.value(QStringLiteral("twitch")).toInt(0);
    vc.youtube = obj.value(QStringLiteral("youtube")).toInt(0);
    vc.kick = obj.value(QStringLiteral("kick")).toInt(0);
    emit ViewerCountsUpdated(vc);
  }
}

void CoeStudioClient::ApplyStreamMeta(const QString &platform, const QString &title,
                                      const QString &category) {
  if (alertToken_.isEmpty() || baseUrl_.isEmpty()) {
    emit StreamMetaResult(false, QStringLiteral("Conecte seu Token do Estúdio na aba Multichat primeiro."));
    return;
  }

  if (metaBusy_.exchange(true, std::memory_order_acq_rel)) {
    return;
  }
  JoinMetaWorker();

  const QUrl url(QStringLiteral("%1/api/overlay/%2/stream-meta")
                     .arg(baseUrl_, QString::fromUtf8(QUrl::toPercentEncoding(alertToken_))));
  QJsonObject body;
  body.insert(QStringLiteral("platform"), platform);
  body.insert(QStringLiteral("title"), title);
  body.insert(QStringLiteral("category"), category);
  const QByteArray jsonPayload = QJsonDocument(body).toJson(QJsonDocument::Compact);

  QPointer<CoeStudioClient> self(this);
  metaThread_ = std::thread([this, self, url, jsonPayload]() {
#ifdef _WIN32
    bool ok = false;
    QString resultMsg = QStringLiteral("Não foi possível atualizar título e jogo.");

    const bool isHttps = (url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0);
    ScopedWinHttp sess(WinHttpOpen(L"obs-coe-studio/1.4.1", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (sess) {
      WinHttpSetTimeouts(sess.h, 8000, 8000, 10000, 12000);
      const std::wstring host = url.host().toStdWString();
      const INTERNET_PORT port = static_cast<INTERNET_PORT>(url.port(isHttps ? 443 : 80));
      ScopedWinHttp conn(WinHttpConnect(sess.h, host.c_str(), port, 0));
      if (conn) {
        QString pathAndQuery = url.path(QUrl::FullyEncoded);
        if (pathAndQuery.isEmpty()) pathAndQuery = QStringLiteral("/");
        if (url.hasQuery()) pathAndQuery += QLatin1Char('?') + url.query(QUrl::FullyEncoded);
        const std::wstring wPath = pathAndQuery.toStdWString();

        ScopedWinHttp req(WinHttpOpenRequest(conn.h, L"POST", wPath.c_str(), nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                             isHttps ? WINHTTP_FLAG_SECURE : 0));
        if (req) {
          const std::wstring hdrs = L"Content-Type: application/json\r\n";
          const DWORD bodyLen = static_cast<DWORD>(jsonPayload.size());
          if (WinHttpSendRequest(req.h, hdrs.c_str(), static_cast<DWORD>(hdrs.size()),
                                 const_cast<char *>(jsonPayload.constData()), bodyLen, bodyLen, 0) &&
              WinHttpReceiveResponse(req.h, nullptr)) {
            DWORD statusCode = 0;
            DWORD sz = sizeof(statusCode);
            WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &sz,
                                WINHTTP_NO_HEADER_INDEX);
            if (statusCode >= 200 && statusCode < 300) {
              ok = true;
              resultMsg = QStringLiteral("✓ Título e jogo atualizados!");
            } else {
              resultMsg = QStringLiteral("Servidor retornou HTTP %1.").arg(statusCode);
            }
          } else {
            resultMsg = QStringLiteral("Sem resposta do servidor COE.");
          }
        }
      }
    }

    metaBusy_.store(false, std::memory_order_release);
    if (self) {
      QMetaObject::invokeMethod(
          self,
          [self, ok, resultMsg]() {
            if (self) emit self->StreamMetaResult(ok, resultMsg);
          },
          Qt::QueuedConnection);
    }
#else
    metaBusy_.store(false, std::memory_order_release);
#endif
  });
}

} // namespace coe

#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QTimer>

#include <atomic>
#include <mutex>
#include <thread>

namespace coe {

struct ChatMessage {
  QString id;
  QString platform; // twitch | youtube | kick | pix | system
  QString author;
  QString color;
  QString message;
  QString badge;
  bool isHighlight = false;
  QString timestamp;
};

struct ViewerCounts {
  int total = 0;
  int twitch = 0;
  int youtube = 0;
  int kick = 0;
};

/**
 * Cliente SSE + REST via WinHTTP nativo (Windows SChannel TLS 1.2/1.3) para conectar o Dock do OBS
 * ao servidor COE Streamers sem depender de plugins OpenSSL/TLS ausentes no Qt6 do OBS:
 * - Suporta tanto http://127.0.0.1:3340 (local) quanto https://... (produção)
 * - Recebe Multichat unificado em tempo real (Twitch, YouTube, Kick, Pix & Sustos)
 * - Recebe Contador de Audiência ao vivo
 * - Envia Título e Jogo/Categoria da Live por plataforma
 */
class CoeStudioClient : public QObject {
  Q_OBJECT

public:
  explicit CoeStudioClient(QObject *parent = nullptr);
  ~CoeStudioClient() override;

  void LoadConfig();
  void SaveConfig(const QString &baseUrl, const QString &alertToken);

  QString BaseUrl() const { return baseUrl_; }
  QString AlertToken() const { return alertToken_; }
  bool IsConnected() const { return connected_.load(std::memory_order_acquire); }

public slots:
  void ConnectStream();
  void DisconnectStream();
  void ApplyStreamMeta(const QString &platform, const QString &title, const QString &category);

signals:
  void ConnectionChanged(bool connected, const QString &statusText);
  void ChatMessageReceived(const coe::ChatMessage &msg);
  void ViewerCountsUpdated(const coe::ViewerCounts &counts);
  void StreamMetaResult(bool ok, const QString &message);

private:
  void StopSseWorker();
  void JoinMetaWorker();
  void ProcessSseChunkOnUi(const QByteArray &chunk);
  void HandleSseEvent(const QString &eventName, const QByteArray &data);

#ifdef _WIN32
  void AbortActiveSseHandles();
#endif

  QString baseUrl_ = QStringLiteral("http://127.0.0.1:3340");
  QString alertToken_;
  std::atomic<bool> connected_{false};
  std::atomic<bool> sseStopRequested_{false};
  std::atomic<uint64_t> sseGeneration_{0};

  std::thread sseThread_;
  std::thread metaThread_;
  std::atomic<bool> metaBusy_{false};

#ifdef _WIN32
  std::mutex handleMutex_;
  void *activeSseRequest_ = nullptr; // HINTERNET fechado para interromper leitura bloqueante imediatamente
  void *activeSseConnect_ = nullptr;
  void *activeSseSession_ = nullptr;
#endif

  QByteArray sseBuffer_;
  QTimer *reconnectTimer_ = nullptr;
};

} // namespace coe

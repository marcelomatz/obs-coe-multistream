#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

class QNetworkReply;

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
 * Cliente SSE + REST (Qt6::Network) para conectar o Dock do OBS ao servidor COE Streamers:
 * - Recebe Multichat unificado em tempo real (Twitch, YouTube, Kick, Pix)
 * - Recebe Contador de Audiência ao vivo
 * - Envia Título e Categoria da Live por plataforma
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
  bool IsConnected() const { return connected_; }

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
  void ProcessSseBuffer();
  void HandleSseEvent(const QString &eventName, const QByteArray &data);

  QString baseUrl_ = QStringLiteral("http://127.0.0.1:3340");
  QString alertToken_;
  bool connected_ = false;

  QNetworkAccessManager *nam_ = nullptr;
  QPointer<QNetworkReply> sseReply_;
  QByteArray sseBuffer_;
  QTimer *reconnectTimer_ = nullptr;
};

} // namespace coe

#include "coe-studio-client.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTime>
#include <QUrl>

namespace coe {

CoeStudioClient::CoeStudioClient(QObject *parent)
    : QObject(parent),
      nam_(new QNetworkAccessManager(this)),
      reconnectTimer_(new QTimer(this)) {
  reconnectTimer_->setSingleShot(true);
  reconnectTimer_->setInterval(5000);
  connect(reconnectTimer_, &QTimer::timeout, this, &CoeStudioClient::ConnectStream);
  LoadConfig();
}

CoeStudioClient::~CoeStudioClient() {
  DisconnectStream();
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

void CoeStudioClient::DisconnectStream() {
  reconnectTimer_->stop();
  if (sseReply_) {
    sseReply_->abort();
    sseReply_->deleteLater();
    sseReply_ = nullptr;
  }
  sseBuffer_.clear();
  if (connected_) {
    connected_ = false;
    emit ConnectionChanged(false, QStringLiteral("Desconectado"));
  }
}

void CoeStudioClient::ConnectStream() {
  DisconnectStream();
  if (alertToken_.isEmpty() || baseUrl_.isEmpty()) {
    emit ConnectionChanged(false, QStringLiteral("Informe o Token COE"));
    return;
  }

  const QUrl url(QStringLiteral("%1/api/overlay/%2/stream")
                     .arg(baseUrl_, QString::fromUtf8(QUrl::toPercentEncoding(alertToken_))));
  if (!url.isValid()) {
    emit ConnectionChanged(false, QStringLiteral("URL inválida"));
    return;
  }

  QNetworkRequest req(url);
  req.setRawHeader("Accept", "text/event-stream");
  req.setRawHeader("Cache-Control", "no-cache");
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::NoLessSafeRedirectPolicy);

  emit ConnectionChanged(false, QStringLiteral("Conectando..."));
  QNetworkReply *reply = nam_->get(req);
  sseReply_ = reply;

  connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
    if (sseReply_ != reply) return;
    if (!connected_) {
      connected_ = true;
      emit ConnectionChanged(true, QStringLiteral("Conectado ao COE"));
    }
    sseBuffer_.append(reply->readAll());
    ProcessSseBuffer();
  });

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const bool wasActive = (sseReply_ == reply);
    if (wasActive) sseReply_ = nullptr;
    const auto err = reply->error();
    reply->deleteLater();

    if (wasActive && err != QNetworkReply::OperationCanceledError) {
      connected_ = false;
      emit ConnectionChanged(false, QStringLiteral("Reconectando..."));
      reconnectTimer_->start();
    }
  });
}

void CoeStudioClient::ProcessSseBuffer() {
  // Normaliza \r\n -> \n e separa frames por \n\n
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
      if (line.startsWith(':')) continue; // heartbeat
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
    msg.color = obj.value(QStringLiteral("color")).toString(QStringLiteral("#94a3b8"));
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
    emit StreamMetaResult(false, QStringLiteral("Conecte seu Token COE na aba Multichat primeiro."));
    return;
  }

  const QUrl url(QStringLiteral("%1/api/overlay/%2/stream-meta")
                     .arg(baseUrl_, QString::fromUtf8(QUrl::toPercentEncoding(alertToken_))));
  QNetworkRequest req(url);
  req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
  req.setTransferTimeout(10000);

  QJsonObject body;
  body.insert(QStringLiteral("platform"), platform);
  body.insert(QStringLiteral("title"), title);
  body.insert(QStringLiteral("category"), category);

  QNetworkReply *reply = nam_->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const auto err = reply->error();
    const QString errStr = reply->errorString();
    reply->deleteLater();
    if (err != QNetworkReply::NoError) {
      emit StreamMetaResult(false, QStringLiteral("Erro ao salvar título/categoria: %1").arg(errStr));
      return;
    }
    emit StreamMetaResult(true, QStringLiteral("Título e categoria atualizados com sucesso!"));
  });
}

} // namespace coe

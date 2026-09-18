#include "AiAssistant.h"

#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

#include "DatabaseManager.h"

// ============================================================================
AiAssistant::AiAssistant(QObject* parent)
    : QObject(parent)
{
    m_nam = new QNetworkAccessManager(this);
}

bool AiAssistant::hasApiKey() const
{
    return !DatabaseManager::instance().getSetting("ai_api_key").trimmed().isEmpty();
}

// ============================================================================
void AiAssistant::ask(const QString& prompt)
{
    DatabaseManager& db = DatabaseManager::instance();
    QString baseUrl = db.getSetting("ai_base_url", QStringLiteral("https://api.deepseek.com"));
    QString apiKey  = db.getSetting("ai_api_key");
    QString model   = db.getSetting("ai_model", QStringLiteral("deepseek-chat"));
    double temp     = db.getSetting("ai_temperature", "0.7").toDouble();

    if (apiKey.trimmed().isEmpty()) {
        emit errorOccurred(QStringLiteral(
            "未配置 AI API Key。\n请到「工具 → 设置 → AI 助手」填写（需自备 Key，支持 OpenAI 兼容接口，如 DeepSeek）。"));
        return;
    }

    // 处理 base url 尾斜杠
    QString urlStr = baseUrl.trimmed();
    while (urlStr.endsWith('/'))
        urlStr.chop(1);
    m_lastBaseUrl = urlStr;
    QUrl url(QStringLiteral("%1/chat/completions").arg(urlStr));
    if (!url.isValid()) {
        emit errorOccurred(QStringLiteral("AI Base URL 无效，请检查设置"));
        return;
    }

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Authorization", ("Bearer " + apiKey.trimmed()).toUtf8());

    QJsonObject msg;
    msg.insert(QStringLiteral("role"), QStringLiteral("user"));
    msg.insert(QStringLiteral("content"), prompt);

    QJsonArray messages;
    messages.append(msg);

    QJsonObject body;
    body.insert(QStringLiteral("model"), model.trimmed());
    body.insert(QStringLiteral("messages"), messages);
    body.insert(QStringLiteral("temperature"), temp);
    body.insert(QStringLiteral("stream"), false);

    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            // 提取 HTTP 状态码 + 服务端错误信息
            int httpCode = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            QByteArray data = reply->readAll();
            QString detail = QString::fromUtf8(data);
            // 优先从 JSON error.message 提取
            QJsonDocument doc = QJsonDocument::fromJson(data);
            if (doc.isObject()) {
                QString msg = doc.object().value("error").toObject().value("message").toString();
                if (!msg.isEmpty())
                    detail = msg;
            }
            if (detail.size() > 300)
                detail = detail.left(300) + "...";
            QString reason = reply->errorString();
            emit errorOccurred(QStringLiteral(
                "🤖 AI 请求失败\n"
                "HTTP 状态码：%1\n"
                "错误信息：%2\n"
                "服务端返回：%3\n\n"
                "请检查：\n"
                "1. API Key 是否正确（工具 → 设置 → AI 助手 → 测试连接）\n"
                "2. 模型名是否存在（如 deepseek-chat）\n"
                "3. 网络是否能访问 %4")
                .arg(httpCode).arg(reason, detail).arg(m_lastBaseUrl));
            return;
        }
        QJsonParseError parseErr;
        QJsonDocument doc = QJsonDocument::fromJson(reply->readAll(), &parseErr);
        if (parseErr.error != QJsonParseError::NoError) {
            emit errorOccurred(QStringLiteral("AI 响应解析失败"));
            return;
        }
        QString content = doc.object()
                              .value(QStringLiteral("choices")).toArray().at(0).toObject()
                              .value(QStringLiteral("message")).toObject()
                              .value(QStringLiteral("content")).toString();
        if (content.trimmed().isEmpty()) {
            emit errorOccurred(QStringLiteral("AI 返回内容为空"));
            return;
        }
        emit responseReady(content.trimmed());
    });
}

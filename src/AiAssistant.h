#pragma once

#include <QObject>

class QNetworkAccessManager;

// ============================================================================
// AiAssistant - AI 助手（OpenAI 兼容 Chat Completions API）
// 配置从数据库 settings 表读取：
//   ai_base_url   默认 https://api.deepseek.com
//   ai_api_key    用户自备
//   ai_model      默认 deepseek-chat
//   ai_temperature 0.7
// ============================================================================
class AiAssistant : public QObject
{
    Q_OBJECT
public:
    explicit AiAssistant(QObject* parent = nullptr);

    // 发起一次对话请求（异步），结果通过信号返回
    void ask(const QString& prompt);

    // 当前是否已配置 API Key
    bool hasApiKey() const;

    // 当前配置的 Base URL（用于错误提示）
    QString baseUrl() const { return m_lastBaseUrl; }

signals:
    void responseReady(const QString& text);
    void errorOccurred(const QString& message);

private:
    QNetworkAccessManager* m_nam = nullptr;
    QString m_lastBaseUrl;   // 最近一次请求的 Base URL
};

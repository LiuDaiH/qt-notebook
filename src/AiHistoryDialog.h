#pragma once

#include <QDialog>

class QListWidget;
class QPushButton;

// ============================================================================
// AiHistoryDialog - AI 对话历史（聊天窗口风格）
// 用户消息右对齐蓝色气泡，AI 回复左对齐灰色气泡，带时间戳
// ============================================================================
class AiHistoryDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AiHistoryDialog(QWidget* parent = nullptr);

private:
    void reload();
    void buildBubble(QListWidget* list, const QString& role,
                     const QString& content, const QString& time);

    QListWidget* m_list = nullptr;
    QPushButton* m_clearBtn = nullptr;
};

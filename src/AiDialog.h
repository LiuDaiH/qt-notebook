#pragma once

#include <QDialog>

class QTextEdit;
class QLabel;
class QPushButton;

// ============================================================================
// AiDialog - AI 结果展示对话框
// 展示回复内容，支持插入笔记 / 替换选中 / 复制
// ============================================================================
class AiDialog : public QDialog
{
    Q_OBJECT
public:
    explicit AiDialog(const QString& title, const QString& result, QWidget* parent = nullptr);

signals:
    // 请求把结果插入编辑器
    void insertRequested(const QString& text);
    // 请求用结果替换选中文本
    void replaceRequested(const QString& text);
    // 请求复制结果
    void copyRequested(const QString& text);

private:
    QTextEdit*  m_resultEdit = nullptr;
    QLabel*     m_statusLbl  = nullptr;
    QPushButton* m_insertBtn = nullptr;
    QPushButton* m_replaceBtn = nullptr;
};

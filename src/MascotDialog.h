#pragma once

#include <QDialog>

class QListWidget;
class QTextEdit;
class QLineEdit;
class AiAssistant;

// ============================================================================
// MascotDialog - 小人的问答对话框
// 常见问题快捷列表 + 自由提问（内置知识库 / AI 回答）
// ============================================================================
class MascotDialog : public QDialog
{
    Q_OBJECT
public:
    explicit MascotDialog(QWidget* parent = nullptr);

private slots:
    void onQuestionClicked(int row);
    void onAsk();

private:
    QString answerFor(const QString& question) const;
    void showAnswer(const QString& text);

    QListWidget*  m_questionList = nullptr;
    QTextEdit*    m_answerEdit = nullptr;
    QLineEdit*    m_input = nullptr;
    AiAssistant*  m_ai = nullptr;
    QString       m_pendingQuestion;
};

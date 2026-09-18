#pragma once

#include <QDialog>

class QLineEdit;
class QComboBox;
class QLabel;
class QPushButton;

// ============================================================================
// NoteDialog - 新建笔记对话框
// 输入标题 + 选择分类，实时预览自动生成的文件名
// ============================================================================
class NoteDialog : public QDialog
{
    Q_OBJECT
public:
    explicit NoteDialog(QWidget* parent = nullptr, int preselectCategoryId = 0);

    // 最终生成的文件名（调用 generate，会消耗 {seq} 序号）
    QString generatedName() const;
    int     categoryId() const;

private slots:
    void updatePreview();

private:
    QLineEdit*   m_titleEdit  = nullptr;
    QComboBox*   m_categoryCmb = nullptr;
    QLabel*      m_templateLbl = nullptr;
    QLabel*      m_previewLbl  = nullptr;
    QPushButton* m_okBtn      = nullptr;
};

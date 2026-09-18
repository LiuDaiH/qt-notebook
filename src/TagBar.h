#pragma once

#include <QWidget>

class QLineEdit;
class QHBoxLayout;
class QScrollArea;
class QPushButton;

// ============================================================================
// TagBar - 标签栏组件
// 显示当前笔记的标签 chips，支持添加 / 移除 / 点击筛选
// ============================================================================
class TagBar : public QWidget
{
    Q_OBJECT
public:
    explicit TagBar(QWidget* parent = nullptr);

    // 设置当前笔记的标签
    void setTags(const QStringList& tags);
    // 设置全库标签（用于自动补全）
    void setAllTags(const QStringList& tags);
    QStringList currentTags() const;
    void clear();

signals:
    void tagClicked(const QString& tag);   // 点击标签 → 筛选
    void tagRemoved(const QString& tag);   // 点击 × → 移除标签
    void tagAdded(const QString& tag);     // 输入回车/点击添加 → 添加标签

private:
    void rebuild();

    QLineEdit*    m_input  = nullptr;
    QPushButton*  m_addBtn = nullptr;
    QHBoxLayout*  m_chipsLayout = nullptr;
    QScrollArea*  m_scroll = nullptr;
    QStringList   m_tags;
    QStringList   m_allTags;
};

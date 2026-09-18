#pragma once

#include <QString>
#include <QStringList>
#include <QTextDocument>

// ============================================================================
// 学习状态（参考 Notion Status / Anki 的状态流转）
//   0 未学  1 学习中  2 已掌握  3 待复习
// ============================================================================
namespace StudyStatus {
    inline const int Unstarted  = 0;
    inline const int Learning   = 1;
    inline const int Mastered   = 2;
    inline const int Review     = 3;

    inline QString icon(int s) {
        switch (s) {
        case Learning: return QStringLiteral("📖");
        case Mastered: return QStringLiteral("✅");
        case Review:   return QStringLiteral("🔄");
        default:       return QStringLiteral("📌");
        }
    }
    inline QString label(int s) {
        switch (s) {
        case Learning: return QStringLiteral("学习中");
        case Mastered: return QStringLiteral("已掌握");
        case Review:   return QStringLiteral("待复习");
        default:       return QStringLiteral("未学");
        }
    }
    // 状态徽标颜色（亮色/暗色主题）
    inline QString color(int s, bool dark) {
        switch (s) {
        case Learning: return dark ? QStringLiteral("#58c4dd") : QStringLiteral("#0e7490");
        case Mastered: return dark ? QStringLiteral("#4ade80") : QStringLiteral("#15803d");
        case Review:   return dark ? QStringLiteral("#fbbf24") : QStringLiteral("#b45309");
        default:       return dark ? QStringLiteral("#8a8f9c") : QStringLiteral("#9aa0ab");
        }
    }
}

// ============================================================================
// Note - 笔记数据模型
// ============================================================================
struct Note
{
    int      id         = -1;   // 数据库主键，-1 表示未持久化
    QString  title;             // 标题（也是文件名）
    QString  content;           // 富文本 HTML 内容
    int      categoryId = 0;    // 所属分类 id，0 表示未分类
    bool     isFavorite = false;// 是否收藏
    bool     isDeleted  = false;// 是否在回收站
    int      studyStatus = StudyStatus::Unstarted;  // 学习状态
    QString  createdAt;         // 创建时间 yyyy-MM-dd HH:mm:ss
    QString  updatedAt;         // 更新时间

    // 摘要：去掉 HTML 标签后的纯文本前 N 个字符
    QString summary(int maxLen = 80) const;
    // 纯文本内容
    QString plainText() const;
};

// ============================================================================
// Note::summary - 去除 HTML 标签，返回纯文本摘要
// ============================================================================
inline QString Note::summary(int maxLen) const
{
    QTextDocument doc;
    doc.setHtml(content);
    QString plain = doc.toPlainText();
    plain.replace('\n', ' ');
    if (plain.length() > maxLen)
        plain = plain.left(maxLen) + "...";
    return plain;
}

// ============================================================================
// Note::plainText - 完整纯文本（用于全文搜索 / 导出 txt）
// ============================================================================
inline QString Note::plainText() const
{
    QTextDocument doc;
    doc.setHtml(content);
    return doc.toPlainText();
}

#pragma once

#include <QString>
#include <QVector>
#include <QVariantMap>
#include <QMap>
#include <QPair>

#include "Note.h"
#include "Category.h"

class QSqlDatabase;

// ============================================================================
// DatabaseManager - SQLite 数据库封装（单例）
// 管理分类 / 笔记 / 标签 / 设置 四类数据
// ============================================================================
class DatabaseManager
{
public:
    // 获取单例
    static DatabaseManager& instance();

    // 打开（或创建）数据库，path 为空时使用默认路径（可执行文件目录下 notebook.db）
    bool open(const QString& path = QString());
    void close();
    bool isOpen() const;

    QString databasePath() const { return m_path; }

    // ---------- 分类 ----------
    int  addCategory(const QString& name, int parentId = 0);
    bool updateCategory(int id, const QString& name, int parentId);
    bool deleteCategory(int id);                    // 递归删除子分类，笔记移入未分类
    QVector<Category> allCategories() const;
    QString categoryName(int id) const;

    // ---------- 笔记 ----------
    int  addNote(const Note& note);
    bool updateNote(const Note& note);              // 含 content/title/category/favorite
    bool setNoteCategory(int noteId, int categoryId);   // 只改分类（笔记重新归类）
    bool deleteNote(int id);                        // 逻辑删除 → 回收站
    bool restoreNote(int id);                       // 从回收站恢复
    bool purgeNote(int id);                         // 彻底删除（含标签关联）
    bool purgeAllDeleted();
    QVector<Note> notesByCategory(int categoryId, bool includeDeleted = false) const;
    QVector<Note> notesInRecycleBin() const;
    QVector<Note> favoriteNotes() const;
    QVector<Note> allNotes() const;
    Note noteById(int id) const;
    int  countNotesInCategory(int categoryId) const;   // 用于命名模板 {seq}

    // ---------- 学习进度 ----------
    bool setNoteStudyStatus(int noteId, int status);   // 更新笔记学习状态
    // 统计非回收站笔记的学习状态分布（key = StudyStatus 值，value = 数量）
    QMap<int, int> studyStatusCounts() const;
    // 各分类学习统计：分类名 → (总数, 已掌握数, 学习中数, 待复习数, 未学数)
    QVector<QPair<QString, QVector<int>>> categoryStudyStats() const;

    // ---------- 标签 ----------
    bool addTagToNote(int noteId, const QString& tagName);
    bool removeTagFromNote(int noteId, const QString& tagName);
    QStringList tagsOfNote(int noteId) const;
    QStringList allTags() const;
    QVector<Note> notesByTag(const QString& tagName) const;

    // ---------- 设置 ----------
    QString getSetting(const QString& key, const QString& def = QString()) const;
    void    setSetting(const QString& key, const QString& value);

    // ---------- 全文搜索 ----------
    QVector<Note> search(const QString& keyword) const;

    // ---------- AI 对话历史 ----------
    struct AiMessage {
        QString role;      // user / assistant
        QString content;
        QString time;      // yyyy-MM-dd HH:mm:ss
    };
    bool addAiMessage(const QString& role, const QString& content);
    QVector<AiMessage> aiHistory(int limit = 300) const;
    void clearAiHistory();

private:
    DatabaseManager() = default;
    ~DatabaseManager();
    DatabaseManager(const DatabaseManager&) = delete;
    DatabaseManager& operator=(const DatabaseManager&) = delete;

    void createTables();
    Note  rowToNote(const QVariantMap& row) const;
    void  touchUpdatedAt(int noteId);

    QSqlDatabase* m_db = nullptr;
    QString m_path;
};

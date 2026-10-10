#include "DatabaseManager.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDir>
#include <QCoreApplication>
#include <QDateTime>
#include <QVariant>
#include <QDebug>
#include <algorithm>

// ============================================================================
// 单例
// ============================================================================
DatabaseManager& DatabaseManager::instance()
{
    static DatabaseManager s_instance;
    return s_instance;
}

DatabaseManager::~DatabaseManager()
{
    close();
}

// ============================================================================
// 打开数据库
// ============================================================================
bool DatabaseManager::open(const QString& path)
{
    if (m_db && m_db->isOpen())
        return true;

    QString dbPath = path;
    if (dbPath.isEmpty())
        dbPath = QCoreApplication::applicationDirPath() + "/notebook.db";

    m_db = new QSqlDatabase(QSqlDatabase::addDatabase("QSQLITE"));
    m_db->setDatabaseName(dbPath);
    if (!m_db->open()) {
        qWarning() << "[DB] 打开失败:" << m_db->lastError().text();
        return false;
    }

    m_path = dbPath;
    createTables();
    return true;
}

void DatabaseManager::close()
{
    if (m_db) {
        QString conn = m_db->connectionName();
        m_db->close();
        delete m_db;
        m_db = nullptr;
        QSqlDatabase::removeDatabase(conn);
    }
}

bool DatabaseManager::isOpen() const
{
    return m_db && m_db->isOpen();
}

// ============================================================================
// 建表
// ============================================================================
void DatabaseManager::createTables()
{
    QSqlQuery q(*m_db);
    q.exec("CREATE TABLE IF NOT EXISTS categories ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL,"
           "parent_id INTEGER NOT NULL DEFAULT 0,"
           "sort_order INTEGER NOT NULL DEFAULT 0)");

    q.exec("CREATE TABLE IF NOT EXISTS notes ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "title TEXT NOT NULL,"
           "content TEXT NOT NULL DEFAULT '',"
           "category_id INTEGER NOT NULL DEFAULT 0,"
           "is_favorite INTEGER NOT NULL DEFAULT 0,"
           "is_deleted INTEGER NOT NULL DEFAULT 0,"
           "study_status INTEGER NOT NULL DEFAULT 0,"
           "created_at TEXT NOT NULL,"
           "updated_at TEXT NOT NULL)");

    // 兼容旧库：notes 表缺少 study_status 列时补上
    {
        QSqlQuery check(*m_db);
        check.exec("PRAGMA table_info(notes)");
        bool hasStatus = false;
        while (check.next()) {
            if (check.value(1).toString() == QStringLiteral("study_status")) {
                hasStatus = true;
                break;
            }
        }
        if (!hasStatus)
            q.exec("ALTER TABLE notes ADD COLUMN study_status INTEGER NOT NULL DEFAULT 0");
    }

    q.exec("CREATE TABLE IF NOT EXISTS tags ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "name TEXT NOT NULL UNIQUE)");

    q.exec("CREATE TABLE IF NOT EXISTS note_tags ("
           "note_id INTEGER NOT NULL,"
           "tag_id INTEGER NOT NULL,"
           "PRIMARY KEY (note_id, tag_id))");

    q.exec("CREATE TABLE IF NOT EXISTS settings ("
           "key TEXT PRIMARY KEY,"
           "value TEXT NOT NULL)");

    q.exec("CREATE TABLE IF NOT EXISTS ai_messages ("
           "id INTEGER PRIMARY KEY AUTOINCREMENT,"
           "role TEXT NOT NULL,"
           "content TEXT NOT NULL,"
           "created_at TEXT NOT NULL)");
}

// ============================================================================
// 行 → Note 对象
// ============================================================================
Note DatabaseManager::rowToNote(const QVariantMap& row) const
{
    Note n;
    n.id         = row["id"].toInt();
    n.title      = row["title"].toString();
    n.content    = row["content"].toString();
    n.categoryId = row["category_id"].toInt();
    n.isFavorite = row["is_favorite"].toInt() != 0;
    n.isDeleted  = row["is_deleted"].toInt() != 0;
    n.studyStatus = row["study_status"].toInt();
    n.createdAt  = row["created_at"].toString();
    n.updatedAt  = row["updated_at"].toString();
    return n;
}

void DatabaseManager::touchUpdatedAt(int noteId)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE notes SET updated_at=? WHERE id=?");
    q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    q.addBindValue(noteId);
    q.exec();
}

// ============================================================================
// 分类 CRUD
// ============================================================================
int DatabaseManager::addCategory(const QString& name, int parentId)
{
    QSqlQuery q(*m_db);
    q.prepare("INSERT INTO categories (name, parent_id) VALUES (?,?)");
    q.addBindValue(name);
    q.addBindValue(parentId);
    if (!q.exec()) {
        qWarning() << "[DB] addCategory 失败:" << q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateCategory(int id, const QString& name, int parentId)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE categories SET name=?, parent_id=? WHERE id=?");
    q.addBindValue(name);
    q.addBindValue(parentId);
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::deleteCategory(int id)
{
    // 递归 CTE 收集所有子孙分类 id（SQLite 3.8.3+，Qt 自带满足）
    QSqlQuery q(*m_db);
    q.exec("WITH RECURSIVE sub(id) AS ("
           "SELECT id FROM categories WHERE id=" + QString::number(id) +
           " UNION ALL SELECT c.id FROM categories c JOIN sub s ON c.parent_id=s.id"
           ") SELECT id FROM sub");
    QVector<int> all;
    while (q.next())
        all.append(q.value(0).toInt());

    // 该分类及其子孙分类下的笔记 → 未分类
    QSqlQuery q2(*m_db);
    for (int cid : all) {
        q2.prepare("UPDATE notes SET category_id=0 WHERE category_id=?");
        q2.addBindValue(cid);
        q2.exec();
    }
    // 删除分类
    QSqlQuery q3(*m_db);
    for (int cid : all) {
        q3.prepare("DELETE FROM categories WHERE id=?");
        q3.addBindValue(cid);
        q3.exec();
    }
    return true;
}

QVector<Category> DatabaseManager::allCategories() const
{
    QVector<Category> list;
    QSqlQuery q(*m_db);
    q.exec("SELECT id,name,parent_id,sort_order FROM categories ORDER BY sort_order, id");
    while (q.next()) {
        Category c;
        c.id        = q.value(0).toInt();
        c.name      = q.value(1).toString();
        c.parentId  = q.value(2).toInt();
        c.sortOrder = q.value(3).toInt();
        list.append(c);
    }
    return list;
}

QString DatabaseManager::categoryName(int id) const
{
    if (id <= 0) return QString();
    QSqlQuery q(*m_db);
    q.prepare("SELECT name FROM categories WHERE id=?");
    q.addBindValue(id);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return QString();
}

// ============================================================================
// 笔记 CRUD
// ============================================================================
int DatabaseManager::addNote(const Note& note)
{
    QSqlQuery q(*m_db);
    q.prepare("INSERT INTO notes (title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at) "
              "VALUES (?,?,?,?,?,?,?,?)");
    q.addBindValue(note.title);
    q.addBindValue(note.content);
    q.addBindValue(note.categoryId);
    q.addBindValue(note.isFavorite ? 1 : 0);
    q.addBindValue(note.isDeleted ? 1 : 0);
    q.addBindValue(note.studyStatus);
    QString ts = QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss");
    q.addBindValue(note.createdAt.isEmpty() ? ts : note.createdAt);
    q.addBindValue(note.updatedAt.isEmpty() ? ts : note.updatedAt);
    if (!q.exec()) {
        qWarning() << "[DB] addNote 失败:" << q.lastError().text();
        return -1;
    }
    return q.lastInsertId().toInt();
}

bool DatabaseManager::updateNote(const Note& note)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE notes SET title=?,content=?,category_id=?,is_favorite=?,is_deleted=?,updated_at=? WHERE id=?");
    q.addBindValue(note.title);
    q.addBindValue(note.content);
    q.addBindValue(note.categoryId);
    q.addBindValue(note.isFavorite ? 1 : 0);
    q.addBindValue(note.isDeleted ? 1 : 0);
    q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    q.addBindValue(note.id);
    return q.exec();
}

// 只改分类（笔记重新归类；不碰内容，避免覆盖编辑器里未保存的正文）
bool DatabaseManager::setNoteCategory(int noteId, int categoryId)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE notes SET category_id=?, updated_at=? WHERE id=?");
    q.addBindValue(categoryId < 0 ? 0 : categoryId);
    q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    q.addBindValue(noteId);
    if (!q.exec()) {
        qWarning() << "[DB] setNoteCategory 失败:" << q.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::deleteNote(int id)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE notes SET is_deleted=1, updated_at=? WHERE id=?");
    q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::restoreNote(int id)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE notes SET is_deleted=0 WHERE id=?");
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::purgeNote(int id)
{
    QSqlQuery q(*m_db);
    q.prepare("DELETE FROM note_tags WHERE note_id=?");
    q.addBindValue(id);
    q.exec();
    q.prepare("DELETE FROM notes WHERE id=?");
    q.addBindValue(id);
    return q.exec();
}

bool DatabaseManager::purgeAllDeleted()
{
    QSqlQuery q(*m_db);
    q.exec("DELETE FROM note_tags WHERE note_id IN (SELECT id FROM notes WHERE is_deleted=1)");
    q.exec("DELETE FROM notes WHERE is_deleted=1");
    return true;
}

QVector<Note> DatabaseManager::notesByCategory(int categoryId, bool includeDeleted) const
{
    QVector<Note> list;
    QSqlQuery q(*m_db);
    q.prepare("SELECT id,title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at "
              "FROM notes WHERE category_id=? AND is_deleted=? ORDER BY updated_at DESC");
    q.addBindValue(categoryId);
    q.addBindValue(includeDeleted ? 1 : 0);
    if (q.exec()) {
        while (q.next()) {
            QVariantMap m;
            m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
            m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
            m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
            list.append(rowToNote(m));
        }
    }
    return list;
}

QVector<Note> DatabaseManager::notesInRecycleBin() const
{
    QVector<Note> list;
    QSqlQuery q(*m_db);
    q.exec("SELECT id,title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at "
           "FROM notes WHERE is_deleted=1 ORDER BY updated_at DESC");
    while (q.next()) {
        QVariantMap m;
        m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
        m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
        m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
        list.append(rowToNote(m));
    }
    return list;
}

QVector<Note> DatabaseManager::favoriteNotes() const
{
    QVector<Note> list;
    QSqlQuery q(*m_db);
    q.exec("SELECT id,title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at "
           "FROM notes WHERE is_favorite=1 AND is_deleted=0 ORDER BY updated_at DESC");
    while (q.next()) {
        QVariantMap m;
        m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
        m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
        m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
        list.append(rowToNote(m));
    }
    return list;
}

QVector<Note> DatabaseManager::allNotes() const
{
    QVector<Note> list;
    QSqlQuery q(*m_db);
    q.exec("SELECT id,title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at "
           "FROM notes WHERE is_deleted=0 ORDER BY updated_at DESC");
    while (q.next()) {
        QVariantMap m;
        m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
        m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
        m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
        list.append(rowToNote(m));
    }
    return list;
}

Note DatabaseManager::noteById(int id) const
{
    Note n;
    QSqlQuery q(*m_db);
    q.prepare("SELECT id,title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at "
              "FROM notes WHERE id=?");
    q.addBindValue(id);
    if (q.exec() && q.next()) {
        QVariantMap m;
        m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
        m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
        m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
        n = rowToNote(m);
    }
    return n;
}

int DatabaseManager::countNotesInCategory(int categoryId) const
{
    QSqlQuery q(*m_db);
    q.prepare("SELECT COUNT(*) FROM notes WHERE category_id=? AND is_deleted=0");
    q.addBindValue(categoryId);
    if (q.exec() && q.next())
        return q.value(0).toInt();
    return 0;
}

// ============================================================================
// 学习进度
// ============================================================================
bool DatabaseManager::setNoteStudyStatus(int noteId, int status)
{
    QSqlQuery q(*m_db);
    q.prepare("UPDATE notes SET study_status=?, updated_at=? WHERE id=?");
    q.addBindValue(status);
    q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    q.addBindValue(noteId);
    return q.exec();
}

QMap<int, int> DatabaseManager::studyStatusCounts() const
{
    QMap<int, int> counts;
    QSqlQuery q(*m_db);
    q.exec("SELECT study_status, COUNT(*) FROM notes WHERE is_deleted=0 GROUP BY study_status");
    while (q.next())
        counts[q.value(0).toInt()] = q.value(1).toInt();
    return counts;
}

QVector<QPair<QString, QVector<int>>> DatabaseManager::categoryStudyStats() const
{
    // 返回：分类名 → {总数, 已掌握, 学习中, 待复习, 未学}
    QVector<QPair<QString, QVector<int>>> result;
    QSqlQuery q(*m_db);
    q.exec("SELECT n.category_id, c.name, n.study_status, COUNT(*) "
           "FROM notes n LEFT JOIN categories c ON n.category_id = c.id "
           "WHERE n.is_deleted=0 GROUP BY n.category_id, n.study_status "
           "ORDER BY c.sort_order, c.id");
    QMap<int, QVector<int>> byCat;      // categoryId → [total, mastered, learning, review, unstarted]
    QMap<int, QString> names;
    while (q.next()) {
        int cid = q.value(0).toInt();
        QString catName = q.value(1).toString();
        int status = q.value(2).toInt();
        int count  = q.value(3).toInt();
        if (!byCat.contains(cid)) {
            byCat[cid] = QVector<int>{0, 0, 0, 0, 0};
            names[cid] = catName.isEmpty() ? QStringLiteral("未分类") : catName;
        }
        QVector<int>& v = byCat[cid];
        v[0] += count;
        if (status == StudyStatus::Mastered)      v[1] += count;
        else if (status == StudyStatus::Learning) v[2] += count;
        else if (status == StudyStatus::Review)   v[3] += count;
        else                                      v[4] += count;
    }
    for (auto it = byCat.cbegin(); it != byCat.cend(); ++it)
        result.append(qMakePair(names[it.key()], it.value()));
    return result;
}

// ============================================================================
// 标签
// ============================================================================
bool DatabaseManager::addTagToNote(int noteId, const QString& tagName)
{
    QString name = tagName.trimmed();
    if (name.isEmpty()) return false;

    // 获取或创建 tag
    int tagId = -1;
    QSqlQuery q(*m_db);
    q.prepare("SELECT id FROM tags WHERE name=?");
    q.addBindValue(name);
    if (q.exec() && q.next()) {
        tagId = q.value(0).toInt();
    } else {
        q.prepare("INSERT INTO tags (name) VALUES (?)");
        q.addBindValue(name);
        if (!q.exec()) return false;
        tagId = q.lastInsertId().toInt();
    }
    // 关联
    q.prepare("INSERT OR IGNORE INTO note_tags (note_id, tag_id) VALUES (?,?)");
    q.addBindValue(noteId);
    q.addBindValue(tagId);
    return q.exec();
}

bool DatabaseManager::removeTagFromNote(int noteId, const QString& tagName)
{
    QSqlQuery q(*m_db);
    q.prepare("DELETE FROM note_tags WHERE note_id=? AND tag_id IN (SELECT id FROM tags WHERE name=?)");
    q.addBindValue(noteId);
    q.addBindValue(tagName);
    return q.exec();
}

QStringList DatabaseManager::tagsOfNote(int noteId) const
{
    QStringList list;
    QSqlQuery q(*m_db);
    q.prepare("SELECT t.name FROM tags t JOIN note_tags nt ON t.id=nt.tag_id "
              "WHERE nt.note_id=? ORDER BY t.name");
    q.addBindValue(noteId);
    if (q.exec()) {
        while (q.next())
            list.append(q.value(0).toString());
    }
    return list;
}

QStringList DatabaseManager::allTags() const
{
    QStringList list;
    QSqlQuery q(*m_db);
    q.exec("SELECT name FROM tags ORDER BY name");
    while (q.next())
        list.append(q.value(0).toString());
    return list;
}

QVector<Note> DatabaseManager::notesByTag(const QString& tagName) const
{
    QVector<Note> list;
    QSqlQuery q(*m_db);
    q.prepare("SELECT n.id,n.title,n.content,n.category_id,n.is_favorite,n.is_deleted,n.study_status,n.created_at,n.updated_at "
              "FROM notes n JOIN note_tags nt ON n.id=nt.note_id "
              "JOIN tags t ON t.id=nt.tag_id "
              "WHERE t.name=? AND n.is_deleted=0 ORDER BY n.updated_at DESC");
    q.addBindValue(tagName);
    if (q.exec()) {
        while (q.next()) {
            QVariantMap m;
            m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
            m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
            m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
            list.append(rowToNote(m));
        }
    }
    return list;
}

// ============================================================================
// 设置
// ============================================================================
QString DatabaseManager::getSetting(const QString& key, const QString& def) const
{
    QSqlQuery q(*m_db);
    q.prepare("SELECT value FROM settings WHERE key=?");
    q.addBindValue(key);
    if (q.exec() && q.next())
        return q.value(0).toString();
    return def;
}

void DatabaseManager::setSetting(const QString& key, const QString& value)
{
    QSqlQuery q(*m_db);
    q.prepare("INSERT OR REPLACE INTO settings (key,value) VALUES (?,?)");
    q.addBindValue(key);
    q.addBindValue(value);
    q.exec();
}

// ============================================================================
// 全文搜索
// ============================================================================
QVector<Note> DatabaseManager::search(const QString& keyword) const
{
    QVector<Note> list;
    QString kw = keyword.trimmed();
    if (kw.isEmpty()) return list;

    QSqlQuery q(*m_db);
    q.prepare("SELECT id,title,content,category_id,is_favorite,is_deleted,study_status,created_at,updated_at "
              "FROM notes WHERE is_deleted=0 AND (title LIKE ? OR content LIKE ?) "
              "ORDER BY updated_at DESC");
    QString like = "%" + kw + "%";
    q.addBindValue(like);
    q.addBindValue(like);
    if (q.exec()) {
        while (q.next()) {
            QVariantMap m;
            m["id"]=q.value(0); m["title"]=q.value(1); m["content"]=q.value(2);
            m["category_id"]=q.value(3); m["is_favorite"]=q.value(4); m["is_deleted"]=q.value(5);
            m["study_status"]=q.value(6); m["created_at"]=q.value(7); m["updated_at"]=q.value(8);
            list.append(rowToNote(m));
        }
    }
    return list;
}

// ============================================================================
// AI 对话历史
// ============================================================================
bool DatabaseManager::addAiMessage(const QString& role, const QString& content)
{
    if (content.trimmed().isEmpty()) return false;
    QSqlQuery q(*m_db);
    q.prepare("INSERT INTO ai_messages (role, content, created_at) VALUES (?,?,?)");
    q.addBindValue(role == QStringLiteral("user") ? QStringLiteral("user") : QStringLiteral("assistant"));
    q.addBindValue(content);
    q.addBindValue(QDateTime::currentDateTime().toString("yyyy-MM-dd HH:mm:ss"));
    return q.exec();
}

QVector<DatabaseManager::AiMessage> DatabaseManager::aiHistory(int limit) const
{
    QVector<AiMessage> list;
    QSqlQuery q(*m_db);
    q.prepare("SELECT role, content, created_at FROM ai_messages ORDER BY id DESC LIMIT ?");
    q.addBindValue(limit);
    if (q.exec()) {
        while (q.next()) {
            AiMessage m;
            m.role = q.value(0).toString();
            m.content = q.value(1).toString();
            m.time = q.value(2).toString();
            list.append(m);
        }
    }
    // 倒序查询 → 翻转成正序展示（旧 → 新）
    std::reverse(list.begin(), list.end());
    return list;
}

void DatabaseManager::clearAiHistory()
{
    QSqlQuery q(*m_db);
    q.exec("DELETE FROM ai_messages");
}

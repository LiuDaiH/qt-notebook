#include "NameGenerator.h"
#include "DatabaseManager.h"

#include <QDateTime>
#include <QStringList>

// ============================================================================
// 内部：替换单个变量
// ============================================================================
namespace {

QString replaceVars(QString templ, const QString& title, const QString& categoryName,
                    int categoryId, const QString& prefix, const QString& suffix,
                    bool usePlaceholderForSeq)
{
    const QDateTime now = QDateTime::currentDateTime();

    QString dateStr = now.toString("yyyy-MM-dd");
    QString timeStr = now.toString("HH-mm-ss");
    QString yy      = now.toString("yy");
    QString mm      = now.toString("MM");
    QString dd      = now.toString("dd");

    // {seq}：同分类下笔记数 + 1，补零 3 位；预览时用占位
    QString seq;
    if (usePlaceholderForSeq) {
        seq = QStringLiteral("{seq}");
    } else {
        int count = DatabaseManager::instance().countNotesInCategory(categoryId);
        seq = QString::asprintf("%03d", count + 1);
    }

    QString catName = categoryName.isEmpty() ? QStringLiteral("未分类") : categoryName;
    QString titlePart = title.trimmed();
    if (titlePart.isEmpty())
        titlePart = QStringLiteral("新笔记");

    // 逐个替换（先长后短，避免 {yy} 误伤 {yyyy} 之类）
    templ.replace("{date}", dateStr);
    templ.replace("{time}", timeStr);
    templ.replace("{category}", catName);
    templ.replace("{title}", titlePart);
    templ.replace("{seq}", seq);
    templ.replace("{prefix}", prefix);
    templ.replace("{suffix}", suffix);
    templ.replace("{yy}", yy);
    templ.replace("{mm}", mm);
    templ.replace("{dd}", dd);

    // 清理残留的 {}（未识别变量）与非法文件名字符
    templ.replace(QRegExp("\\{[^}]*\\}"), QString());
    templ.replace(QRegExp("[\\\\/:*?\"<>|]"), "_");
    templ = templ.trimmed();
    if (templ.isEmpty())
        templ = dateStr + "_" + titlePart;
    return templ;
}

} // namespace

// ============================================================================
QString NameGenerator::generate(const QString& templateStr,
                                const QString& title,
                                const QString& categoryName,
                                int categoryId,
                                const QString& prefix,
                                const QString& suffix)
{
    QString t = templateStr.trimmed();
    if (t.isEmpty())
        t = QStringLiteral("{date}_{title}");
    return replaceVars(t, title, categoryName, categoryId, prefix, suffix, false);
}

QString NameGenerator::preview(const QString& templateStr,
                               const QString& title,
                               const QString& categoryName,
                               int categoryId,
                               const QString& prefix,
                               const QString& suffix)
{
    QString t = templateStr.trimmed();
    if (t.isEmpty())
        t = QStringLiteral("{date}_{title}");
    return replaceVars(t, title, categoryName, categoryId, prefix, suffix, true);
}

QString NameGenerator::helpText()
{
    return QStringLiteral(
        "可用变量：\n"
        "  {date}     日期 → 2026-08-16\n"
        "  {time}     时间 → 14-30-05\n"
        "  {yy}/{mm}/{dd}  年/月/日（两位）\n"
        "  {category} 分类名\n"
        "  {title}    笔记标题\n"
        "  {seq}      序号（同分类内自动递增，如 001）\n"
        "  {prefix}   自定义前缀\n"
        "  {suffix}   自定义后缀\n"
        "\n示例：\n"
        "  {date}_{title}            → 2026-08-16_DQN笔记\n"
        "  {category}_{date}_{seq}   → RL_2026-08-16_001\n"
        "  {prefix}_{yy}{mm}{dd}_{title}");
}

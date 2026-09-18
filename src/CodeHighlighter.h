#pragma once

#include <QSyntaxHighlighter>
#include <QHash>
#include <QVector>
#include <QTextCharFormat>
#include <QTextBlock>
#include <QTextFormat>
#include <QRegExp>

class QTextDocument;

// ============================================================================
// 代码块自定义属性键（与 NoteEditor 共用）
//   InCode: 块是否属于代码块卡片
//   Lang:   代码块语言（Python/C++/C/Java/JavaScript/Shell/SQL/JSON/其他）
// ============================================================================
static const int kCodeBlockProp = QTextFormat::UserProperty + 1;
static const int kLangProp      = QTextFormat::UserProperty + 2;

// ============================================================================
// CodeHighlighter - 代码块语法高亮（One Dark 配色，适配深色代码块背景）
// 只对标记了 kCodeBlockProp 的块应用高亮，正文不受影响
// ============================================================================
class CodeHighlighter : public QSyntaxHighlighter
{
    Q_OBJECT
public:
    explicit CodeHighlighter(QTextDocument* parent = nullptr);

protected:
    void highlightBlock(const QString& text) override;

private:
    struct Rule {
        QRegExp      pattern;
        QTextCharFormat format;
    };
    struct RuleSet {
        QString          blockCommentStart;   // 多行注释起始，空表示无
        QString          blockCommentEnd;
        QTextCharFormat  commentFormat;
        QVector<Rule>    rules;
    };

    const RuleSet& ruleSet(const QString& lang, bool darkBg) const;
    RuleSet buildPython(bool darkBg) const;
    RuleSet buildCppLike(const QStringList& keywords, bool darkBg) const;
    RuleSet buildShell(bool darkBg) const;
    RuleSet buildSql(bool darkBg) const;
    RuleSet buildJson(bool darkBg) const;
    RuleSet buildGeneric(bool darkBg) const;

    // 双配色：darkBg=true（深色背景）用亮色系；false（浅色背景）用深色系
    QTextCharFormat keywordFmt(bool darkBg) const;   // 紫
    QTextCharFormat stringFmt(bool darkBg) const;    // 绿
    QTextCharFormat numberFmt(bool darkBg) const;    // 橙
    QTextCharFormat commentFmt(bool darkBg) const;   // 灰
    QTextCharFormat funcFmt(bool darkBg) const;      // 蓝

    mutable QHash<QString, RuleSet> m_cache;         // 键 = "lang|darkBg"
};

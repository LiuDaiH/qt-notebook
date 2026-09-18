#include "CodeHighlighter.h"

// ============================================================================
// 双配色方案
//   darkBg=true  → 深色背景（如 #282c34），用亮色系文字
//   darkBg=false → 浅色背景（用户自定义），用深色系文字
// ============================================================================
QTextCharFormat CodeHighlighter::keywordFmt(bool darkBg) const
{
    QTextCharFormat f;
    f.setForeground(darkBg ? QColor("#d19ef0") : QColor("#6f42c1"));
    return f;
}

QTextCharFormat CodeHighlighter::stringFmt(bool darkBg) const
{
    QTextCharFormat f;
    f.setForeground(darkBg ? QColor("#8fd18b") : QColor("#1a7f37"));
    return f;
}

QTextCharFormat CodeHighlighter::numberFmt(bool darkBg) const
{
    QTextCharFormat f;
    f.setForeground(darkBg ? QColor("#e8a76b") : QColor("#a85a00"));
    return f;
}

QTextCharFormat CodeHighlighter::commentFmt(bool darkBg) const
{
    QTextCharFormat f;
    f.setForeground(darkBg ? QColor("#9aa0aa") : QColor("#57606a"));
    f.setFontItalic(true);
    return f;
}

QTextCharFormat CodeHighlighter::funcFmt(bool darkBg) const
{
    QTextCharFormat f;
    f.setForeground(darkBg ? QColor("#7db9f0") : QColor("#0550ae"));
    return f;
}

// ============================================================================
// 规则构建
// ============================================================================
CodeHighlighter::RuleSet CodeHighlighter::buildPython(bool darkBg) const
{
    RuleSet rs;
    rs.blockCommentStart.clear();
    rs.commentFormat = commentFmt(darkBg);

    const QStringList keywords = {
        "and", "as", "assert", "async", "await", "break", "class", "continue",
        "def", "del", "elif", "else", "except", "finally", "for", "from",
        "global", "if", "import", "in", "is", "lambda", "nonlocal", "not",
        "or", "pass", "raise", "return", "try", "while", "with", "yield",
        "True", "False", "None", "self"
    };
    rs.rules.append({QRegExp(QStringLiteral("\\b(%1)\\b").arg(keywords.join('|'))), keywordFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"|'[^'\\\\]*(\\\\.[^'\\\\]*)*'")), stringFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("#[^\\n]*")), commentFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b0[xX][0-9a-fA-F]+\\b|\\b\\d+\\.?\\d*(e[+-]?\\d+)?\\b")), numberFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_]*(?=\\()")), funcFmt(darkBg)});
    return rs;
}

CodeHighlighter::RuleSet CodeHighlighter::buildCppLike(const QStringList& keywords, bool darkBg) const
{
    RuleSet rs;
    rs.blockCommentStart = QStringLiteral("/*");
    rs.blockCommentEnd   = QStringLiteral("*/");
    rs.commentFormat     = commentFmt(darkBg);

    rs.rules.append({QRegExp(QStringLiteral("\\b(%1)\\b").arg(keywords.join('|'))), keywordFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"|'[^'\\\\]*(\\\\.[^'\\\\]*)*'")), stringFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("//[^\\n]*")), commentFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b0[xX][0-9a-fA-F]+\\b|\\b\\d+\\.?\\d*(e[+-]?\\d+)?\\b")), numberFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b[A-Za-z_][A-Za-z0-9_]*(?=\\()")), funcFmt(darkBg)});
    return rs;
}

CodeHighlighter::RuleSet CodeHighlighter::buildShell(bool darkBg) const
{
    RuleSet rs;
    rs.blockCommentStart.clear();
    rs.commentFormat = commentFmt(darkBg);

    const QStringList keywords = {
        "if", "then", "else", "elif", "fi", "for", "while", "do", "done",
        "case", "esac", "function", "return", "local", "export", "echo",
        "read", "set", "unset", "shift", "source", "exit", "true", "false",
        "in", "select", "until", "break", "continue"
    };
    rs.rules.append({QRegExp(QStringLiteral("\\b(%1)\\b").arg(keywords.join('|'))), keywordFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"|'[^'\\\\]*'")), stringFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("#[^\\n]*")), commentFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b\\d+\\.?\\d*\\b")), numberFmt(darkBg)});
    return rs;
}

CodeHighlighter::RuleSet CodeHighlighter::buildSql(bool darkBg) const
{
    RuleSet rs;
    rs.blockCommentStart.clear();
    rs.commentFormat = commentFmt(darkBg);

    const QStringList keywords = {
        "SELECT", "FROM", "WHERE", "INSERT", "INTO", "VALUES", "UPDATE",
        "SET", "DELETE", "CREATE", "TABLE", "ALTER", "DROP", "INDEX",
        "VIEW", "JOIN", "INNER", "LEFT", "RIGHT", "OUTER", "ON", "AS",
        "AND", "OR", "NOT", "NULL", "PRIMARY", "KEY", "FOREIGN", "REFERENCES",
        "GROUP", "BY", "ORDER", "HAVING", "LIMIT", "OFFSET", "UNION",
        "DISTINCT", "COUNT", "SUM", "AVG", "MIN", "MAX", "CASE", "WHEN",
        "THEN", "ELSE", "END", "BETWEEN", "LIKE", "IN", "IS"
    };
    rs.rules.append({QRegExp(QStringLiteral("\\b(%1)\\b").arg(keywords.join('|')), Qt::CaseInsensitive), keywordFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\"[^\"]*\"|'[^']*'")), stringFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("--[^\\n]*")), commentFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b\\d+\\.?\\d*\\b")), numberFmt(darkBg)});
    return rs;
}

CodeHighlighter::RuleSet CodeHighlighter::buildJson(bool darkBg) const
{
    RuleSet rs;
    rs.blockCommentStart.clear();
    rs.commentFormat = commentFmt(darkBg);

    rs.rules.append({QRegExp(QStringLiteral("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"")), stringFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b(true|false|null)\\b")), keywordFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b-?\\d+\\.?\\d*(e[+-]?\\d+)?\\b")), numberFmt(darkBg)});
    return rs;
}

CodeHighlighter::RuleSet CodeHighlighter::buildGeneric(bool darkBg) const
{
    RuleSet rs;
    rs.blockCommentStart.clear();
    rs.commentFormat = commentFmt(darkBg);

    rs.rules.append({QRegExp(QStringLiteral("\"[^\"\\\\]*(\\\\.[^\"\\\\]*)*\"|'[^'\\\\]*(\\\\.[^'\\\\]*)*'")), stringFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("(//|#)[^\\n]*")), commentFmt(darkBg)});
    rs.rules.append({QRegExp(QStringLiteral("\\b\\d+\\.?\\d*\\b")), numberFmt(darkBg)});
    return rs;
}

// ============================================================================
// 按语言 + 背景深浅取规则（带缓存）
// ============================================================================
const CodeHighlighter::RuleSet& CodeHighlighter::ruleSet(const QString& lang, bool darkBg) const
{
    const QString key = lang + QStringLiteral("|") + (darkBg ? QStringLiteral("1") : QStringLiteral("0"));
    auto it = m_cache.constFind(key);
    if (it != m_cache.constEnd())
        return it.value();

    RuleSet rs;
    if (lang == QStringLiteral("Python"))
        rs = buildPython(darkBg);
    else if (lang == QStringLiteral("C++") || lang == QStringLiteral("C"))
        rs = buildCppLike(lang == QStringLiteral("C")
            ? QStringList{"auto","break","case","char","const","continue","default","do","double","else","enum","extern","float","for","goto","if","int","long","register","return","short","signed","sizeof","static","struct","switch","typedef","union","unsigned","void","volatile","while"}
            : QStringList{"alignas","alignof","and","asm","auto","bool","break","case","catch","char","char16_t","char32_t","class","compl","const","constexpr","const_cast","continue","decltype","default","delete","do","double","dynamic_cast","else","enum","explicit","export","extern","false","float","for","friend","goto","if","inline","int","long","mutable","namespace","new","noexcept","not","nullptr","operator","or","private","protected","public","register","reinterpret_cast","return","short","signed","sizeof","static","static_assert","static_cast","struct","switch","template","this","thread_local","throw","true","try","typedef","typeid","typename","union","unsigned","using","virtual","void","volatile","wchar_t","while"}, darkBg);
    else if (lang == QStringLiteral("Java"))
        rs = buildCppLike({"abstract","assert","boolean","break","byte","case","catch","char","class","const","continue","default","do","double","else","enum","extends","final","finally","float","for","goto","if","implements","import","instanceof","int","interface","long","native","new","package","private","protected","public","return","short","static","strictfp","super","switch","synchronized","this","throw","throws","transient","try","void","volatile","while","true","false","null"}, darkBg);
    else if (lang == QStringLiteral("JavaScript"))
        rs = buildCppLike({"var","let","const","function","return","if","else","for","while","do","switch","case","break","continue","new","typeof","instanceof","class","extends","super","this","null","undefined","true","false","try","catch","finally","throw","delete","in","of","yield","async","await"}, darkBg);
    else if (lang == QStringLiteral("Shell"))
        rs = buildShell(darkBg);
    else if (lang == QStringLiteral("SQL"))
        rs = buildSql(darkBg);
    else if (lang == QStringLiteral("JSON"))
        rs = buildJson(darkBg);
    else
        rs = buildGeneric(darkBg);

    m_cache.insert(key, rs);
    return m_cache[key];
}

// ============================================================================
// 高亮主逻辑
// ============================================================================
CodeHighlighter::CodeHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent)
{
}

void CodeHighlighter::highlightBlock(const QString& text)
{
    // 只高亮代码块内的文本
    if (!currentBlock().blockFormat().hasProperty(kCodeBlockProp)) {
        setCurrentBlockState(0);
        return;
    }

    // 根据块背景亮度选择配色：背景深 → 亮色文字；背景浅 → 深色文字
    bool darkBg = true;
    QColor bg = currentBlock().blockFormat().background().color();
    if (bg.isValid())
        darkBg = bg.lightness() < 128;

    // 先给整块设置默认文字色（显示层修复：老代码块里保存的深色文字也会变成浅色，
    // 不修改文档数据，重新渲染时自动纠正）
    QTextCharFormat defFmt;
    defFmt.setForeground(darkBg ? QColor("#ececec") : QColor("#24292f"));
    setFormat(0, text.length(), defFmt);

    const QString lang = currentBlock().blockFormat().stringProperty(kLangProp);
    const RuleSet& rs  = ruleSet(lang, darkBg);

    // ---- 1. 单行规则（关键字 / 字符串 / 数字 / 单行注释 / 函数）----
    for (const Rule& r : rs.rules) {
        QRegExp rx(r.pattern);
        int idx = rx.indexIn(text);
        while (idx >= 0) {
            int len = rx.matchedLength();
            if (len > 0)
                setFormat(idx, len, r.format);
            idx = rx.indexIn(text, idx + (len > 0 ? len : 1));
        }
    }

    // ---- 2. 多行块注释（C 系语言），后应用以覆盖单行规则 ----
    if (rs.blockCommentStart.isEmpty()) {
        setCurrentBlockState(0);
        return;
    }

    const int InComment = 1;
    int state = previousBlockState();
    int start = 0;
    while (start < text.length()) {
        if (state == InComment) {
            int end = text.indexOf(rs.blockCommentEnd, start);
            if (end < 0) {
                setFormat(start, text.length() - start, rs.commentFormat);
                setCurrentBlockState(InComment);
                return;
            }
            int len = end - start + rs.blockCommentEnd.length();
            setFormat(start, len, rs.commentFormat);
            start = end + rs.blockCommentEnd.length();
            state = 0;
        } else {
            int pos = text.indexOf(rs.blockCommentStart, start);
            if (pos < 0)
                break;
            int end = text.indexOf(rs.blockCommentEnd, pos + rs.blockCommentStart.length());
            if (end < 0) {
                setFormat(pos, text.length() - pos, rs.commentFormat);
                setCurrentBlockState(InComment);
                return;
            }
            int len = end - pos + rs.blockCommentEnd.length();
            setFormat(pos, len, rs.commentFormat);
            start = end + rs.blockCommentEnd.length();
        }
    }
    setCurrentBlockState(0);
}

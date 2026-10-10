#include "RichCardUtils.h"

#include <QTextEdit>
#include <QTextCursor>
#include <QTextTable>
#include <QTextBlockFormat>
#include <QTextCharFormat>
#include <QTextTableFormat>
#include <QTimer>
#include <QColor>

#include "CodeHighlighter.h"   // kCodeBlockProp / kLangProp

namespace RichCardUtils
{

// ----------------------------------------------------------------------------
// 代码块卡片（与主编辑器完全一致的深色 VS Code 风格卡片）
// ----------------------------------------------------------------------------
void insertCodeCard(QTextEdit* ed, const QString& lang)
{
    if (!ed)
        return;

    const QColor codeBg(38, 42, 50);        // 深灰底（固定深色卡片）
    const QColor border(74, 82, 98);        // 深蓝灰边框
    const QColor fg(240, 240, 240);         // 浅色文字（深底必浅字）
    const QColor tagColor(168, 178, 190);   // 语言标签

    QTextCursor cursor = ed->textCursor();
    cursor.beginEditBlock();

    QTextTableFormat tf;
    tf.setBorder(1);
    tf.setBorderBrush(border);
    tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    tf.setCellPadding(10);
    tf.setCellSpacing(0);
    tf.setLeftMargin(6);
    tf.setRightMargin(6);
    tf.setWidth(QTextLength(QTextLength::PercentageLength, 98));
    QTextTable* table = cursor.insertTable(1, 1, tf);

    QTextCursor codeCursor;      // 卡片内待输入的落点
    if (table) {
        QTextTableCell cell = table->cellAt(0, 0);
        QTextCharFormat cf = cell.format();
        cf.setBackground(codeBg);
        cell.setFormat(cf);

        QTextCursor cc = cell.firstCursorPosition();
        // 单元格内首块：代码块属性 + 语言（供语法高亮/识别/复制删除）
        QTextBlockFormat bf = cc.blockFormat();
        bf.setProperty(kCodeBlockProp, true);
        bf.setProperty(kLangProp, lang);
        bf.setLeftMargin(8);
        bf.setRightMargin(8);
        bf.setTopMargin(4);
        bf.setBottomMargin(4);
        cc.setBlockFormat(bf);

        // 语言标签行
        QTextCharFormat tagFmt;
        tagFmt.setForeground(tagColor);
        tagFmt.setFontItalic(true);
        tagFmt.setFontPointSize(9);
        tagFmt.setFontFamily(QStringLiteral("Microsoft YaHei"));
        QString commentMark = (lang == QStringLiteral("Python") || lang == QStringLiteral("Shell")
                               || lang == QStringLiteral("SQL"))
                                  ? QStringLiteral("#") : QStringLiteral("//");
        cc.insertText(QStringLiteral("%1 %2 代码块").arg(commentMark, lang), tagFmt);
        cc.insertBlock();   // 新块继承代码块属性
        codeCursor = cc;
    }

    cursor.endEditBlock();

    // ⚠️ 光标必须在 endEditBlock 之后设置，否则重排期间设光标会把视口甩回开头
    if (!codeCursor.isNull()) {
        ed->setTextCursor(codeCursor);
        // 代码输入格式：等宽字体 + 浅色（任何主题都清晰）
        QTextCharFormat codeFmt;
        codeFmt.setFontFamily(QStringLiteral("Consolas"));
        codeFmt.setFontPointSize(12);
        codeFmt.setForeground(fg);
        ed->setCurrentCharFormat(codeFmt);
        keepCursorVisible(ed);
    }
}

// ----------------------------------------------------------------------------
// 提示卡（info / warning / danger / success）
// ----------------------------------------------------------------------------
void insertCalloutCard(QTextEdit* ed, const QString& type, bool dark)
{
    if (!ed)
        return;

    struct CalloutInfo { QString title, icon; QColor bg, border, fg; };
    CalloutInfo info;
    if (type == "warning")
        info = {QStringLiteral("警告"), QStringLiteral("⚠️"),
                dark ? QColor(58, 44, 20) : QColor("#fff8e1"),
                dark ? QColor("#e0a83c") : QColor("#e0a83c"),
                dark ? QColor("#ffd27a") : QColor("#b26a00")};
    else if (type == "danger")
        info = {QStringLiteral("危险"), QStringLiteral("❌"),
                dark ? QColor(62, 32, 30) : QColor("#fdecea"),
                dark ? QColor("#e05d5a") : QColor("#e05d5a"),
                dark ? QColor("#ff9d9a") : QColor("#c5221f")};
    else if (type == "success")
        info = {QStringLiteral("要点"), QStringLiteral("✅"),
                dark ? QColor(30, 52, 36) : QColor("#e8f5e9"),
                dark ? QColor("#3fae62") : QColor("#3fae62"),
                dark ? QColor("#8ce0a8") : QColor("#1e8e3e")};
    else
        info = {QStringLiteral("提示"), QStringLiteral("💡"),
                dark ? QColor(28, 40, 60) : QColor("#e8f0fe"),
                dark ? QColor("#5b9cf5") : QColor("#5b9cf5"),
                dark ? QColor("#9cc4ff") : QColor("#1a73e8")};

    QTextCursor cursor = ed->textCursor();
    cursor.beginEditBlock();

    // 1x1 表格作为卡片容器：完整边框 + 内边距 + 背景色（多段内容也保持整体）
    QTextTableFormat tf;
    tf.setBorder(1);
    tf.setBorderBrush(info.border);
    tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
    tf.setCellPadding(12);
    tf.setCellSpacing(0);
    tf.setLeftMargin(6);
    tf.setRightMargin(6);
    tf.setWidth(QTextLength(QTextLength::PercentageLength, 98));
    QTextTable* table = cursor.insertTable(1, 1, tf);

    QTextCursor bodyCursor;
    if (table) {
        QTextTableCell cell = table->cellAt(0, 0);
        QTextCharFormat cf = cell.format();
        cf.setBackground(info.bg);
        cell.setFormat(cf);

        QTextCursor cc = cell.firstCursorPosition();
        // 标题行（图标 + 加粗标题）
        QTextCharFormat titleFmt;
        titleFmt.setForeground(info.fg);
        titleFmt.setFontWeight(QFont::Bold);
        titleFmt.setFontPointSize(12);
        titleFmt.setFontFamily(QStringLiteral("Microsoft YaHei"));
        cc.insertText(QStringLiteral("%1 %2").arg(info.icon, info.title), titleFmt);
        cc.insertBlock();
        // 正文恢复默认格式
        cc.setCharFormat(QTextCharFormat());
        bodyCursor = cc;
    }

    cursor.endEditBlock();

    if (!bodyCursor.isNull()) {
        ed->setTextCursor(bodyCursor);
        ed->setCurrentCharFormat(QTextCharFormat());
        keepCursorVisible(ed);
    }
}

// ----------------------------------------------------------------------------
// 表格卡片
// ----------------------------------------------------------------------------
void insertTableCard(QTextEdit* ed, int rows, int cols, bool dark)
{
    if (!ed || rows < 1 || cols < 1)
        return;

    QColor borderColor = dark ? QColor(72, 80, 102) : QColor(203, 208, 220);
    QColor headBg      = dark ? QColor(52, 60, 82)  : QColor(244, 246, 250);

    QTextCursor cursor = ed->textCursor();
    cursor.beginEditBlock();
    QTextTable* table = cursor.insertTable(rows, cols);
    if (table) {
        QTextTableFormat tf = table->format();
        tf.setBorderStyle(QTextFrameFormat::BorderStyle_Solid);
        tf.setBorder(1);
        tf.setBorderBrush(borderColor);
        tf.setCellPadding(8);
        tf.setCellSpacing(0);
        tf.setWidth(QTextLength(QTextLength::PercentageLength, 98));
        table->setFormat(tf);

        // 表头行：加粗 + 浅背景 + 居中
        for (int c = 0; c < cols; ++c) {
            QTextTableCell cell = table->cellAt(0, c);
            QTextCharFormat cf = cell.format();
            cf.setBackground(headBg);
            cell.setFormat(cf);
            QTextCursor cc = cell.firstCursorPosition();
            QTextCharFormat headFmt;
            headFmt.setFontWeight(QFont::Bold);
            cc.insertText(QStringLiteral("表头 %1").arg(c + 1), headFmt);
        }
    }
    cursor.endEditBlock();

    if (table && table->rows() > 1) {
        // 光标定位到第一个数据格
        ed->setTextCursor(table->cellAt(1, 0).firstCursorPosition());
        keepCursorVisible(ed);
    } else if (table) {
        ed->setTextCursor(table->cellAt(0, 0).firstCursorPosition());
        keepCursorVisible(ed);
    }
}

// ----------------------------------------------------------------------------
// 公式卡
// ----------------------------------------------------------------------------
void insertFormulaCard(QTextEdit* ed, bool dark)
{
    if (!ed)
        return;

    // 公式卡配色随主题（浅色：浅紫底深紫字；暗色：深紫底浅紫字）
    QColor bg  = dark ? QColor(40, 34, 66) : QColor("#f3efff");
    QColor fg  = dark ? QColor("#c3b5f5")  : QColor("#4a3f8f");

    QTextCursor cursor = ed->textCursor();
    cursor.beginEditBlock();

    QTextBlockFormat bf;
    bf.setAlignment(Qt::AlignHCenter);
    bf.setBackground(bg);
    bf.setLeftMargin(20);
    bf.setRightMargin(20);
    bf.setTopMargin(10);
    bf.setBottomMargin(10);
    cursor.mergeBlockFormat(bf);

    QTextCharFormat fmt;
    fmt.setFontFamily(QStringLiteral("Cambria Math"));
    fmt.setFontPointSize(14);
    fmt.setForeground(fg);
    cursor.insertText(QStringLiteral("  "), fmt);

    cursor.endEditBlock();

    ed->setTextCursor(cursor);
    keepCursorVisible(ed);
}

// ----------------------------------------------------------------------------
// 分割线（Qt 5.14 块格式没有边框 API → 用盒线字符 + 前景色）
// ----------------------------------------------------------------------------
void insertSeparator(QTextEdit* ed, const QColor& color)
{
    if (!ed)
        return;

    QTextCursor cursor = ed->textCursor();
    cursor.beginEditBlock();
    QTextCharFormat fmt;
    fmt.setForeground(color);
    fmt.setFontPointSize(8);
    fmt.setFontFamily(QStringLiteral("Microsoft YaHei"));
    cursor.insertText(QStringLiteral("──────────────────────────"), fmt);
    cursor.insertBlock();
    cursor.endEditBlock();

    keepCursorVisible(ed);
}

// ----------------------------------------------------------------------------
// 插入后保持视口位置
// ----------------------------------------------------------------------------
void keepCursorVisible(QTextEdit* ed)
{
    if (!ed)
        return;
    ed->ensureCursorVisible();
    // 重排在下一个事件循环才彻底完成，再校正一次（避免被夹回文档开头）
    QTimer::singleShot(0, ed, [ed]() {
        ed->ensureCursorVisible();
    });
}

}   // namespace RichCardUtils

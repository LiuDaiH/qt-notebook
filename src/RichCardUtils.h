#pragma once

#include <QString>

class QTextEdit;
class QColor;

// ============================================================================
// RichCardUtils - 富文本卡片插入工具（可作用于任意 QTextEdit）
//
// 主编辑器（NoteEditor）和批注窗口（AnnotationDialog）共用同一套卡片实现：
//   代码块卡片 / 提示卡 / 表格 / 公式卡 / 分割线
// 这样两处的视觉与行为完全一致（用户要求"批注里显示也和正文一样"）。
// ============================================================================
namespace RichCardUtils
{
// 代码块卡片：1x1 表格容器（深色卡 + 边框 + 语言标签行 + 等宽字体）
void insertCodeCard(QTextEdit* ed, const QString& lang);

// 提示卡 type: info / warning / danger / success（配色随亮暗主题）
void insertCalloutCard(QTextEdit* ed, const QString& type, bool dark);

// 表格卡片：表头行加粗 + 浅背景，光标落在第一个数据格
void insertTableCard(QTextEdit* ed, int rows, int cols, bool dark);

// 公式卡：当前段落转成居中 + 背景色块 + Cambria Math
void insertFormulaCard(QTextEdit* ed, bool dark);

// 分割线（盒线字符，颜色可指定）
void insertSeparator(QTextEdit* ed, const QColor& color);

// 插入卡片后调用：保证新卡片停在视野里
//   插入表格会触发全文重排，Qt 的滚动条可能被临时夹到 0（正文被甩回开头），
//   所以这里"立即 + 下一个事件循环"各校正一次。
void keepCursorVisible(QTextEdit* ed);
}

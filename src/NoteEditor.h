#pragma once

#include <QWidget>
#include <QTextCharFormat>
#include "CodeHighlighter.h"

class QTextEdit;
class QToolBar;
class QAction;
class QComboBox;
class QFontComboBox;
class QLabel;
class QLayout;
class QFrame;
class QVariantAnimation;
class AiAssistant;

// ============================================================================
// NoteEditor - 富文本编辑器组件
// 格式工具栏（两行） + 编辑区 + 底部信息栏（行/列/字数/保存状态）
// ============================================================================
class NoteEditor : public QWidget
{
    Q_OBJECT
public:
    explicit NoteEditor(QWidget* parent = nullptr);

    void setContent(const QString& html);
    QString content() const;
    void clear();
    bool isEmpty() const;
    bool isModified() const { return m_modified; }
    void setModified(bool m) { m_modified = m; }
    // 纯文本字数
    int wordCount() const;

    // 设置标题（显示在编辑器顶部，作为文件名）
    void setTitle(const QString& title);
    QString title() const;

    // 设置默认字体（新建文档的默认样式）
    void applyDefaultFont(const QFont& font);

    // 查找/替换
    void findText(const QString& text);

    // 保存状态标记（MainWindow 保存成功后调用）
    void markSaved();
    bool isDirty() const { return m_dirty; }

    // 供 MainWindow 调用的格式动作
    void setCodeBlock();      // 代码块（整体卡片 + 等宽字体 + 语言标签 + 自动缩进）
    void setNormalBlock();    // 恢复正文样式（退出代码块）
    void insertAnnotation();  // 批注卡片（琥珀色便利贴风：备注/补充说明/个人思考）
    void insertHorizontalLine();

    // 卡片类模块
    void insertCallout(const QString& type);   // 彩色提示卡片: info/warning/danger/success
    void insertTableCard();                    // 表格卡片
    void insertImageCard();                    // 图片卡片（base64 嵌入）
    void insertLinkCard();                     // 超链接卡片
    void insertFormulaCard();                  // 公式卡片（居中卡片）
    void insertSymbol(const QString& sym);     // 插入数学符号
    // WPS 式一次性格式（必须选中文字才生效，点击后不保持输入状态）
    void applyStrikeOut();                     // 删除线
    void applySuperscript();                   // 上标（可切换输入状态，公式友好）
    void applySubscript();                     // 下标（可切换输入状态，公式友好）
    QString copyCodeBlock();                   // 复制光标所在的整个代码块（返回复制内容）
    void deleteCodeBlock();                    // 删除光标所在的整个代码块
    void deleteTableCard();                    // 删除光标所在的整张卡片（表格）
    void updateAnnotationHref(const QString& oldHref, const QString& newHref);  // 更新批注内容
    QString getMultiLineInput(const QString& title, const QString& label,   // 自绘多行输入框
                              const QString& init = QString(), bool* ok = nullptr);
    void insertTableOfContents();                  // 插入目录（可勾选标题/手动添加）
    void jumpToPosition(int pos);                  // 跳转到文档指定位置（目录点击）

signals:
    void contentChanged();      // 内容被修改（用于自动保存）
    void cardInserted(const QString& type);   // 卡片插入: code/callout/table/image/link/formula
    void aiBusy();              // AI 请求中
    void aiDone();              // AI 回复完成

private slots:
    void onCurrentCharFormatChanged(const QTextCharFormat& fmt);
    void onCursorPositionChanged();
    void mergeFormatOnWordOrSelection(const QTextCharFormat& format);

private:
    void createToolBars();
    void createStatusBar();
    QLayout* statusLayout();
    void updateCursorPos();
    void updateWordCount();
    void onCountColorTick(const QVariant& color);
    void fontChanged(const QFont& f);
    void colorChanged(const QColor& c);
    void alignmentChanged(Qt::Alignment a);
    QString currentLang() const;
    bool isDarkTheme() const;                        // 当前主题是否为暗色
    QColor settingColor(const QString& key, const QString& def) const;  // 读颜色设置
    void resetInputFormat();                         // 重置光标输入格式（防止颜色/效果残留）
    void restoreCodeBlockProps();                    // 重开笔记时按语言标签行重建代码块属性

    // AI 助手
    void aiAction(const QString& action);
    QString aiTargetText() const;
    void showAiResult(const QString& title, const QString& result);

    QTextEdit*     m_editor   = nullptr;
    CodeHighlighter* m_highlighter = nullptr;   // 代码块语法高亮
    QToolBar*      m_formatBar = nullptr;   // 第一行：格式
    QToolBar*      m_moduleBar = nullptr;   // 第二行：卡片模块
    QFontComboBox* m_fontCmb  = nullptr;
    QComboBox*     m_sizeCmb  = nullptr;
    QComboBox*     m_langCmb  = nullptr;    // 代码块语言选择
    QAction*       m_superAct = nullptr;    // 上标（可切换输入状态）
    QAction*       m_subAct   = nullptr;    // 下标（可切换输入状态）
    AiAssistant*   m_ai       = nullptr;    // AI 助手
    QString        m_pendingTitle;          // 待展示的 AI 结果标题
    QString        m_title;
    bool           m_modified = false;
    bool           m_dirty    = false;      // 未保存标记
    QColor         m_textColor = Qt::black;

    // 底部信息栏
    QLabel*          m_saveLbl = nullptr;   // 保存状态
    QLabel*          m_posLbl  = nullptr;   // 行/列
    QLabel*          m_countLbl = nullptr;  // 字数（颜色过渡）
    QFrame*          m_wordBar = nullptr;   // 字数色彩条（随字数变色）
    QVariantAnimation* m_countAnim = nullptr;
    QColor           m_countColor;
    int              m_lastCount = -1;
};

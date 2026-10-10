#pragma once

#include <QDialog>

class QTextEdit;
class QToolBar;
class QPushButton;
class QLabel;
class QComboBox;
class CodeHighlighter;

// ============================================================================
// AnnotationDialog - 批注窗口（查看 / 编辑）
//
// 需求（2026-10-10）：
//   1. 内容多时能上下滚动浏览（旧版用 QLabel + adjustSize，超出屏幕就看不到了）
//   2. 批注里也能插卡片和代码块，显示效果与正文一致
//
// 内容存储：批注仍是正文里的 📝 链接，富文本 HTML 转义后存在 href 里——
//   annotation:rich:<percent-encoded html>   新格式（富文本）
//   annotation:<percent-encoded text>        旧格式（纯文本，向后兼容）
// ============================================================================
class AnnotationDialog : public QDialog
{
    Q_OBJECT
public:
    // content: 批注内容；rich: content 是否为 HTML；startInEdit: 打开即进入编辑态
    explicit AnnotationDialog(const QString& content, bool rich, bool startInEdit,
                              QWidget* parent = nullptr);

    bool wasEdited() const { return m_edited; }
    QString html() const;              // 保存后的富文本 HTML
    bool isEmpty() const;              // 没有任何内容（无文字也无卡片）

    // ---- 编码 / 解码（供 NoteEditor 读写 href）----
    static QString encodeHref(const QString& html);         // 富文本
    static QString encodePlainHref(const QString& text);    // 纯文本（兼容旧批注）
    // 解码 href，rich 传出是否为富文本格式
    static QString decode(const QString& href, bool* rich = nullptr);
    // 该 href 是否为批注链接
    static bool isAnnotationHref(const QString& href);

private:
    void buildUi(const QString& content, bool rich);
    void setEditMode(bool on);
    void onSave();
    void onCancel();

    QToolBar*            m_bar       = nullptr;   // 卡片工具栏（仅编辑态显示）
    QComboBox*           m_langCmb   = nullptr;   // 代码块语言
    QTextEdit*           m_body      = nullptr;
    CodeHighlighter*     m_highlighter = nullptr;
    QLabel*              m_tip       = nullptr;
    QPushButton*         m_editBtn   = nullptr;
    QPushButton*         m_closeBtn  = nullptr;
    QPushButton*         m_cancelBtn = nullptr;
    QPushButton*         m_saveBtn   = nullptr;

    QString m_original;        // 打开时的原始内容（HTML 或纯文本）
    bool    m_wasRich   = false;
    bool    m_hadContent = false;
    bool    m_editMode  = false;
    bool    m_edited    = false;
    bool    m_dark      = false;
};

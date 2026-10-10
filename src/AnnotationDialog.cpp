#include "AnnotationDialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QToolBar>
#include <QToolButton>
#include <QTextEdit>
#include <QTextCursor>
#include <QTextBlock>
#include <QTextTable>
#include <QTextDocument>
#include <QTextOption>
#include <QAction>
#include <QColor>
#include <QPushButton>
#include <QLabel>
#include <QComboBox>
#include <QInputDialog>
#include <QMessageBox>
#include <QToolTip>
#include <QCursor>
#include <QKeyEvent>
#include <QGuiApplication>
#include <QClipboard>
#include <QMimeData>
#include <QUrl>
#include <QTextCharFormat>

#include "CodeHighlighter.h"
#include "RichCardUtils.h"
#include "DatabaseManager.h"

// ============================================================================
// AnnotationTextEdit - 批注正文编辑器
//  - Tab 插 4 空格；Ctrl+Shift+V 粘贴纯文本
//  - 代码块内粘贴丢弃 HTML 颜色（避免深底深字）
//  - 不接受图片（批注内容存在正文链接 href 里，base64 图片会把链接撑爆）
//  - Ctrl+Enter 保存
// ============================================================================
class AnnotationTextEdit : public QTextEdit
{
public:
    using QTextEdit::QTextEdit;

    std::function<void()> saveRequested;

    bool isInCodeBlock() const
    {
        return textCursor().block().blockFormat().hasProperty(kCodeBlockProp);
    }

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            if (event->modifiers() & Qt::ControlModifier) {
                if (saveRequested)
                    saveRequested();
                return;
            }
        }
        if (event->key() == Qt::Key_Tab) {
            insertPlainText(QStringLiteral("    "));
            return;
        }
        if ((event->modifiers() & Qt::ControlModifier)
            && (event->modifiers() & Qt::ShiftModifier)
            && event->key() == Qt::Key_V) {
            QString text = QGuiApplication::clipboard()->text();
            if (!text.isEmpty())
                insertPlainText(text);
            return;
        }
        QTextEdit::keyPressEvent(event);
    }

    void insertFromMimeData(const QMimeData* source) override
    {
        if (!source)
            return;
        if (source->hasImage()) {
            QToolTip::showText(QCursor::pos(),
                               QStringLiteral("批注里不支持图片（批注存在正文链接中，图片太大会撑爆）"));
            return;
        }
        if (isInCodeBlock() && source->hasText()) {
            insertPlainText(source->text());
            return;
        }
        QTextEdit::insertFromMimeData(source);
    }
};

// ============================================================================
// href 编解码
// ============================================================================
bool AnnotationDialog::isAnnotationHref(const QString& href)
{
    return href.startsWith(QStringLiteral("annotation:"));
}

QString AnnotationDialog::encodeHref(const QString& html)
{
    return QStringLiteral("annotation:rich:%1")
        .arg(QString::fromUtf8(QUrl::toPercentEncoding(html)));
}

QString AnnotationDialog::encodePlainHref(const QString& text)
{
    return QStringLiteral("annotation:%1")
        .arg(QString::fromUtf8(QUrl::toPercentEncoding(text)));
}

QString AnnotationDialog::decode(const QString& href, bool* rich)
{
    const QString prefix = QStringLiteral("annotation:");
    QString payload = href.startsWith(prefix) ? href.mid(prefix.size()) : href;
    const QString richTag = QStringLiteral("rich:");
    bool isRich = payload.startsWith(richTag);
    if (rich)
        *rich = isRich;
    if (isRich)
        payload = payload.mid(richTag.size());
    return QUrl::fromPercentEncoding(payload.toUtf8());
}

// ============================================================================
// 构造
// ============================================================================
AnnotationDialog::AnnotationDialog(const QString& content, bool rich, bool startInEdit,
                                   QWidget* parent)
    : QDialog(parent)
    , m_original(content)
    , m_wasRich(rich)
{
    m_dark = (DatabaseManager::instance().getSetting("theme", "light") == "dark");
    m_hadContent = !content.trimmed().isEmpty();

    setWindowTitle(startInEdit ? QStringLiteral("📝 批注") : QStringLiteral("📝 查看批注"));
    setMinimumSize(460, 320);
    resize(620, 480);

    buildUi(content, rich);
    setEditMode(startInEdit);
}

// ============================================================================
// 界面
// ============================================================================
void AnnotationDialog::buildUi(const QString& content, bool rich)
{
    // ---- 配色（随亮暗主题，写死在代码里防白底白字）----
    const QString barBg    = m_dark ? QStringLiteral("#262b3a") : QStringLiteral("#f3f4f8");
    const QString barFg    = m_dark ? QStringLiteral("#d8dbe2") : QStringLiteral("#444444");
    const QString barHover = m_dark ? QStringLiteral("#333a52") : QStringLiteral("#e4e7f2");
    const QString bodyBg   = m_dark ? QStringLiteral("#1e2230") : QStringLiteral("#ffffff");
    const QString bodyFg   = m_dark ? QStringLiteral("#d8dbe2") : QStringLiteral("#333333");
    const QString bodyBd   = m_dark ? QStringLiteral("#333a50") : QStringLiteral("#e2e2ee");
    const QString tipFg    = m_dark ? QStringLiteral("#8a8f9c") : QStringLiteral("#777777");

    auto* lay = new QVBoxLayout(this);
    lay->setContentsMargins(14, 12, 14, 12);
    lay->setSpacing(8);

    // ---- 卡片工具栏（仅编辑态可见）----
    m_bar = new QToolBar(this);
    m_bar->setMovable(false);
    m_bar->setIconSize(QSize(14, 14));
    m_bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_bar->setStyleSheet(QStringLiteral(
        "QToolBar{background:%1;border:1px solid %4;border-radius:8px;padding:3px 6px;spacing:2px;}"
        "QToolBar QToolButton{color:%2;background:transparent;border:none;border-radius:6px;"
        "padding:4px 8px;font-size:12px;font-weight:600;}"
        "QToolBar QToolButton:hover{background:%3;}"
        "QToolBar QComboBox{background:%1;color:%2;border:1px solid %4;border-radius:6px;"
        "padding:2px 6px;font-size:12px;}"
        "QToolBar QComboBox::drop-down{border:none;}"
        "QToolBar QComboBox QAbstractItemView{background:%1;color:%2;}")
        .arg(barBg, barFg, barHover, bodyBd));

    m_langCmb = new QComboBox(m_bar);
    m_langCmb->addItems({QStringLiteral("Python"), QStringLiteral("C++"), QStringLiteral("C"),
                         QStringLiteral("Java"), QStringLiteral("JavaScript"), QStringLiteral("Shell"),
                         QStringLiteral("SQL"), QStringLiteral("JSON"), QStringLiteral("其他")});
    m_langCmb->setMaximumWidth(84);
    m_langCmb->setToolTip(QStringLiteral("代码块语言"));
    m_bar->addWidget(m_langCmb);

    QAction* codeAct = m_bar->addAction(QStringLiteral("</> 代码块"));
    codeAct->setToolTip(QStringLiteral("插入代码块卡片（深色卡片 + 语法高亮）"));
    connect(codeAct, &QAction::triggered, this, [this]() {
        RichCardUtils::insertCodeCard(m_body, m_langCmb->currentText());
        m_body->setFocus();
    });

    QAction* tipAct = m_bar->addAction(QStringLiteral("💡 提示"));
    tipAct->setToolTip(QStringLiteral("插入提示卡片"));
    connect(tipAct, &QAction::triggered, this, [this]() {
        RichCardUtils::insertCalloutCard(m_body, "info", m_dark);
        m_body->setFocus();
    });

    QAction* okAct = m_bar->addAction(QStringLiteral("✅ 要点"));
    okAct->setToolTip(QStringLiteral("插入要点卡片"));
    connect(okAct, &QAction::triggered, this, [this]() {
        RichCardUtils::insertCalloutCard(m_body, "success", m_dark);
        m_body->setFocus();
    });

    QAction* warnAct = m_bar->addAction(QStringLiteral("⚠️ 警告"));
    warnAct->setToolTip(QStringLiteral("插入警告卡片"));
    connect(warnAct, &QAction::triggered, this, [this]() {
        RichCardUtils::insertCalloutCard(m_body, "warning", m_dark);
        m_body->setFocus();
    });

    QAction* tableAct = m_bar->addAction(QStringLiteral("☰ 表格"));
    tableAct->setToolTip(QStringLiteral("插入表格卡片"));
    connect(tableAct, &QAction::triggered, this, [this]() {
        bool okR = false, okC = false;
        int rows = QInputDialog::getInt(this, QStringLiteral("插入表格"),
                                        QStringLiteral("行数:"), 3, 1, 50, 1, &okR);
        if (!okR) return;
        int cols = QInputDialog::getInt(this, QStringLiteral("插入表格"),
                                        QStringLiteral("列数:"), 3, 1, 20, 1, &okC);
        if (!okC) return;
        RichCardUtils::insertTableCard(m_body, rows, cols, m_dark);
        m_body->setFocus();
    });

    QAction* formulaAct = m_bar->addAction(QStringLiteral("∑ 公式"));
    formulaAct->setToolTip(QStringLiteral("当前段落转为公式卡（居中 + 配色块）"));
    connect(formulaAct, &QAction::triggered, this, [this]() {
        RichCardUtils::insertFormulaCard(m_body, m_dark);
        m_body->setFocus();
    });

    QAction* hrAct = m_bar->addAction(QStringLiteral("─ 分割线"));
    hrAct->setToolTip(QStringLiteral("插入分割线"));
    connect(hrAct, &QAction::triggered, this, [this]() {
        QColor c(m_dark ? QStringLiteral("#4a5060") : QStringLiteral("#d0d5e0"));
        RichCardUtils::insertSeparator(m_body, c);
        m_body->setFocus();
    });

    m_bar->addSeparator();

    // 加粗 / 斜体 / 下划线（对选区生效，无选区则切换输入状态）
    auto applyFmt = [this](const QTextCharFormat& f) {
        QTextCursor c = m_body->textCursor();
        if (c.hasSelection())
            c.mergeCharFormat(f);
        m_body->mergeCurrentCharFormat(f);
        m_body->setFocus();
    };

    QAction* boldAct = m_bar->addAction(QStringLiteral("B"));
    boldAct->setToolTip(QStringLiteral("加粗"));
    connect(boldAct, &QAction::triggered, this, [this, applyFmt]() {
        QTextCharFormat f;
        f.setFontWeight(m_body->currentCharFormat().fontWeight() >= QFont::Bold
                            ? QFont::Normal : QFont::Bold);
        applyFmt(f);
    });

    QAction* italicAct = m_bar->addAction(QStringLiteral("I"));
    italicAct->setToolTip(QStringLiteral("斜体"));
    connect(italicAct, &QAction::triggered, this, [this, applyFmt]() {
        QTextCharFormat f;
        f.setFontItalic(!m_body->currentCharFormat().fontItalic());
        applyFmt(f);
    });

    QAction* underAct = m_bar->addAction(QStringLiteral("U"));
    underAct->setToolTip(QStringLiteral("下划线"));
    connect(underAct, &QAction::triggered, this, [this, applyFmt]() {
        QTextCharFormat f;
        f.setFontUnderline(!m_body->currentCharFormat().fontUnderline());
        applyFmt(f);
    });

    lay->addWidget(m_bar);

    // ---- 正文（QTextEdit：内容长了自己滚动，不再被截断）----
    auto* body = new AnnotationTextEdit(this);
    m_body = body;
    body->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    body->setLineWrapMode(QTextEdit::WidgetWidth);
    body->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    body->setAcceptRichText(true);
    body->setPlaceholderText(QStringLiteral("写点什么…（可以插代码块和卡片）"));
    body->setStyleSheet(QStringLiteral(
        "QTextEdit{background:%1;color:%2;border:1px solid %3;border-radius:8px;"
        "padding:10px 12px;font-size:13px;selection-background-color:%4;}")
        .arg(bodyBg, bodyFg, bodyBd,
             m_dark ? QStringLiteral("#4f46e5") : QStringLiteral("#a5c8ff")));
    if (rich)
        body->setHtml(content);
    else
        body->setPlainText(content);

    // 语法高亮（代码块卡片内）
    m_highlighter = new CodeHighlighter(body->document());

    body->saveRequested = [this]() { onSave(); };
    connect(body, &QTextEdit::cursorPositionChanged, this, [this]() {
        // 光标在代码块内时，语言下拉跟随该块的语言
        if (!m_langCmb) return;
        if (m_body->textCursor().block().blockFormat().hasProperty(kCodeBlockProp)) {
            QString lang = m_body->textCursor().block().blockFormat().stringProperty(kLangProp);
            int idx = m_langCmb->findText(lang);
            if (idx >= 0 && idx != m_langCmb->currentIndex())
                m_langCmb->setCurrentIndex(idx);
        }
    });
    lay->addWidget(body, 1);

    // ---- 提示行 ----
    m_tip = new QLabel(this);
    m_tip->setStyleSheet(QStringLiteral("color:%1;font-size:11px;").arg(tipFg));
    lay->addWidget(m_tip);

    // ---- 按钮行 ----
    auto* btnRow = new QHBoxLayout();
    m_editBtn = new QPushButton(QStringLiteral("✏️ 编辑"), this);
    m_editBtn->setObjectName(QStringLiteral("btnSecondary"));
    m_editBtn->setToolTip(QStringLiteral("修改批注内容（支持卡片和代码块）"));
    connect(m_editBtn, &QPushButton::clicked, this, [this]() { setEditMode(true); });
    btnRow->addWidget(m_editBtn);

    m_cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    m_cancelBtn->setObjectName(QStringLiteral("btnSecondary"));
    connect(m_cancelBtn, &QPushButton::clicked, this, &AnnotationDialog::onCancel);
    btnRow->addWidget(m_cancelBtn);

    btnRow->addStretch();

    m_saveBtn = new QPushButton(QStringLiteral("💾 保存"), this);
    m_saveBtn->setObjectName(QStringLiteral("btnPrimary"));
    m_saveBtn->setToolTip(QStringLiteral("保存批注（Ctrl+Enter）"));
    connect(m_saveBtn, &QPushButton::clicked, this, &AnnotationDialog::onSave);
    btnRow->addWidget(m_saveBtn);

    m_closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    m_closeBtn->setObjectName(QStringLiteral("btnPrimary"));
    connect(m_closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(m_closeBtn);
    lay->addLayout(btnRow);
}

// ============================================================================
// 查看 / 编辑 模式切换
// ============================================================================
void AnnotationDialog::setEditMode(bool on)
{
    m_editMode = on;
    m_body->setReadOnly(!on);
    m_bar->setVisible(on);
    m_editBtn->setVisible(!on);
    m_closeBtn->setVisible(!on);
    m_cancelBtn->setVisible(on);
    m_saveBtn->setVisible(on);

    if (on) {
        m_tip->setText(QStringLiteral("支持代码块 / 卡片 / 表格 / 公式卡 · Ctrl+Enter 保存"));
        m_body->setFocus();
        QTextCursor c = m_body->textCursor();
        c.movePosition(QTextCursor::End);
        m_body->setTextCursor(c);
    } else {
        m_tip->setText(QStringLiteral("内容较长时可在框内上下滚动查看"));
    }
}

void AnnotationDialog::onCancel()
{
    if (m_hadContent) {
        // 从查看态点进来的编辑 → 取消 = 丢弃改动，回到查看态
        if (m_wasRich)
            m_body->setHtml(m_original);
        else
            m_body->setPlainText(m_original);
        setEditMode(false);
        return;
    }
    reject();
}

void AnnotationDialog::onSave()
{
    if (isEmpty()) {
        QMessageBox::information(this, QStringLiteral("📝 批注"),
                                 QStringLiteral("批注还是空的，先写点内容吧～"));
        m_body->setFocus();
        return;
    }
    m_edited = true;
    accept();
}

// ============================================================================
// 内容存取
// ============================================================================
QString AnnotationDialog::html() const
{
    return m_body->toHtml();
}

bool AnnotationDialog::isEmpty() const
{
    QTextDocument* doc = m_body->document();
    if (!doc->toPlainText().trimmed().isEmpty())
        return false;

    // 没有文字，但可能有卡片（表格）/ 图片 / 代码块
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.blockFormat().hasProperty(kCodeBlockProp))
            return false;
        QTextCursor probe(doc);
        probe.setPosition(b.position());
        if (probe.currentTable())
            return false;
        for (QTextBlock::iterator it = b.begin(); !it.atEnd(); ++it) {
            if (it.fragment().charFormat().isImageFormat())
                return false;
        }
    }
    return true;
}

#include "NoteEditor.h"

#include <QTextEdit>
#include <QTextTable>
#include <QTextFrame>
#include <QTextOption>
#include <QTextBlock>
#include <QTextFragment>
#include <QPlainTextEdit>
#include <QDialog>
#include <QPushButton>
#include <QListWidget>
#include <QLineEdit>
#include <QGuiApplication>
#include <QToolBar>
#include <QAction>
#include <QFontComboBox>
#include <QComboBox>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QColorDialog>
#include <QTextList>
#include <QTextBlock>
#include <QTextCursor>
#include <QKeyEvent>
#include <QMenu>
#include <QContextMenuEvent>
#include <QFileDialog>
#include <QInputDialog>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QDesktopServices>
#include <QUrl>
#include <QMouseEvent>
#include <QIcon>
#include <QLabel>
#include <QVariantAnimation>
#include <QMimeData>
#include <QBuffer>
#include <QImage>
#include <QToolTip>
#include <QClipboard>
#include <QApplication>
#include <cmath>
#include <functional>

#include "AiAssistant.h"
#include "AiDialog.h"
#include "AiHistoryDialog.h"
#include "DatabaseManager.h"
#include "CodeHighlighter.h"

// ============================================================================
// CodeTextEdit - 增强编辑区
//  - Tab 插入 4 空格，Shift+Tab 行首删除 4 空格
//  - 代码块内 Enter 自动延续缩进
//  - Ctrl+V 粘贴剪贴板图片（base64 嵌入）
//  - 自定义中文右键菜单（通过回调扩展）
//  - 点击链接用系统浏览器打开
// ============================================================================
class CodeTextEdit : public QTextEdit
{
public:
    using QTextEdit::QTextEdit;

    // 右键菜单扩展回调（由 NoteEditor 注入 AI/格式菜单）
    std::function<void(QMenu*)> contextMenuExtender;
    // 批注标记点击回调（由 NoteEditor 注入弹窗显示批注）
    std::function<void(const QString&)> annotationClickHandler;
    // 目录条目点击回调（跳转到文档位置）
    std::function<void(int)> tocClickHandler;

    // 判断当前块是否处于代码块（通过自定义属性识别，背景色可调）
    bool isInCodeBlock() const
    {
        QTextBlock block = textCursor().block();
        return block.blockFormat().hasProperty(kCodeBlockProp);
    }

protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Tab) {
            insertPlainText(QStringLiteral("    "));
            return;
        }
        if (event->key() == Qt::Key_Backtab) {
            QTextCursor c = textCursor();
            c.movePosition(QTextCursor::StartOfLine, QTextCursor::KeepAnchor);
            QString line = c.selectedText();
            if (line.startsWith("    ")) {
                c.removeSelectedText();
                c.insertText(line.mid(4));
            }
            return;
        }
        // Enter：代码块内自动延续缩进
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
            bool inCode = isInCodeBlock();
            QTextEdit::keyPressEvent(event);
            if (inCode) {
                QTextCursor c = textCursor();
                c.movePosition(QTextCursor::StartOfLine, QTextCursor::KeepAnchor);
                QString line = c.selectedText();
                c.clearSelection();
                int i = 0;
                while (i < line.size() && line.at(i) == QChar(' '))
                    ++i;
                insertPlainText(line.left(i));
            }
            return;
        }
        // Ctrl+Shift+V：粘贴纯文本（自动适应光标处格式，丢掉来源颜色/字体）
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
        // 粘贴图片 → base64 嵌入
        if (source && source->hasImage()) {
            QImage img = qvariant_cast<QImage>(source->imageData());
            if (!img.isNull()) {
                QByteArray ba;
                QBuffer buffer(&ba);
                buffer.open(QIODevice::WriteOnly);
                img.save(&buffer, "PNG");
                QString html = QStringLiteral("<img src=\"data:image/png;base64,%1\" />")
                                   .arg(QString::fromLatin1(ba.toBase64()));
                insertHtml(html);
                return;
            }
        }
        // 代码块内粘贴：只保留纯文本
        //（从 VS Code / 浏览器复制的代码常带深色文字颜色，直接粘贴会把黑字带进来）
        if (isInCodeBlock() && source->hasText()) {
            insertPlainText(source->text());
            return;
        }
        QTextEdit::insertFromMimeData(source);
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        QMenu* menu = createStandardContextMenu();
        menu->addSeparator();
        if (contextMenuExtender)
            contextMenuExtender(menu);
        menu->exec(event->globalPos());
        delete menu;
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        QString anchor = anchorAt(event->pos());
        if (!anchor.isEmpty() && event->button() == Qt::LeftButton) {
            // 批注链接 → 弹出批注小窗（不走系统浏览器）
            if (anchor.startsWith(QStringLiteral("annotation:"))) {
                if (annotationClickHandler)
                    annotationClickHandler(anchor);
                return;
            }
            // 目录链接 → 跳转到对应位置
            if (anchor.startsWith(QStringLiteral("toc:"))) {
                bool ok = false;
                int pos = anchor.mid(4).toInt(&ok);
                if (ok && tocClickHandler)
                    tocClickHandler(pos);
                return;
            }
            QDesktopServices::openUrl(QUrl(anchor));
            return;
        }
        QTextEdit::mouseReleaseEvent(event);
    }
};

// 代码块默认背景色（可在设置中调整）
static const QColor kCodeBgDefault(40, 44, 52);

// ============================================================================
// 构造：两行工具栏 + 编辑区 + 底部信息栏
// ============================================================================
NoteEditor::NoteEditor(QWidget* parent)
    : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    createToolBars();
    layout->addWidget(m_formatBar);
    layout->addWidget(m_moduleBar);

    m_ai = new AiAssistant(this);

    m_editor = new CodeTextEdit(this);
    m_editor->setAcceptRichText(true);
    m_editor->setPlaceholderText("在这里开始书写你的笔记…");
    m_editor->setTabStopDistance(40);
    m_editor->setTextInteractionFlags(Qt::TextEditorInteraction | Qt::LinksAccessibleByMouse);
    // 长行（如大段代码）自动换行，防止文字超出代码块框框横向溢出
    m_editor->setLineWrapMode(QTextEdit::WidgetWidth);
    m_editor->setWordWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    // 垂直滚动条始终显示（文字多时右侧可拖动）
    m_editor->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    layout->addWidget(m_editor, 1);

    // 代码块语法高亮（只作用于代码块卡片内的文本）
    m_highlighter = new CodeHighlighter(m_editor->document());

    createStatusBar();
    layout->addLayout(statusLayout());   // 底部信息栏

    connect(m_editor, &QTextEdit::currentCharFormatChanged,
            this, &NoteEditor::onCurrentCharFormatChanged);
    connect(m_editor, &QTextEdit::cursorPositionChanged,
            this, &NoteEditor::onCursorPositionChanged);
    connect(m_editor, &QTextEdit::textChanged, this, [this]() {
        m_modified = true;
        m_dirty = true;
        updateWordCount();
        m_saveLbl->setText(QStringLiteral("● 未保存"));
        m_saveLbl->setStyleSheet("color:#e5484d;font-size:12px;padding-left:10px;");
        emit contentChanged();
    });

    // 右键菜单扩展
    static_cast<CodeTextEdit*>(m_editor)->contextMenuExtender = [this](QMenu* menu) {
        bool hasSel = m_editor->textCursor().hasSelection();
        // 粘贴为纯文本（剪贴板有文本时）
        if (!QGuiApplication::clipboard()->text().trimmed().isEmpty()) {
            menu->addAction(QStringLiteral("📋 粘贴为纯文本 (Ctrl+Shift+V)"), this, [this]() {
                QString text = QGuiApplication::clipboard()->text();
                if (!text.isEmpty()) {
                    m_editor->textCursor().insertText(text);
                    m_editor->setFocus();
                }
            });
            menu->addSeparator();
        }
        // 格式
        menu->addAction(QStringLiteral("🖥️ 代码块"), this, &NoteEditor::setCodeBlock);
        menu->addAction(QStringLiteral("A 恢复正文"), this, &NoteEditor::setNormalBlock);
        // 光标在代码块内 → 复制 / 删除整个代码块
        if (static_cast<CodeTextEdit*>(m_editor)->isInCodeBlock()) {
            menu->addAction(QStringLiteral("📋 复制代码块"), this, [this]() { copyCodeBlock(); });
            menu->addAction(QStringLiteral("🗑 删除整个代码块"), this, &NoteEditor::deleteCodeBlock);
        }
        // 光标在卡片（表格）内 → 删除整张卡片
        if (m_editor->textCursor().currentTable())
            menu->addAction(QStringLiteral("🗑 删除整张卡片"), this, &NoteEditor::deleteTableCard);
        menu->addSeparator();
        QMenu* cardMenu = menu->addMenu(QStringLiteral("🎴 插入卡片"));
        cardMenu->addAction(QStringLiteral("💡 提示卡"), this, [this]() { insertCallout("info"); });
        cardMenu->addAction(QStringLiteral("⚠️ 警告卡"), this, [this]() { insertCallout("warning"); });
        cardMenu->addAction(QStringLiteral("✅ 要点卡"), this, [this]() { insertCallout("success"); });
        cardMenu->addAction(QStringLiteral("❌ 危险卡"), this, [this]() { insertCallout("danger"); });
        cardMenu->addAction(QStringLiteral("☰ 表格"), this, &NoteEditor::insertTableCard);
        cardMenu->addAction(QStringLiteral("🖼 图片…"), this, &NoteEditor::insertImageCard);
        cardMenu->addAction(QStringLiteral("🔗 链接…"), this, &NoteEditor::insertLinkCard);
        cardMenu->addAction(QStringLiteral("∑ 公式卡"), this, &NoteEditor::insertFormulaCard);
        // AI
        if (hasSel || !m_editor->toPlainText().trimmed().isEmpty()) {
            menu->addSeparator();
            QMenu* aiMenu = menu->addMenu(QStringLiteral("🤖 AI 助手"));
            auto* a1 = aiMenu->addAction(QStringLiteral("✨ 总结要点"), this, [this]() { aiAction("summarize"); });
            a1->setToolTip(QStringLiteral("从选中文字或整篇笔记中提炼核心要点"));
            auto* a2 = aiMenu->addAction(QStringLiteral("🌐 翻译成中文"), this, [this]() { aiAction("translate_cn"); });
            a2->setToolTip(QStringLiteral("把内容翻译成中文"));
            auto* a3 = aiMenu->addAction(QStringLiteral("🌐 翻译成英文"), this, [this]() { aiAction("translate_en"); });
            a3->setToolTip(QStringLiteral("把内容翻译成英文"));
            auto* a4 = aiMenu->addAction(QStringLiteral("📝 润色改写"), this, [this]() { aiAction("polish"); });
            a4->setToolTip(QStringLiteral("让文字更流畅专业，原意不变"));
            auto* a5 = aiMenu->addAction(QStringLiteral("🧠 通俗解释"), this, [this]() { aiAction("explain"); });
            a5->setToolTip(QStringLiteral("用初学者能懂的方式解释"));
            auto* a6 = aiMenu->addAction(QStringLiteral("💬 自由提问…"), this, [this]() { aiAction("free"); });
            a6->setToolTip(QStringLiteral("随便问 AI 任何问题"));
            aiMenu->addSeparator();
            auto* a7 = aiMenu->addAction(QStringLiteral("🕘 对话历史…"), this, [this]() {
                AiHistoryDialog dlg(this);
                dlg.exec();
            });
            a7->setToolTip(QStringLiteral("查看所有提问和回复记录"));
        }
    };

    // 批注标记点击 → 弹小窗查看，并可编辑
    static_cast<CodeTextEdit*>(m_editor)->annotationClickHandler = [this](const QString& anchor) {
        QString note = QUrl::fromPercentEncoding(
            anchor.mid(QStringLiteral("annotation:").size()).toUtf8());
        if (note.trimmed().isEmpty())
            return;

        auto* dlg = new QDialog(this);
        dlg->setWindowTitle(QStringLiteral("📝 批注"));
        dlg->setAttribute(Qt::WA_DeleteOnClose);
        auto* lay = new QVBoxLayout(dlg);
        lay->setContentsMargins(16, 14, 16, 12);
        lay->setSpacing(10);

        auto* body = new QLabel(note, dlg);
        body->setWordWrap(true);
        body->setTextInteractionFlags(Qt::TextSelectableByMouse);
        body->setStyleSheet(QStringLiteral("font-size:13px;color:%1;")
                                .arg(isDarkTheme() ? "#e8eaf0" : "#333333"));
        lay->addWidget(body);

        auto* btnRow = new QHBoxLayout();
        btnRow->addStretch();
        // 编辑按钮：修改批注内容后更新文档中的链接
        auto* editBtn = new QPushButton(QStringLiteral("✏️ 编辑"), dlg);
        editBtn->setObjectName("btnSecondary");
        connect(editBtn, &QPushButton::clicked, this, [this, dlg, anchor, note]() {
            bool ok = false;
            QString newNote = getMultiLineInput(
                QStringLiteral("✏️ 编辑批注"), QStringLiteral("批注内容："), note, &ok);
            if (ok && !newNote.trimmed().isEmpty() && newNote.trimmed() != note) {
                QString newHref = QStringLiteral("annotation:%1")
                                      .arg(QString::fromUtf8(QUrl::toPercentEncoding(newNote.trimmed())));
                updateAnnotationHref(anchor, newHref);
            }
            dlg->accept();
        });
        btnRow->addWidget(editBtn);

        auto* okBtn = new QPushButton(QStringLiteral("知道了"), dlg);
        okBtn->setObjectName("btnPrimary");
        connect(okBtn, &QPushButton::clicked, dlg, &QDialog::accept);
        btnRow->addWidget(okBtn);
        lay->addLayout(btnRow);

        dlg->adjustSize();
        dlg->exec();
    };

    // 目录条目点击 → 跳转到对应位置
    static_cast<CodeTextEdit*>(m_editor)->tocClickHandler = [this](int pos) {
        jumpToPosition(pos);
    };

    m_countColor = QColor::fromHsv(220, 190, 195);
    m_countAnim = new QVariantAnimation(this);
    m_countAnim->setDuration(600);
    m_countAnim->setEasingCurve(QEasingCurve::InOutQuad);
    connect(m_countAnim, &QVariantAnimation::valueChanged, this, &NoteEditor::onCountColorTick);
    updateCursorPos();
    updateWordCount();
}

// ============================================================================
// 底部信息栏（行/列/字数/保存状态）
// ============================================================================
void NoteEditor::createStatusBar()
{
    m_saveLbl = new QLabel(QStringLiteral("✓ 已保存"), this);
    m_saveLbl->setStyleSheet("color:#10b981;font-size:12px;padding-left:10px;");

    m_posLbl = new QLabel(QStringLiteral("行 1，列 1"), this);
    m_posLbl->setStyleSheet("color:#999;font-size:12px;");

    m_countLbl = new QLabel(QStringLiteral("字数 0"), this);
    m_countLbl->setStyleSheet(QStringLiteral("color:%1;font-size:13px;font-weight:700;").arg(m_countColor.name()));

    // 字数色彩条：颜色随字数渐变（蓝→红），一眼可见联动效果
    m_wordBar = new QFrame(this);
    m_wordBar->setFixedSize(110, 8);
    m_wordBar->setStyleSheet(QStringLiteral("background:%1;border-radius:4px;").arg(m_countColor.name()));
}

QLayout* NoteEditor::statusLayout()
{
    auto* row = new QHBoxLayout();
    row->setContentsMargins(6, 2, 10, 2);
    row->setSpacing(10);
    row->addWidget(m_saveLbl);
    row->addStretch();
    row->addWidget(m_wordBar);
    row->addWidget(m_posLbl);
    row->addWidget(m_countLbl);
    return row;
}

void NoteEditor::markSaved()
{
    m_dirty = false;
    m_modified = false;
    m_saveLbl->setText(QStringLiteral("✓ 已保存"));
    m_saveLbl->setStyleSheet("color:#10b981;font-size:12px;padding-left:10px;");
}

void NoteEditor::updateCursorPos()
{
    QTextCursor c = m_editor->textCursor();
    int line = c.blockNumber() + 1;
    int col = c.positionInBlock() + 1;
    m_posLbl->setText(QStringLiteral("行 %1，列 %2").arg(line).arg(col));
}

void NoteEditor::updateWordCount()
{
    int count = m_editor->toPlainText().size();
    if (count == m_lastCount)
        return;
    m_lastCount = count;
    m_countLbl->setText(QStringLiteral("字数 %1").arg(count));

    // 字数 → 颜色：蓝(220°) → 红(0°)，sqrt 非线性让开头变化更敏感
    double t = qBound(0.0, std::sqrt(double(count) / 2500.0), 1.0);
    QColor target = QColor::fromHsv(qRound(220 - 220 * t), 230, 205);
    m_countAnim->stop();
    m_countAnim->setStartValue(m_countColor);
    m_countAnim->setEndValue(target);
    m_countAnim->start();
}

void NoteEditor::onCountColorTick(const QVariant& color)
{
    m_countColor = color.value<QColor>();
    QString style = QStringLiteral("color:%1;font-size:13px;font-weight:700;").arg(m_countColor.name());
    m_countLbl->setStyleSheet(style);
    m_wordBar->setStyleSheet(QStringLiteral("background:%1;border-radius:4px;").arg(m_countColor.name()));
}

// ============================================================================
// 两行工具栏
// ============================================================================
void NoteEditor::createToolBars()
{
    // ---------------- 第一行：格式 ----------------
    m_formatBar = new QToolBar(this);
    m_formatBar->setObjectName(QStringLiteral("formatBar"));
    m_formatBar->setMovable(false);
    m_formatBar->setIconSize(QSize(14, 14));
    m_formatBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_fontCmb = new QFontComboBox(m_formatBar);
    m_fontCmb->setMaximumWidth(130);
    m_fontCmb->setToolTip("字体");
    connect(m_fontCmb, &QFontComboBox::currentFontChanged, this, [this](const QFont& f) {
        QTextCharFormat fmt;
        fmt.setFontFamily(f.family());
        mergeFormatOnWordOrSelection(fmt);
    });
    m_formatBar->addWidget(m_fontCmb);

    m_sizeCmb = new QComboBox(m_formatBar);
    m_sizeCmb->setMaximumWidth(52);
    m_sizeCmb->setEditable(true);
    m_sizeCmb->setToolTip("字号");
    for (int i = 8; i <= 40; i += 2)
        m_sizeCmb->addItem(QString::number(i));
    m_sizeCmb->setCurrentText("14");
    connect(m_sizeCmb, QOverload<int>::of(&QComboBox::activated), this, [this](int) {
        QTextCharFormat fmt;
        fmt.setFontPointSize(m_sizeCmb->currentText().toDouble());
        mergeFormatOnWordOrSelection(fmt);
    });
    m_formatBar->addWidget(m_sizeCmb);
    m_formatBar->addSeparator();

    QAction* boldAct = new QAction("B", this);
    boldAct->setToolTip("粗体 (Ctrl+B)");
    boldAct->setCheckable(true);
    boldAct->setShortcut(QKeySequence::Bold);
    connect(boldAct, &QAction::triggered, this, [this, boldAct]() {
        QTextCharFormat fmt;
        fmt.setFontWeight(boldAct->isChecked() ? QFont::Bold : QFont::Normal);
        mergeFormatOnWordOrSelection(fmt);
    });
    m_formatBar->addAction(boldAct);

    QAction* italicAct = new QAction("I", this);
    italicAct->setToolTip("斜体 (Ctrl+I)");
    italicAct->setCheckable(true);
    italicAct->setShortcut(QKeySequence::Italic);
    connect(italicAct, &QAction::triggered, this, [this, italicAct]() {
        QTextCharFormat fmt;
        fmt.setFontItalic(italicAct->isChecked());
        mergeFormatOnWordOrSelection(fmt);
    });
    m_formatBar->addAction(italicAct);

    QAction* underlineAct = new QAction("U", this);
    underlineAct->setToolTip("下划线 (Ctrl+U)");
    underlineAct->setCheckable(true);
    underlineAct->setShortcut(QKeySequence::Underline);
    connect(underlineAct, &QAction::triggered, this, [this, underlineAct]() {
        QTextCharFormat fmt;
        fmt.setFontUnderline(underlineAct->isChecked());
        mergeFormatOnWordOrSelection(fmt);
    });
    m_formatBar->addAction(underlineAct);

    QAction* strikeAct = new QAction("~~", this);
    strikeAct->setToolTip("删除线（需先选中文字）");
    // WPS 机制：必须选中文字才生效，点击后不保持输入状态
    connect(strikeAct, &QAction::triggered, this, &NoteEditor::applyStrikeOut);
    m_formatBar->addAction(strikeAct);
    m_formatBar->addSeparator();

    QAction* colorAct = new QAction("A", this);
    colorAct->setToolTip("文字颜色");
    connect(colorAct, &QAction::triggered, this, [this]() {
        QColor c = QColorDialog::getColor(m_textColor, this, "选择文字颜色");
        if (c.isValid()) {
            m_textColor = c;
            QTextCharFormat fmt;
            fmt.setForeground(c);
            mergeFormatOnWordOrSelection(fmt);
        }
    });
    m_formatBar->addAction(colorAct);

    QAction* hlAct = new QAction("H", this);
    hlAct->setToolTip("高亮背景");
    connect(hlAct, &QAction::triggered, this, [this]() {
        QColor c = QColorDialog::getColor(Qt::yellow, this, "选择高亮颜色");
        if (c.isValid()) {
            QTextCharFormat fmt;
            fmt.setBackground(c);
            mergeFormatOnWordOrSelection(fmt);
        }
    });
    m_formatBar->addAction(hlAct);
    m_formatBar->addSeparator();

    QAction* bulletAct = new QAction("• 列表", this);
    bulletAct->setToolTip("无序列表");
    connect(bulletAct, &QAction::triggered, this, [this]() {
        QTextCursor cursor = m_editor->textCursor();
        cursor.beginEditBlock();
        QTextListFormat fmt;
        fmt.setStyle(QTextListFormat::ListDisc);
        cursor.createList(fmt);
        cursor.endEditBlock();
    });
    m_formatBar->addAction(bulletAct);

    QAction* numAct = new QAction("1. 列表", this);
    numAct->setToolTip("有序列表");
    connect(numAct, &QAction::triggered, this, [this]() {
        QTextCursor cursor = m_editor->textCursor();
        cursor.beginEditBlock();
        QTextListFormat fmt;
        fmt.setStyle(QTextListFormat::ListDecimal);
        cursor.createList(fmt);
        cursor.endEditBlock();
    });
    m_formatBar->addAction(numAct);
    m_formatBar->addSeparator();

    QAction* leftAct = new QAction("←", this);
    leftAct->setToolTip("左对齐");
    connect(leftAct, &QAction::triggered, this, [this]() { m_editor->setAlignment(Qt::AlignLeft); });
    m_formatBar->addAction(leftAct);

    QAction* centerAct = new QAction("≡", this);
    centerAct->setToolTip("居中");
    connect(centerAct, &QAction::triggered, this, [this]() { m_editor->setAlignment(Qt::AlignHCenter); });
    m_formatBar->addAction(centerAct);

    QAction* rightAct = new QAction("→", this);
    rightAct->setToolTip("右对齐");
    connect(rightAct, &QAction::triggered, this, [this]() { m_editor->setAlignment(Qt::AlignRight); });
    m_formatBar->addAction(rightAct);

    // ---------------- 第二行：卡片模块 ----------------
    m_moduleBar = new QToolBar(this);
    m_moduleBar->setObjectName(QStringLiteral("moduleBar"));
    m_moduleBar->setMovable(false);
    m_moduleBar->setIconSize(QSize(14, 14));
    m_moduleBar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_langCmb = new QComboBox(m_moduleBar);
    m_langCmb->addItems({QStringLiteral("Python"), QStringLiteral("C++"), QStringLiteral("C"),
                         QStringLiteral("Java"), QStringLiteral("JavaScript"), QStringLiteral("Shell"),
                         QStringLiteral("SQL"), QStringLiteral("JSON"), QStringLiteral("其他")});
    m_langCmb->setMaximumWidth(88);
    m_langCmb->setToolTip("代码语言");
    m_moduleBar->addWidget(m_langCmb);

    QAction* codeAct = new QAction("</> 代码块", this);
    codeAct->setToolTip("将当前段落设为代码块（整体卡片 + 自动缩进）");
    connect(codeAct, &QAction::triggered, this, &NoteEditor::setCodeBlock);
    m_moduleBar->addAction(codeAct);

    QAction* normalAct = new QAction("A 正文", this);
    normalAct->setToolTip("恢复正文样式（退出代码块）");
    connect(normalAct, &QAction::triggered, this, &NoteEditor::setNormalBlock);
    m_moduleBar->addAction(normalAct);

    QAction* quoteAct = new QAction("📝 批注", this);
    quoteAct->setToolTip("批注（插入 📝 标记，点击可查看/编辑）");
    connect(quoteAct, &QAction::triggered, this, &NoteEditor::insertAnnotation);
    m_moduleBar->addAction(quoteAct);

    QAction* tocAct = new QAction("☰ 目录", this);
    tocAct->setToolTip("插入目录：勾选/添加标题，点击条目可跳转到对应位置");
    connect(tocAct, &QAction::triggered, this, &NoteEditor::insertTableOfContents);
    m_moduleBar->addAction(tocAct);

    QAction* hrAct = new QAction("— 分割线", this);
    hrAct->setToolTip("插入分割线");
    connect(hrAct, &QAction::triggered, this, &NoteEditor::insertHorizontalLine);
    m_moduleBar->addAction(hrAct);
    m_moduleBar->addSeparator();

    QAction* calloutAct = new QAction("💡 提示卡", this);
    calloutAct->setToolTip("插入彩色提示卡片");
    auto* calloutMenu = new QMenu(m_moduleBar);
    calloutMenu->addAction(QStringLiteral("💡 提示（蓝）"), this, [this]() { insertCallout("info"); });
    calloutMenu->addAction(QStringLiteral("⚠️ 警告（橙）"), this, [this]() { insertCallout("warning"); });
    calloutMenu->addAction(QStringLiteral("❌ 危险（红）"), this, [this]() { insertCallout("danger"); });
    calloutMenu->addAction(QStringLiteral("✅ 要点（绿）"), this, [this]() { insertCallout("success"); });
    calloutAct->setMenu(calloutMenu);
    m_moduleBar->addAction(calloutAct);

    QAction* tableAct = new QAction("☰ 表格", this);
    tableAct->setToolTip("插入表格卡片");
    connect(tableAct, &QAction::triggered, this, &NoteEditor::insertTableCard);
    m_moduleBar->addAction(tableAct);

    QAction* imageAct = new QAction("🖼 图片", this);
    imageAct->setToolTip("插入图片（也可 Ctrl+V 直接粘贴）");
    connect(imageAct, &QAction::triggered, this, &NoteEditor::insertImageCard);
    m_moduleBar->addAction(imageAct);

    QAction* linkAct = new QAction("🔗 链接", this);
    linkAct->setToolTip("插入超链接");
    connect(linkAct, &QAction::triggered, this, &NoteEditor::insertLinkCard);
    m_moduleBar->addAction(linkAct);

    QAction* formulaAct = new QAction("∑ 公式", this);
    formulaAct->setToolTip("公式卡片 + 数学符号");
    auto* formulaMenu = new QMenu(m_moduleBar);
    formulaMenu->addAction(QStringLiteral("∑ 公式卡片"), this, &NoteEditor::insertFormulaCard);
    formulaMenu->addSeparator();
    const QStringList greek = {QStringLiteral("α"), QStringLiteral("β"), QStringLiteral("γ"),
                               QStringLiteral("δ"), QStringLiteral("ε"), QStringLiteral("θ"),
                               QStringLiteral("λ"), QStringLiteral("μ"), QStringLiteral("π"),
                               QStringLiteral("σ"), QStringLiteral("φ"), QStringLiteral("ω")};
    for (const QString& s : greek)
        formulaMenu->addAction(s, this, [this, s]() { insertSymbol(s); });
    formulaMenu->addSeparator();
    const QStringList ops = {QStringLiteral("±"), QStringLiteral("×"), QStringLiteral("÷"),
                             QStringLiteral("≤"), QStringLiteral("≥"), QStringLiteral("≠"),
                             QStringLiteral("≈"), QStringLiteral("∞"), QStringLiteral("∫"),
                             QStringLiteral("∑"), QStringLiteral("√"), QStringLiteral("∂"),
                             QStringLiteral("→"), QStringLiteral("⇒"), QStringLiteral("·")};
    for (const QString& s : ops)
        formulaMenu->addAction(s, this, [this, s]() { insertSymbol(s); });
    formulaAct->setMenu(formulaMenu);
    m_moduleBar->addAction(formulaAct);

    QAction* superAct = new QAction("x²", this);
    superAct->setToolTip("上标：选中文字则应用到选区；无选区则切换输入状态（公式友好）");
    superAct->setCheckable(true);
    connect(superAct, &QAction::triggered, this, &NoteEditor::applySuperscript);
    m_superAct = superAct;
    m_moduleBar->addAction(superAct);

    QAction* subAct = new QAction("xᵢ", this);
    subAct->setToolTip("下标：选中文字则应用到选区；无选区则切换输入状态（公式友好）");
    subAct->setCheckable(true);
    connect(subAct, &QAction::triggered, this, &NoteEditor::applySubscript);
    m_subAct = subAct;
    m_moduleBar->addAction(subAct);
    m_moduleBar->addSeparator();

    QAction* aiAct = new QAction("🤖 AI", this);
    aiAct->setToolTip("AI 助手：总结 / 翻译 / 润色 / 解释 / 标题 / 自由提问");
    auto* aiMenu = new QMenu(m_moduleBar);

    // 各 AI 动作带 hover 说明（悬停即可看到用途）
    QAction* actSummarize = aiMenu->addAction(QStringLiteral("✨ 总结要点"), this, [this]() { aiAction("summarize"); });
    actSummarize->setToolTip(QStringLiteral("从选中文字或整篇笔记中提炼核心要点（列表形式）"));
    QAction* actTcn = aiMenu->addAction(QStringLiteral("🌐 翻译成中文"), this, [this]() { aiAction("translate_cn"); });
    actTcn->setToolTip(QStringLiteral("把内容翻译成中文，保持专业准确"));
    QAction* actTen = aiMenu->addAction(QStringLiteral("🌐 翻译成英文"), this, [this]() { aiAction("translate_en"); });
    actTen->setToolTip(QStringLiteral("把内容翻译成英文，保持专业准确"));
    QAction* actPolish = aiMenu->addAction(QStringLiteral("📝 润色改写"), this, [this]() { aiAction("polish"); });
    actPolish->setToolTip(QStringLiteral("让文字更流畅、专业、有条理，原意不变"));
    QAction* actExplain = aiMenu->addAction(QStringLiteral("🧠 通俗解释"), this, [this]() { aiAction("explain"); });
    actExplain->setToolTip(QStringLiteral("用初学者能懂的方式解释，适合啃 RL 概念时用"));
    QAction* actTitle = aiMenu->addAction(QStringLiteral("🏷️ 生成标题"), this, [this]() { aiAction("title"); });
    actTitle->setToolTip(QStringLiteral("为笔记内容生成 3 个标题候选"));
    aiMenu->addSeparator();
    QAction* actFree = aiMenu->addAction(QStringLiteral("💬 自由提问…"), this, [this]() { aiAction("free"); });
    actFree->setToolTip(QStringLiteral("不预设动作，随便问 AI 任何问题"));
    aiMenu->addSeparator();
    QAction* actHistory = aiMenu->addAction(QStringLiteral("🕘 对话历史…"), this, [this]() {
        AiHistoryDialog dlg(this);
        dlg.exec();
    });
    actHistory->setToolTip(QStringLiteral("查看之前所有提问和 AI 的回复记录"));
    aiAct->setMenu(aiMenu);
    m_moduleBar->addAction(aiAct);
}

// ============================================================================
// 内容读写
// ============================================================================
void NoteEditor::setContent(const QString& html)
{
    m_editor->setHtml(html);
    // 强制全量重新高亮：老笔记代码块里的深色文字立即被显示层浅色覆盖
    if (m_highlighter)
        m_highlighter->rehighlight();
    m_modified = false;
    m_dirty = false;
    updateWordCount();
    m_saveLbl->setText(QStringLiteral("✓ 已保存"));
    m_saveLbl->setStyleSheet("color:#10b981;font-size:12px;padding-left:10px;");
}

QString NoteEditor::content() const
{
    return m_editor->toHtml();
}

void NoteEditor::clear()
{
    m_editor->clear();
    m_modified = false;
    m_dirty = false;
    updateWordCount();
}

bool NoteEditor::isEmpty() const
{
    return m_editor->toPlainText().trimmed().isEmpty();
}

int NoteEditor::wordCount() const
{
    return m_editor->toPlainText().size();
}

void NoteEditor::setTitle(const QString& title)
{
    m_title = title;
}

QString NoteEditor::title() const
{
    return m_title;
}

void NoteEditor::applyDefaultFont(const QFont& font)
{
    m_editor->setFont(font);
}

void NoteEditor::findText(const QString& text)
{
    if (text.isEmpty()) return;
    m_editor->find(text);
}

// ============================================================================
// 格式操作
// ============================================================================
void NoteEditor::mergeFormatOnWordOrSelection(const QTextCharFormat& format)
{
    QTextCursor cursor = m_editor->textCursor();
    if (!cursor.hasSelection())
        cursor.select(QTextCursor::WordUnderCursor);
    cursor.mergeCharFormat(format);
    m_editor->mergeCurrentCharFormat(format);
}

void NoteEditor::setCodeBlock()
{
    // 深色代码卡片（VS Code 风格）：
    // 1x1 表格 = 边框 + 内边距 + 深色背景，整体独立成卡
    const QColor codeBg(38, 42, 50);        // 深灰底（固定深色卡片）
    const QColor border(74, 82, 98);        // 深蓝灰边框
    const QColor fg(240, 240, 240);         // 浅色文字（深底必浅字）
    const QColor tagColor(168, 178, 190);   // 语言标签

    QTextCursor cursor = m_editor->textCursor();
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

    if (table) {
        QTextTableCell cell = table->cellAt(0, 0);
        QTextCharFormat cf = cell.format();
        cf.setBackground(codeBg);
        cell.setFormat(cf);

        QTextCursor cc = cell.firstCursorPosition();
        // 单元格内首块：代码块属性 + 语言（供语法高亮/识别/复制删除）
        QTextBlockFormat bf = cc.blockFormat();
        bf.setProperty(kCodeBlockProp, true);
        bf.setProperty(kLangProp, currentLang());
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
        QString lang = currentLang();
        QString commentMark = (lang == QStringLiteral("Python") || lang == QStringLiteral("Shell")
                               || lang == QStringLiteral("SQL"))
                                  ? QStringLiteral("#") : QStringLiteral("//");
        cc.insertText(QStringLiteral("%1 %2 代码块").arg(commentMark, lang), tagFmt);
        cc.insertBlock();   // 新块继承代码块属性

        // 代码输入格式：等宽字体 + 浅色（任何主题都清晰）
        QTextCharFormat codeFmt;
        codeFmt.setFontFamily(QStringLiteral("Consolas"));
        codeFmt.setFontPointSize(12);
        codeFmt.setForeground(fg);
        m_editor->setTextCursor(cc);
        m_editor->setCurrentCharFormat(codeFmt);
    }

    cursor.endEditBlock();
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("code"));
}

void NoteEditor::setNormalBlock()
{
    QTextCursor cursor = m_editor->textCursor();

    // 卡片型代码块内恢复正文：提取代码文本 → 删表格 → 插入为普通正文
    if (QTextTable* t = cursor.currentTable()) {
        QTextBlock firstBlock = t->firstCursorPosition().block();
        if (firstBlock.blockFormat().hasProperty(kCodeBlockProp)) {
            // 收集代码行（跳过语言标签行）
            QStringList lines;
            bool first = true;
            for (QTextBlock b = firstBlock;
                 b.isValid() && b.position() <= t->lastCursorPosition().position();
                 b = b.next()) {
                if (first) { first = false; continue; }
                lines << b.text();
            }
            // 删除表格
            int s = t->firstCursorPosition().position();
            int e = t->lastCursorPosition().position();
            QTextCursor sel(m_editor->document());
            sel.setPosition(s);
            sel.setPosition(qMin(e + 1, m_editor->document()->characterCount() - 1),
                            QTextCursor::KeepAnchor);
            sel.removeSelectedText();
            // 插入正文文本
            sel.insertText(lines.join('\n'));
            resetInputFormat();
            m_editor->setFocus();
            return;
        }
    }

    // 普通段落恢复正文
    cursor.beginEditBlock();
    cursor.setBlockFormat(QTextBlockFormat());
    cursor.select(QTextCursor::BlockUnderCursor);
    cursor.setCharFormat(QTextCharFormat());

    // 重置光标处输入格式（修复退出后字体残留灰白）
    m_editor->setCurrentCharFormat(QTextCharFormat());
    // 恢复文档默认字体
    m_editor->setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 14));

    cursor.clearSelection();
    cursor.endEditBlock();
    m_editor->setTextCursor(cursor);
    m_editor->setFocus();
}

QString NoteEditor::currentLang() const
{
    return m_langCmb ? m_langCmb->currentText() : QStringLiteral("Python");
}

void NoteEditor::insertAnnotation()
{
    // 批注（Word/WPS 风格）：在正文插入 📝 链接标记，点击弹出小窗查看批注
    // 批注内容 URL 编码后存在链接 href 中，随笔记一起保存，不占正文版面
    bool ok = false;
    QString note = getMultiLineInput(QStringLiteral("📝 添加批注"),
                                     QStringLiteral("批注内容（可多行）："), QString(), &ok);
    if (!ok || note.trimmed().isEmpty())
        return;

    QString href = QStringLiteral("annotation:%1")
                       .arg(QString::fromUtf8(QUrl::toPercentEncoding(note.trimmed())));

    QTextCursor cursor = m_editor->textCursor();
    // 醒目的批注标签（橙底白字），点击可查看/编辑
    QColor markBg = isDarkTheme() ? QColor("#f59e0b") : QColor("#d97706");
    cursor.insertHtml(QStringLiteral(
        "<a href=\"%1\" title=\"📝 点击查看 / 编辑批注\" "
        "style=\"color:#ffffff;background:%2;border-radius:5px;padding:1px 7px;"
        "font-weight:700;text-decoration:none;font-size:12px;\">📝 批注</a> ")
        .arg(href, markBg.name()));
    resetInputFormat();
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("annotation"));
}

void NoteEditor::insertHorizontalLine()
{
    // Qt 5.14 块格式不支持边框，用盒线字符实现分割线 → 颜色可随设置调整
    QColor c = settingColor("color_hr", isDarkTheme() ? "#4a5060" : "#d0d5e0");
    QTextCursor cursor = m_editor->textCursor();
    cursor.beginEditBlock();
    QTextCharFormat fmt;
    fmt.setForeground(c);
    fmt.setFontPointSize(8);
    fmt.setFontFamily(QStringLiteral("Microsoft YaHei"));
    cursor.insertText(QStringLiteral("──────────────────────────"), fmt);
    cursor.insertBlock();
    cursor.endEditBlock();
    resetInputFormat();
    m_editor->setFocus();
}

// ============================================================================
// 卡片类模块实现
// ============================================================================
void NoteEditor::insertCallout(const QString& type)
{
    struct CalloutInfo { QString title, icon; QColor bg, border, fg; };
    bool dark = isDarkTheme();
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

    QTextCursor cursor = m_editor->textCursor();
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
        m_editor->setTextCursor(cc);
    }

    cursor.endEditBlock();
    resetInputFormat();
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("callout"));
}

void NoteEditor::insertTableCard()
{
    bool okRow = false, okCol = false;
    int rows = QInputDialog::getInt(this, QStringLiteral("插入表格"),
                                    QStringLiteral("行数:"), 3, 1, 50, 1, &okRow);
    if (!okRow) return;
    int cols = QInputDialog::getInt(this, QStringLiteral("插入表格"),
                                    QStringLiteral("列数:"), 3, 1, 20, 1, &okCol);
    if (!okCol) return;

    bool dark = isDarkTheme();
    QColor borderColor = dark ? QColor(72, 80, 102) : QColor(203, 208, 220);
    QColor headBg     = dark ? QColor(52, 60, 82)  : QColor(244, 246, 250);

    QTextCursor cursor = m_editor->textCursor();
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
        // 光标定位到第一个数据格
        QTextTableCell firstData = table->cellAt(1, 0);
        m_editor->setTextCursor(firstData.firstCursorPosition());
    }
    resetInputFormat();
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("table"));
}

void NoteEditor::insertImageCard()
{
    QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择图片"), QString(),
        QStringLiteral("图片 (*.png *.jpg *.jpeg *.gif *.bmp)"));
    if (path.isEmpty()) return;

    QFile f(path);
    if (!f.open(QFile::ReadOnly)) {
        QMessageBox::warning(this, QStringLiteral("插入图片"), QStringLiteral("无法读取图片文件"));
        return;
    }
    QByteArray data = f.readAll();
    f.close();

    if (data.size() > 5 * 1024 * 1024) {
        QMessageBox::warning(this, QStringLiteral("插入图片"),
                             QStringLiteral("图片超过 5MB，建议压缩后再插入"));
        return;
    }

    QString suffix = QFileInfo(path).suffix().toLower();
    QString mime = (suffix == "jpg" || suffix == "jpeg") ? QStringLiteral("jpeg")
                 : (suffix == "gif") ? QStringLiteral("gif")
                 : (suffix == "bmp") ? QStringLiteral("bmp")
                 : QStringLiteral("png");

    QString html = QStringLiteral("<img src=\"data:image/%1;base64,%2\" />")
                       .arg(mime, QString::fromLatin1(data.toBase64()));
    m_editor->textCursor().insertHtml(html);
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("image"));
}

void NoteEditor::insertLinkCard()
{
    QTextCursor cursor = m_editor->textCursor();
    QString selected = cursor.selectedText().trimmed();

    bool ok = false;
    QString text = QInputDialog::getText(this, QStringLiteral("插入链接"),
                                         QStringLiteral("显示文字:"), QLineEdit::Normal,
                                         selected, &ok);
    if (!ok || text.trimmed().isEmpty()) return;

    QString url = QInputDialog::getText(this, QStringLiteral("插入链接"),
                                        QStringLiteral("URL:"), QLineEdit::Normal,
                                        QStringLiteral("https://"), &ok);
    if (!ok || url.trimmed().isEmpty()) return;

    bool dark = isDarkTheme();
    // 链接颜色可调（默认随主题）
    QColor linkColor = settingColor("color_link", dark ? "#6ea8fe" : "#1a73e8");
    cursor.insertHtml(QStringLiteral("<a href=\"%1\" style=\"color:%2;text-decoration:underline;\">%3</a>")
                          .arg(url.trimmed(), linkColor.name(), text.trimmed().toHtmlEscaped()));
    resetInputFormat();
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("link"));
}

void NoteEditor::insertFormulaCard()
{
    bool dark = isDarkTheme();
    // 公式卡配色随主题（浅色：浅紫底深紫字；暗色：深紫底浅紫字）
    QColor bg  = dark ? QColor(40, 34, 66) : QColor("#f3efff");
    QColor fg  = dark ? QColor("#c3b5f5")  : QColor("#4a3f8f");

    QTextCursor cursor = m_editor->textCursor();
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
    m_editor->setTextCursor(cursor);
    resetInputFormat();
    m_editor->setFocus();
    emit cardInserted(QStringLiteral("formula"));
}

void NoteEditor::insertSymbol(const QString& sym)
{
    m_editor->textCursor().insertText(sym);
    m_editor->setFocus();
}

// ============================================================================
// WPS 式一次性格式：必须选中文字才生效，点击后不保持输入状态
// ============================================================================
void NoteEditor::applyStrikeOut()
{
    QTextCursor c = m_editor->textCursor();
    if (!c.hasSelection()) {
        QToolTip::showText(QCursor::pos(), QStringLiteral("请先选中文字，再应用删除线"));
        return;
    }
    // 选中文字已有删除线 → 取消；否则 → 添加
    bool add = !c.charFormat().fontStrikeOut();
    QTextCharFormat fmt;
    fmt.setFontStrikeOut(add);
    c.mergeCharFormat(fmt);
    resetInputFormat();
    m_editor->setFocus();
}

void NoteEditor::applySuperscript()
{
    // 有选区 → 应用到选区；无选区 → 切换输入状态（WPS 行为，公式输入 x² 友好）
    QTextCharFormat fmt;
    fmt.setVerticalAlignment(m_superAct && m_superAct->isChecked()
                                 ? QTextCharFormat::AlignSuperScript
                                 : QTextCharFormat::AlignNormal);
    QTextCursor c = m_editor->textCursor();
    if (c.hasSelection())
        c.mergeCharFormat(fmt);
    m_editor->mergeCurrentCharFormat(fmt);
    m_editor->setFocus();
}

void NoteEditor::applySubscript()
{
    // 有选区 → 应用到选区；无选区 → 切换输入状态
    QTextCharFormat fmt;
    fmt.setVerticalAlignment(m_subAct && m_subAct->isChecked()
                                 ? QTextCharFormat::AlignSubScript
                                 : QTextCharFormat::AlignNormal);
    QTextCursor c = m_editor->textCursor();
    if (c.hasSelection())
        c.mergeCharFormat(fmt);
    m_editor->mergeCurrentCharFormat(fmt);
    m_editor->setFocus();
}

// ============================================================================
// 主题与颜色设置辅助
// ============================================================================
bool NoteEditor::isDarkTheme() const
{
    return DatabaseManager::instance().getSetting("theme", "light") == "dark";
}

QColor NoteEditor::settingColor(const QString& key, const QString& def) const
{
    QString v = DatabaseManager::instance().getSetting(key, def);
    QColor c(v);
    return c.isValid() ? c : QColor(def);
}

void NoteEditor::resetInputFormat()
{
    // 重置光标处的输入格式，避免卡片标题色/删除线等效果残留到后续输入
    m_editor->setCurrentCharFormat(QTextCharFormat());
}

QString NoteEditor::copyCodeBlock()
{
    QTextBlock b = m_editor->textCursor().block();
    if (!b.blockFormat().hasProperty(kCodeBlockProp))
        return QString();

    // 回退到代码块起点（第一个带代码块标记的块）
    while (b.isValid() && b.blockFormat().hasProperty(kCodeBlockProp)) {
        QTextBlock prev = b.previous();
        if (!prev.isValid() || !prev.blockFormat().hasProperty(kCodeBlockProp))
            break;
        b = prev;
    }

    QStringList lines;
    bool first = true;
    for (QTextBlock it = b;
         it.isValid() && it.blockFormat().hasProperty(kCodeBlockProp);
         it = it.next()) {
        if (first) { first = false; continue; }   // 跳过语言标签行
        lines << it.text();
    }
    // 去掉末尾空行
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();

    QString code = lines.join('\n');
    if (!code.isEmpty()) {
        QApplication::clipboard()->setText(code);
        QToolTip::showText(QCursor::pos(), QStringLiteral("代码块已复制 ✓"));
    } else {
        QToolTip::showText(QCursor::pos(), QStringLiteral("代码块为空"));
    }
    m_editor->setFocus();
    return code;
}

// ============================================================================
// 删除整个代码块 / 整张卡片
// ============================================================================
void NoteEditor::deleteCodeBlock()
{
    QTextCursor c = m_editor->textCursor();
    // 卡片型代码块（表格容器）→ 直接删整张卡片
    if (QTextTable* t = c.currentTable()) {
        deleteTableCard();
        return;
    }
    // 老式连续块（旧笔记）→ 按属性连块删除
    QTextBlock b = c.block();
    if (!b.blockFormat().hasProperty(kCodeBlockProp))
        return;

    // 回退到代码块起点
    while (b.isValid() && b.blockFormat().hasProperty(kCodeBlockProp)) {
        QTextBlock prev = b.previous();
        if (!prev.isValid() || !prev.blockFormat().hasProperty(kCodeBlockProp))
            break;
        b = prev;
    }
    // 找到代码块终点（连续标记的最后一块）
    QTextBlock end = b;
    while (end.next().isValid() && end.next().blockFormat().hasProperty(kCodeBlockProp))
        end = end.next();

    // 整段选中删除（起点 → 终点块末尾，含换行符）
    QTextCursor sel(m_editor->document());
    sel.setPosition(b.position());
    sel.setPosition(end.position() + end.length(), QTextCursor::KeepAnchor);
    sel.removeSelectedText();
    resetInputFormat();
    m_editor->setFocus();
}

void NoteEditor::deleteTableCard()
{
    QTextCursor cursor = m_editor->textCursor();
    QTextTable* table = cursor.currentTable();
    if (!table)
        return;

    if (QMessageBox::question(this, QStringLiteral("删除卡片"),
                              QStringLiteral("确定删除整张卡片吗？此操作不可撤销。"))
        != QMessageBox::Yes)
        return;

    // 删除表格：从表格第一个字符到表格后一个字符（吃掉表格结尾的段落标记）
    int start = table->firstCursorPosition().position();
    int end   = table->lastCursorPosition().position();
    QTextCursor sel(m_editor->document());
    sel.setPosition(start);
    sel.setPosition(qMin(end + 1, m_editor->document()->characterCount() - 1),
                    QTextCursor::KeepAnchor);
    sel.removeSelectedText();
    resetInputFormat();
    m_editor->setFocus();
}

// ============================================================================
// 更新批注内容（找到对应的 📝 标记，替换它的链接 href）
// ============================================================================
void NoteEditor::updateAnnotationHref(const QString& oldHref, const QString& newHref)
{
    QTextDocument* doc = m_editor->document();
    int pos = 0;
    while (pos < doc->characterCount()) {
        QTextCursor c = doc->find(QStringLiteral("📝"), pos);
        if (c.isNull())
            break;
        if (c.charFormat().anchorHref() == oldHref) {
            QTextCharFormat fmt = c.charFormat();
            fmt.setAnchorHref(newHref);
            c.mergeCharFormat(fmt);
            break;
        }
        pos = c.position() + 1;
    }
}

// ============================================================================
// 自绘多行输入框（背景/文字颜色写死在代码里，任何主题都清晰，杜绝白底白字）
// ============================================================================
QString NoteEditor::getMultiLineInput(const QString& title, const QString& label,
                                      const QString& init, bool* ok)
{
    QDialog dlg(this);
    dlg.setWindowTitle(title);
    dlg.setMinimumWidth(430);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(16, 14, 16, 12);
    lay->setSpacing(8);

    auto* lbl = new QLabel(label, &dlg);
    lbl->setStyleSheet(QStringLiteral("font-size:12px;color:%1;")
                           .arg(isDarkTheme() ? "#8a8f9c" : "#666"));
    lay->addWidget(lbl);

    auto* edit = new QPlainTextEdit(&dlg);
    edit->setPlainText(init);
    edit->setMinimumHeight(120);
    // 写死深底浅字：不管亮色/暗色主题、不管系统样式，永远清晰
    edit->setStyleSheet(QStringLiteral(
        "QPlainTextEdit{background:#2d333b;color:#e6e6e6;border:1px solid #444c56;"
        "border-radius:6px;padding:8px;font-size:13px;}"
        "QPlainTextEdit:focus{border:1px solid #6366f1;}"));
    lay->addWidget(edit, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    cancelBtn->setObjectName("btnSecondary");
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(cancelBtn);
    auto* okBtn = new QPushButton(QStringLiteral("确定"), &dlg);
    okBtn->setObjectName("btnPrimary");
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(okBtn);
    lay->addLayout(btnRow);

    if (ok)
        *ok = false;
    if (dlg.exec() == QDialog::Accepted) {
        if (ok)
            *ok = true;
        return edit->toPlainText();
    }
    return init;
}

// ============================================================================
// 目录：点击跳转到文档位置
// ============================================================================
void NoteEditor::jumpToPosition(int pos)
{
    QTextDocument* doc = m_editor->document();
    if (pos < 0 || pos >= doc->characterCount())
        return;
    QTextCursor c(doc);
    c.setPosition(pos);
    m_editor->setTextCursor(c);
    m_editor->ensureCursorVisible();
    m_editor->setFocus();
}

// ============================================================================
// 插入目录：检测标题勾选 + 手动添加 → 插入目录卡片（点击条目跳转）
// ============================================================================
void NoteEditor::insertTableOfContents()
{
    QTextDocument* doc = m_editor->document();
    const bool dark = isDarkTheme();

    // ---- 1. 检测候选标题：非空短行（2~25 字）、不在代码块/卡片表格内 ----
    struct Cand { QString text; int pos; };
    QVector<Cand> cands;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        if (b.blockFormat().hasProperty(kCodeBlockProp))
            continue;
        QString t = b.text().trimmed();
        if (t.size() < 2 || t.size() > 25)
            continue;
        if (t.contains(QChar(0xFFFC)))       // 跳过图片行
            continue;
        QTextCursor probe(doc);
        probe.setPosition(b.position());
        if (probe.currentTable())            // 跳过卡片表格内的文字
            continue;
        cands.append({t, b.position()});
    }

    // ---- 2. 自绘对话框（颜色写死，防白底白字）----
    const QString inputBg   = dark ? QStringLiteral("#262b3a") : QStringLiteral("#ffffff");
    const QString inputFg   = dark ? QStringLiteral("#e8eaf0") : QStringLiteral("#333333");
    const QString inputBd   = dark ? QStringLiteral("#3a4154") : QStringLiteral("#dcd6f0");
    const QString hoverBg   = dark ? QStringLiteral("#333a5e") : QStringLiteral("#eef1ff");

    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("📑 插入目录"));
    dlg.resize(480, 440);
    auto* lay = new QVBoxLayout(&dlg);
    lay->setContentsMargins(16, 14, 16, 12);
    lay->setSpacing(10);

    auto* tip = new QLabel(QStringLiteral("勾选要加入目录的标题（检测到 %1 个，也可手动添加）")
                               .arg(cands.size()), &dlg);
    tip->setStyleSheet(QStringLiteral("color:%1;font-size:12px;")
                           .arg(dark ? "#8a8f9c" : "#666"));
    lay->addWidget(tip);

    auto* list = new QListWidget(&dlg);
    list->setStyleSheet(QStringLiteral(
        "QListWidget{background:%1;color:%2;border:1px solid %3;border-radius:8px;padding:4px;}"
        "QListWidget::item{padding:4px 6px;border-radius:4px;}"
        "QListWidget::item:hover{background:%4;}")
        .arg(inputBg, inputFg, inputBd, hoverBg));
    for (const Cand& c : cands) {
        auto* it = new QListWidgetItem(QStringLiteral("📄 %1").arg(c.text), list);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Checked);
        it->setData(Qt::UserRole, c.pos);
        it->setData(Qt::UserRole + 1, c.text);
    }
    if (cands.isEmpty()) {
        auto* it = new QListWidgetItem(QStringLiteral("（未检测到标题，请在下方手动添加）"), list);
        it->setFlags(Qt::NoItemFlags);
    }
    lay->addWidget(list, 1);

    // 手动添加行
    auto* addRow = new QHBoxLayout();
    auto* addEdit = new QLineEdit(&dlg);
    addEdit->setPlaceholderText(QStringLiteral("输入要加入目录的标题文字…"));
    addEdit->setStyleSheet(QStringLiteral("QLineEdit{background:%1;color:%2;border:1px solid %3;"
                                          "border-radius:6px;padding:6px 10px;}")
                               .arg(inputBg, inputFg, inputBd));
    addRow->addWidget(addEdit, 1);
    auto* addBtn = new QPushButton(QStringLiteral("＋ 添加"), &dlg);
    addBtn->setObjectName("btnSecondary");
    connect(addBtn, &QPushButton::clicked, &dlg, [&]() {
        QString t = addEdit->text().trimmed();
        if (t.isEmpty())
            return;
        auto* it = new QListWidgetItem(QStringLiteral("📄 %1").arg(t), list);
        it->setFlags(it->flags() | Qt::ItemIsUserCheckable);
        it->setCheckState(Qt::Checked);
        it->setData(Qt::UserRole, -1);            // -1 = 手动条目（跳文档开头）
        it->setData(Qt::UserRole + 1, t);
        addEdit->clear();
        list->scrollToBottom();
    });
    addRow->addWidget(addBtn);
    lay->addLayout(addRow);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), &dlg);
    cancelBtn->setObjectName("btnSecondary");
    connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    btnRow->addWidget(cancelBtn);
    auto* okBtn = new QPushButton(QStringLiteral("插入目录"), &dlg);
    okBtn->setObjectName("btnPrimary");
    connect(okBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
    btnRow->addWidget(okBtn);
    lay->addLayout(btnRow);

    if (dlg.exec() != QDialog::Accepted)
        return;

    // ---- 3. 收集选中的条目 (文本, 原位置) ----
    QVector<QPair<QString, int>> items;
    for (int i = 0; i < list->count(); ++i) {
        QListWidgetItem* it = list->item(i);
        if (!(it->flags() & Qt::ItemIsUserCheckable))
            continue;
        if (it->checkState() != Qt::Checked)
            continue;
        items.append(qMakePair(it->data(Qt::UserRole + 1).toString(),
                               it->data(Qt::UserRole).toInt()));
    }
    if (items.isEmpty())
        return;

    // ---- 4. 在光标处插入目录卡片（1x1 表格 + 条目链接）----
    const int P0 = m_editor->textCursor().position();
    const int L0 = doc->characterCount();

    QColor cardBg = dark ? QColor("#262a32") : QColor("#f4f6fa");
    QColor border = dark ? QColor("#3a4154") : QColor("#d0d5e0");
    QColor titleC = dark ? QColor("#a5b4fc") : QColor("#5b3fd4");
    QColor linkC  = dark ? QColor("#6ea8fe") : QColor("#1a73e8");

    QString itemsHtml;
    for (const auto& p : items)
        itemsHtml += QStringLiteral(
            "<a href=\"toc:%1\" style=\"color:%2;text-decoration:none;font-size:13px;\">📄 %3</a><br/>")
            .arg(p.second).arg(linkC.name(), p.first.toHtmlEscaped());

    QString tocHtml = QStringLiteral(
        "<table border=\"1\" cellspacing=\"0\" cellpadding=\"10\" "
        "style=\"width:85%%;border:1px solid %1;border-collapse:collapse;border-radius:8px;\">"
        "<tr><td style=\"background:%2;\">"
        "<span style=\"font-size:13px;font-weight:bold;color:%3;\">📑 目录</span>"
        "<br/><br/>%4"
        "</td></tr></table>")
        .arg(border.name(), cardBg.name(), titleC.name(), itemsHtml);

    QTextCursor c = m_editor->textCursor();
    c.beginEditBlock();
    c.insertHtml(tocHtml);
    c.insertText(QStringLiteral("\n"));
    c.endEditBlock();

    // ---- 5. 修正目录条目位置：目录插入后，原位置 >= P0 的偏移 = 目录长度 ----
    const int offset = doc->characterCount() - L0;
    if (offset > 0) {
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
            for (QTextBlock::iterator it = b.begin(); !it.atEnd(); ++it) {
                QTextFragment frag = it.fragment();
                if (!frag.isValid() || !frag.charFormat().isAnchor())
                    continue;
                QString href = frag.charFormat().anchorHref();
                if (!href.startsWith(QStringLiteral("toc:")))
                    continue;
                bool okNum = false;
                int p = href.mid(4).toInt(&okNum);
                if (!okNum || p < 0 || p < P0)
                    continue;
                QTextCursor cc(doc);
                cc.setPosition(frag.position());
                cc.setPosition(frag.position() + frag.length(), QTextCursor::KeepAnchor);
                QTextCharFormat f = frag.charFormat();
                f.setAnchorHref(QStringLiteral("toc:%1").arg(p + offset));
                cc.mergeCharFormat(f);
            }
        }
    }

    resetInputFormat();
    m_editor->setFocus();
}

// ============================================================================
// AI 助手
// ============================================================================
void NoteEditor::aiAction(const QString& action)
{
    QString text = aiTargetText();
    if (text.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("AI 助手"),
                                 QStringLiteral("当前没有可处理的内容，请先选中文本或输入笔记内容"));
        return;
    }

    QString prompt;
    QString title;
    if (action == "summarize") {
        title = QStringLiteral("✨ 总结要点");
        prompt = QStringLiteral("请用简洁的中文总结以下内容的要点，使用列表形式呈现：\n\n%1").arg(text);
    } else if (action == "translate_cn") {
        title = QStringLiteral("🌐 翻译成中文");
        prompt = QStringLiteral("请将以下内容翻译成中文，保持专业准确、通顺自然：\n\n%1").arg(text);
    } else if (action == "translate_en") {
        title = QStringLiteral("🌐 翻译成英文");
        prompt = QStringLiteral("Please translate the following content into English, keeping it accurate and natural:\n\n%1").arg(text);
    } else if (action == "polish") {
        title = QStringLiteral("📝 润色改写");
        prompt = QStringLiteral("请润色以下文字，使其更流畅、专业、有条理，保持原意不变：\n\n%1").arg(text);
    } else if (action == "explain") {
        title = QStringLiteral("🧠 通俗解释");
        prompt = QStringLiteral("请用通俗易懂、适合初学者理解的方式解释以下内容：\n\n%1").arg(text);
    } else if (action == "title") {
        title = QStringLiteral("🏷️ 生成标题");
        prompt = QStringLiteral("请为以下内容生成 3 个简洁、准确、吸引人的中文标题候选，每个标题单独一行，不要编号：\n\n%1").arg(text);
    } else if (action == "free") {
        bool ok = false;
        QString question = QInputDialog::getMultiLineText(
            this, QStringLiteral("💬 自由提问"), QStringLiteral("你想问什么？"),
            text, &ok);
        if (!ok || question.trimmed().isEmpty())
            return;
        title = QStringLiteral("💬 AI 回答");
        prompt = question.trimmed();
    } else {
        return;
    }

    disconnect(m_ai, &AiAssistant::responseReady, this, nullptr);
    disconnect(m_ai, &AiAssistant::errorOccurred, this, nullptr);
    connect(m_ai, &AiAssistant::responseReady, this,
            [this](const QString& result) { showAiResult(m_pendingTitle, result); });
    connect(m_ai, &AiAssistant::errorOccurred, this, [this](const QString& msg) {
        QMessageBox::warning(this, QStringLiteral("AI 助手"), msg);
    });

    m_pendingTitle = title;
    // 记录提问到对话历史
    DatabaseManager::instance().addAiMessage(QStringLiteral("user"), prompt);
    emit aiBusy();
    m_ai->ask(prompt);
}

QString NoteEditor::aiTargetText() const
{
    QString text;
    QTextCursor c = m_editor->textCursor();
    if (c.hasSelection()) {
        text = c.selectedText();
        text.replace(QChar(0x2029), QChar('\n'));
        text.replace(QChar(0x2028), QChar('\n'));
    } else {
        text = m_editor->toPlainText();
    }
    text = text.trimmed();
    if (text.size() > 8000)
        text = text.left(8000) + QStringLiteral("\n...[内容过长，已截断]");
    return text;
}

void NoteEditor::showAiResult(const QString& title, const QString& result)
{
    // 记录 AI 回复到对话历史
    DatabaseManager::instance().addAiMessage(QStringLiteral("assistant"), result);

    auto* dlg = new AiDialog(title, result, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    connect(dlg, &AiDialog::insertRequested, this, [this](const QString& t) {
        m_editor->textCursor().insertText(t);
        m_editor->setFocus();
    });
    connect(dlg, &AiDialog::replaceRequested, this, [this](const QString& t) {
        QTextCursor c = m_editor->textCursor();
        if (!c.hasSelection())
            c.select(QTextCursor::Document);
        c.insertText(t);
        m_editor->setFocus();
    });
    emit aiDone();
    dlg->show();
}

// ============================================================================
// 格式状态同步
// ============================================================================
void NoteEditor::onCurrentCharFormatChanged(const QTextCharFormat& fmt)
{
    fontChanged(fmt.font());
    colorChanged(fmt.foreground().color());
    // 同步上标/下标按钮状态（光标停在上下标文字上时按钮亮起）
    if (m_superAct)
        m_superAct->setChecked(fmt.verticalAlignment() == QTextCharFormat::AlignSuperScript);
    if (m_subAct)
        m_subAct->setChecked(fmt.verticalAlignment() == QTextCharFormat::AlignSubScript);
}

void NoteEditor::onCursorPositionChanged()
{
    alignmentChanged(m_editor->alignment());
    updateCursorPos();
}

void NoteEditor::fontChanged(const QFont& f)
{
    m_fontCmb->setCurrentFont(f);
    m_sizeCmb->setCurrentText(QString::number(qRound(f.pointSizeF())));
}

void NoteEditor::colorChanged(const QColor& c)
{
    m_textColor = c;
}

void NoteEditor::alignmentChanged(Qt::Alignment a)
{
    Q_UNUSED(a);
}

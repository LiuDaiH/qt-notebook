#include "MascotDialog.h"

#include <QListWidget>
#include <QTextEdit>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QSplitter>

#include "AiAssistant.h"

// ============================================================================
// 内置知识库：问题（关键词匹配）→ 答案
// ============================================================================
namespace {

struct FaqItem {
    QStringList keywords;   // 命中任一关键词即回答
    QString     answer;
};

const QVector<FaqItem> kFaq = {
    {{QStringLiteral("代码"), QStringLiteral("代码块")},
     QStringLiteral("① 工具栏「</> 代码块」或右键 → 代码块，当前段落变成深色代码卡片。\n"
                    "② 写代码时按 Tab 自动缩进 4 空格，Enter 自动延续缩进。\n"
                    "③ 写完点工具栏「A 正文」恢复普通段落。\n"
                    "④ 代码块上方还能选语言（Python/C++/Java…）。")},
    {{QStringLiteral("图片"), QStringLiteral("截图"), QStringLiteral("粘贴")},
     QStringLiteral("两种方式：\n"
                    "① 工具栏「🖼 图片」选择本地图片文件。\n"
                    "② 截图后直接在笔记里 Ctrl+V 粘贴（自动嵌入）。\n"
                    "图片会以 base64 嵌进笔记，跟数据库一起备份，不怕丢。")},
    {{QStringLiteral("AI"), QStringLiteral("助手"), QStringLiteral("key"), QStringLiteral("api")},
     QStringLiteral("① 工具 → 设置 → AI 助手，填 API Key（DeepSeek/OpenAI 兼容都行）。\n"
                    "② 点「🔌 测试连接」验证配置。\n"
                    "③ 回到笔记选中文字，点「🤖 AI」→ 总结/翻译/润色/解释/生成标题。\n"
                    "没有 Key 也没关系，我现在也能答内置问题～")},
    {{QStringLiteral("导出"), QStringLiteral("markdown"), QStringLiteral("md"), QStringLiteral("html")},
     QStringLiteral("菜单「文件 → 导出」：\n"
                    "① 导出当前笔记为 Markdown / TXT / HTML。\n"
                    "② 导出当前分类全部笔记（批量，自动按分类建文件夹）。\n"
                    "③ 导入：文件 → 导入笔记文件（.md / .txt）。")},
    {{QStringLiteral("命名"), QStringLiteral("模板"), QStringLiteral("文件名")},
     QStringLiteral("工具 → 设置 → 命名，改模板即可。\n"
                    "可用变量：{date}日期 {time}时间 {category}分类 {seq}序号 {title}标题 {prefix}前缀 {suffix}后缀。\n"
                    "示例：{date}_{title} → 2026-08-16_DQN笔记\n"
                    "新建笔记时右下角有实时预览。")},
    {{QStringLiteral("主题"), QStringLiteral("亮色"), QStringLiteral("暗色"), QStringLiteral("皮肤")},
     QStringLiteral("工具 → 设置 → 通用 → 主题：亮色 / 暗色。\n"
                    "同一个页面还能给我换形象（机器人/小猫/小狗/幽灵）和配色哦！")},
    {{QStringLiteral("数据"), QStringLiteral("备份"), QStringLiteral("数据库"), QStringLiteral("存储")},
     QStringLiteral("所有笔记都存在一个 SQLite 文件 notebook.db 里（可执行文件同目录）。\n"
                    "备份 = 复制这一个文件；换电脑 = 拷贝过去即可。\n"
                    "设置 → 通用里可以一键打开数据文件所在目录。")},
    {{QStringLiteral("保存"), QStringLiteral("自动保存")},
     QStringLiteral("① 自动保存：默认每 3 分钟自动保存一次（设置里可调间隔）。\n"
                    "② 手动保存：工具栏「💾 保存」或 Ctrl+S。\n"
                    "③ 切换笔记/关闭窗口都会自动保存。\n"
                    "编辑器底部有「✓ 已保存 / ● 未保存」标记。")},
    {{QStringLiteral("新建"), QStringLiteral("创建")},
     QStringLiteral("① 工具栏「＋ 新建」或 Ctrl+N。\n"
                    "② 输入标题、选分类，右下角实时预览自动生成的文件名。\n"
                    "③ 创建后直接开写，会自动保存。")},
    {{QStringLiteral("删除"), QStringLiteral("回收站")},
     QStringLiteral("① 选中笔记点「🗑 删除」→ 进入回收站（可恢复）。\n"
                    "② 回收站视图（左侧树）里可「↩ 恢复」或「✕ 彻底删除」。\n"
                    "③ 「清空回收站」会永久删除所有回收站笔记，慎用！")},
    {{QStringLiteral("收藏"), QStringLiteral("星标")},
     QStringLiteral("① 工具栏「☆ 收藏」把笔记加星。\n"
                    "② 左侧「⭐ 收藏」查看所有收藏笔记。\n"
                    "③ 收藏的笔记在列表里带 ★ 标记。")},
    {{QStringLiteral("战报"), QStringLiteral("统计"), QStringLiteral("字数"), QStringLiteral("7天")},
     QStringLiteral("帮助菜单 → 「📊 近期 7 天战报」，或右键我选「近期 7 天战报」。\n"
                    "会展示最近 7 天每天的写作字数柱状图 + 汇总统计。\n"
                    "另外编辑器底部有实时字数（带颜色），写满 400/800/1200 字我会庆祝哦！")},
    {{QStringLiteral("保存"), QStringLiteral("未保存")},
     QStringLiteral("编辑器底部有状态标记：\n"
                    "● 未保存（红）= 有改动还没存；✓ 已保存（绿）= 已同步。\n"
                    "随时按 Ctrl+S 手动保存，或等自动保存。")},
};

} // namespace

// ============================================================================
MascotDialog::MascotDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("🤖 问我问题"));
    resize(640, 420);

    m_ai = new AiAssistant(this);

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    // 顶部说明
    auto* tip = new QLabel(QStringLiteral("点左侧问题，或直接输入你的问题（配置 AI Key 后我还能叫 AI 帮你）"), this);
    tip->setStyleSheet("color:#888;font-size:12px;");
    layout->addWidget(tip);

    // 左右分栏
    auto* splitter = new QSplitter(Qt::Horizontal, this);

    m_questionList = new QListWidget(splitter);
    m_questionList->setMinimumWidth(190);
    const QStringList questions = {
        QStringLiteral("代码块怎么用？"),
        QStringLiteral("怎么插入图片？"),
        QStringLiteral("AI 助手怎么配？"),
        QStringLiteral("怎么导出笔记？"),
        QStringLiteral("自动命名怎么改？"),
        QStringLiteral("怎么换主题和形象？"),
        QStringLiteral("数据存在哪？"),
        QStringLiteral("保存机制是什么？"),
        QStringLiteral("怎么新建笔记？"),
        QStringLiteral("删除和回收站？"),
        QStringLiteral("收藏怎么用？"),
        QStringLiteral("近期战报怎么看？"),
    };
    for (const QString& q : questions)
        m_questionList->addItem(q);
    connect(m_questionList, &QListWidget::currentRowChanged,
            this, &MascotDialog::onQuestionClicked);
    splitter->addWidget(m_questionList);

    m_answerEdit = new QTextEdit(splitter);
    m_answerEdit->setReadOnly(true);
    m_answerEdit->setPlaceholderText(QStringLiteral("选择问题或输入问题后点「提问」…"));
    splitter->addWidget(m_answerEdit);
    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    // 底部：自由提问 + 按钮
    auto* bottom = new QHBoxLayout();
    bottom->setSpacing(8);
    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(QStringLiteral("随便问点什么…"));
    connect(m_input, &QLineEdit::returnPressed, this, &MascotDialog::onAsk);
    bottom->addWidget(m_input, 1);

    auto* askBtn = new QPushButton(QStringLiteral("提问"), this);
    askBtn->setObjectName("btnPrimary");
    connect(askBtn, &QPushButton::clicked, this, &MascotDialog::onAsk);
    bottom->addWidget(askBtn);

    auto* closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    closeBtn->setObjectName("btnSecondary");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    bottom->addWidget(closeBtn);
    layout->addLayout(bottom);

    // 默认选中第一个问题
    m_questionList->setCurrentRow(0);
}

// ============================================================================
void MascotDialog::onQuestionClicked(int row)
{
    if (row < 0) return;
    QString q = m_questionList->item(row)->text();
    showAnswer(answerFor(q));
}

void MascotDialog::onAsk()
{
    QString q = m_input->text().trimmed();
    if (q.isEmpty())
        return;

    // 1) 内置知识库命中
    QString a = answerFor(q);
    if (!a.isEmpty()) {
        showAnswer(a);
        return;
    }

    // 2) 配置了 AI → 让 AI 回答
    if (m_ai->hasApiKey()) {
        m_answerEdit->setPlainText(QStringLiteral("🤖 正在呼叫 AI 思考中…"));
        disconnect(m_ai, &AiAssistant::responseReady, this, nullptr);
        disconnect(m_ai, &AiAssistant::errorOccurred, this, nullptr);
        connect(m_ai, &AiAssistant::responseReady, this,
                [this](const QString& result) { showAnswer(result); });
        connect(m_ai, &AiAssistant::errorOccurred, this,
                [this](const QString& msg) {
                    showAnswer(QStringLiteral("AI 呼叫失败：\n%1").arg(msg));
                });
        m_ai->ask(q);
        return;
    }

    // 3) 兜底提示
    showAnswer(QStringLiteral(
        "这个问题超出我的知识库啦 🤔\n\n"
        "你可以：\n"
        "① 换个说法试试（比如问「代码块」「导出」）；\n"
        "② 配置 AI Key 后，我可以叫 AI 回答任何问题：\n"
        "   工具 → 设置 → AI 助手 → 填 Key → 测试连接。"));
}

// ============================================================================
QString MascotDialog::answerFor(const QString& question) const
{
    const QString q = question.toLower();
    for (const FaqItem& item : kFaq) {
        for (const QString& kw : item.keywords) {
            if (q.contains(kw.toLower()))
                return item.answer;
        }
    }
    return QString();
}

void MascotDialog::showAnswer(const QString& text)
{
    m_answerEdit->setPlainText(text);
    m_answerEdit->moveCursor(QTextCursor::Start);
}

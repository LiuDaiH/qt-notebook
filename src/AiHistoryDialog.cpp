#include "AiHistoryDialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QMessageBox>
#include <QScrollBar>
#include <QFrame>

#include "DatabaseManager.h"

// ============================================================================
AiHistoryDialog::AiHistoryDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("🕘 AI 对话历史"));
    setMinimumSize(560, 480);
    resize(600, 520);

    auto* root = new QVBoxLayout(this);
    root->setSpacing(8);
    root->setContentsMargins(12, 10, 12, 10);

    // 顶部：标题 + 清空按钮
    const bool dark = DatabaseManager::instance().getSetting("theme", "light") == "dark";
    auto* topRow = new QHBoxLayout();
    auto* title = new QLabel(QStringLiteral("💬 你与 AI 的对话记录"), this);
    title->setStyleSheet(QStringLiteral("font-size:14px;font-weight:700;color:%1;")
                             .arg(dark ? "#a5b4fc" : "#5b3fd4"));
    topRow->addWidget(title);
    topRow->addStretch();
    m_clearBtn = new QPushButton(QStringLiteral("🗑 清空历史"), this);
    m_clearBtn->setObjectName("btnSecondary");
    connect(m_clearBtn, &QPushButton::clicked, this, [this]() {
        if (QMessageBox::question(this, QStringLiteral("清空历史"),
                                  QStringLiteral("确定删除全部 AI 对话记录吗？此操作不可恢复。"))
            == QMessageBox::Yes) {
            DatabaseManager::instance().clearAiHistory();
            reload();
        }
    });
    topRow->addWidget(m_clearBtn);
    root->addLayout(topRow);

    // 消息列表
    m_list = new QListWidget(this);
    m_list->setSelectionMode(QAbstractItemView::NoSelection);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setStyleSheet(
        "QListWidget{background:transparent;}"
        "QListWidget::item{border:none;padding:2px 0;background:transparent;}");
    root->addWidget(m_list, 1);

    // 底部说明
    auto* hint = new QLabel(QStringLiteral(
        "💡 对话记录保存在本地数据库，AI 请求与回复会自动归档。"), this);
    hint->setStyleSheet(QStringLiteral("color:%1;font-size:11px;")
                            .arg(dark ? "#7a7f8c" : "#999"));
    root->addWidget(hint);

    reload();
}

// ============================================================================
void AiHistoryDialog::reload()
{
    m_list->clear();
    auto history = DatabaseManager::instance().aiHistory(300);
    if (history.isEmpty()) {
        const bool dark = DatabaseManager::instance().getSetting("theme", "light") == "dark";
        auto* item = new QListWidgetItem(m_list);
        item->setSizeHint(QSize(0, 120));
        auto* empty = new QLabel(QStringLiteral(
            "还没有 AI 对话记录。\n\n"
            "在编辑器里选中文字 → 🤖 AI 按钮 → 选择功能，\n"
            "每次提问和 AI 的回复都会显示在这里。"), m_list);
        empty->setAlignment(Qt::AlignCenter);
        empty->setStyleSheet(QStringLiteral("color:%1;font-size:13px;line-height:1.6;")
                                 .arg(dark ? "#7a7f8c" : "#aaa"));
        m_list->setItemWidget(item, empty);
        return;
    }

    for (const auto& m : history)
        buildBubble(m_list, m.role, m.content, m.time);

    // 滚动到底部（最新消息）
    m_list->scrollToBottom();
}

// ============================================================================
void AiHistoryDialog::buildBubble(QListWidget* list, const QString& role,
                                  const QString& content, const QString& time)
{
    const bool isUser = (role == QStringLiteral("user"));
    const bool dark = DatabaseManager::instance().getSetting("theme", "light") == "dark";

    auto* item = new QListWidgetItem(list);
    item->setSizeHint(QSize(0, 0));   // 由 bubble 的实际高度决定

    auto* row = new QWidget(list);
    auto* rowLay = new QHBoxLayout(row);
    rowLay->setContentsMargins(4, 2, 4, 2);
    rowLay->setSpacing(8);

    auto* bubble = new QFrame(row);
    bubble->setMinimumWidth(140);
    bubble->setMaximumWidth(430);
    // 气泡配色（主题自适应）：
    //   用户 = 蓝色系（亮暗都清晰）；AI = 亮色浅灰紫底深字 / 暗色深底浅字
    QString bubbleStyle = isUser
        ? QStringLiteral("background:%1;border-radius:12px;padding:8px 12px;")
              .arg(dark ? QStringLiteral("#4338ca") : QStringLiteral("#4a6cf7"))
        : QStringLiteral("background:%1;border-radius:12px;padding:8px 12px;")
              .arg(dark ? QStringLiteral("#2a2f3a") : QStringLiteral("#f0edf8"));
    bubble->setStyleSheet(bubbleStyle);

    auto* bl = new QVBoxLayout(bubble);
    bl->setContentsMargins(0, 0, 0, 0);
    bl->setSpacing(3);

    // 头部：角色 + 时间
    auto* head = new QLabel(isUser
        ? QStringLiteral("🧑 你 · %1").arg(time)
        : QStringLiteral("🤖 AI · %1").arg(time), bubble);
    head->setStyleSheet(QStringLiteral(
        "font-size:10px;color:%1;").arg(isUser ? "#c7d2fe" : "#8a8f9c"));
    bl->addWidget(head);

    // 内容（颜色随气泡背景变化，保证对比度）
    auto* body = new QLabel(content, bubble);
    body->setWordWrap(true);
    body->setTextInteractionFlags(Qt::TextSelectableByMouse);
    body->setStyleSheet(QStringLiteral(
        "font-size:13px;color:%1;background:transparent;")
        .arg(isUser ? QStringLiteral("#ffffff")
                    : dark ? QStringLiteral("#d8dbe2") : QStringLiteral("#333333")));
    bl->addWidget(body);

    // 对齐：用户靠右，AI 靠左
    if (isUser) {
        rowLay->addStretch(1);
        rowLay->addWidget(bubble, 0, Qt::AlignTop);
    } else {
        rowLay->addWidget(bubble, 0, Qt::AlignTop);
        rowLay->addStretch(1);
    }

    list->setItemWidget(item, row);

    // 根据内容估算高度（QLabel 换行后需要给足高度）
    int approxLines = qMax(1, int(content.length() / 34.0) + 1);
    item->setSizeHint(QSize(0, 34 + approxLines * 18));
}

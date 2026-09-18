#include "AiDialog.h"

#include <QTextEdit>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QApplication>
#include <QClipboard>

#include "AiHistoryDialog.h"

// ============================================================================
AiDialog::AiDialog(const QString& title, const QString& result, QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(title);
    setMinimumSize(520, 380);

    auto* layout = new QVBoxLayout(this);

    m_statusLbl = new QLabel(QStringLiteral("🤖 AI 回复"), this);
    m_statusLbl->setStyleSheet("font-size:13px;font-weight:600;color:#5b3fd4;");
    layout->addWidget(m_statusLbl);

    m_resultEdit = new QTextEdit(this);
    m_resultEdit->setPlainText(result);
    m_resultEdit->setReadOnly(true);
    m_resultEdit->setMinimumHeight(240);
    layout->addWidget(m_resultEdit, 1);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();

    auto* historyBtn = new QPushButton(QStringLiteral("🕘 历史"), this);
    historyBtn->setObjectName("btnSecondary");
    historyBtn->setToolTip(QStringLiteral("查看之前所有提问和 AI 的回复记录"));
    connect(historyBtn, &QPushButton::clicked, this, [this]() {
        AiHistoryDialog dlg(this);
        dlg.exec();
    });
    btnRow->addWidget(historyBtn);

    auto* copyBtn = new QPushButton(QStringLiteral("📋 复制"), this);
    copyBtn->setObjectName("btnSecondary");
    connect(copyBtn, &QPushButton::clicked, this, [this]() {
        QApplication::clipboard()->setText(m_resultEdit->toPlainText());
    });
    btnRow->addWidget(copyBtn);

    m_insertBtn = new QPushButton(QStringLiteral("↓ 插入笔记"), this);
    m_insertBtn->setObjectName("btnSecondary");
    connect(m_insertBtn, &QPushButton::clicked, this, [this]() {
        emit insertRequested(m_resultEdit->toPlainText());
        accept();
    });
    btnRow->addWidget(m_insertBtn);

    m_replaceBtn = new QPushButton(QStringLiteral("⇄ 替换选中"), this);
    m_replaceBtn->setObjectName("btnPrimary");
    connect(m_replaceBtn, &QPushButton::clicked, this, [this]() {
        emit replaceRequested(m_resultEdit->toPlainText());
        accept();
    });
    btnRow->addWidget(m_replaceBtn);

    auto* closeBtn = new QPushButton(QStringLiteral("关闭"), this);
    closeBtn->setObjectName("btnSecondary");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(closeBtn);

    layout->addLayout(btnRow);
}

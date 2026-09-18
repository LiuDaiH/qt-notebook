#include "TagBar.h"

#include <QLineEdit>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QScrollArea>
#include <QCompleter>
#include <QStringListModel>

// ============================================================================
TagBar::TagBar(QWidget* parent)
    : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(4);

    // 输入行
    auto* inputRow = new QHBoxLayout();
    inputRow->setSpacing(4);
    m_input = new QLineEdit(this);
    m_input->setPlaceholderText(QStringLiteral("添加标签，回车确认…"));
    m_input->setMaxLength(20);
    connect(m_input, &QLineEdit::returnPressed, this, [this]() {
        QString t = m_input->text().trimmed();
        if (!t.isEmpty()) {
            emit tagAdded(t);
            m_input->clear();
        }
    });
    m_addBtn = new QPushButton(QStringLiteral("+"), this);
    m_addBtn->setFixedSize(24, 24);
    m_addBtn->setToolTip(QStringLiteral("添加标签"));
    connect(m_addBtn, &QPushButton::clicked, this, [this]() {
        QString t = m_input->text().trimmed();
        if (!t.isEmpty()) {
            emit tagAdded(t);
            m_input->clear();
        }
    });
    inputRow->addWidget(m_input, 1);
    inputRow->addWidget(m_addBtn);
    outer->addLayout(inputRow);

    // chips 滚动区
    m_scroll = new QScrollArea(this);
    m_scroll->setWidgetResizable(true);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->setFixedHeight(56);

    auto* chipsHost = new QWidget(m_scroll);
    m_chipsLayout = new QHBoxLayout(chipsHost);
    m_chipsLayout->setContentsMargins(2, 2, 2, 2);
    m_chipsLayout->setSpacing(4);
    m_chipsLayout->addStretch();
    m_scroll->setWidget(chipsHost);
    outer->addWidget(m_scroll);
}

// ============================================================================
void TagBar::setTags(const QStringList& tags)
{
    m_tags = tags;
    rebuild();
}

void TagBar::setAllTags(const QStringList& tags)
{
    m_allTags = tags;
    if (!m_allTags.isEmpty()) {
        auto* completer = new QCompleter(m_allTags, m_input);
        completer->setCaseSensitivity(Qt::CaseInsensitive);
        completer->setFilterMode(Qt::MatchContains);
        m_input->setCompleter(completer);
    }
}

QStringList TagBar::currentTags() const { return m_tags; }

void TagBar::clear()
{
    m_tags.clear();
    rebuild();
}

// ============================================================================
void TagBar::rebuild()
{
    // 清除旧的 chips（保留 stretch）
    while (m_chipsLayout->count() > 1) {
        QLayoutItem* item = m_chipsLayout->takeAt(0);
        if (item->widget()) {
            item->widget()->deleteLater();
        }
        delete item;
    }

    for (const QString& tag : m_tags) {
        auto* chip = new QWidget(m_chipsLayout->parentWidget());
        auto* h = new QHBoxLayout(chip);
        h->setContentsMargins(2, 2, 2, 2);
        h->setSpacing(0);

        auto* btn = new QPushButton(QStringLiteral("#%1").arg(tag), chip);
        btn->setObjectName("tagChip");
        btn->setCursor(Qt::PointingHandCursor);
        btn->setToolTip(QStringLiteral("点击查看该标签的笔记"));
        connect(btn, &QPushButton::clicked, this, [this, tag]() { emit tagClicked(tag); });

        auto* del = new QPushButton(QStringLiteral("×"), chip);
        del->setObjectName("tagDel");
        del->setFixedSize(16, 16);
        del->setToolTip(QStringLiteral("移除标签"));
        connect(del, &QPushButton::clicked, this, [this, tag]() { emit tagRemoved(tag); });

        h->addWidget(btn);
        h->addWidget(del);
        m_chipsLayout->insertWidget(m_chipsLayout->count() - 1, chip);
    }
}

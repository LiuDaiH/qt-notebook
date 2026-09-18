#include "NoteDialog.h"

#include <QLineEdit>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QInputDialog>

#include "DatabaseManager.h"
#include "NameGenerator.h"

// ============================================================================
NoteDialog::NoteDialog(QWidget* parent, int preselectCategoryId)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("新建笔记"));
    setMinimumWidth(420);

    auto* layout = new QVBoxLayout(this);

    // 表单
    auto* form = new QFormLayout();
    form->setSpacing(10);

    m_titleEdit = new QLineEdit(this);
    m_titleEdit->setPlaceholderText(QStringLiteral("笔记标题（可留空，自动补“新笔记”）"));
    connect(m_titleEdit, &QLineEdit::textChanged, this, &NoteDialog::updatePreview);
    form->addRow(QStringLiteral("标题:"), m_titleEdit);

    // 分类下拉（含快速新建）
    m_categoryCmb = new QComboBox(this);
    QVector<Category> cats = DatabaseManager::instance().allCategories();
    m_categoryCmb->addItem(QStringLiteral("未分类"), 0);
    for (const Category& c : cats)
        m_categoryCmb->addItem(c.name, c.id);
    int idx = m_categoryCmb->findData(preselectCategoryId);
    if (idx >= 0)
        m_categoryCmb->setCurrentIndex(idx);

    auto* catRow = new QHBoxLayout();
    catRow->addWidget(m_categoryCmb, 1);
    auto* newCatBtn = new QPushButton(QStringLiteral("新建分类…"), this);
    connect(newCatBtn, &QPushButton::clicked, this, [this]() {
        bool ok = false;
        QString name = QInputDialog::getText(this, QStringLiteral("新建分类"),
                                             QStringLiteral("分类名称:"), QLineEdit::Normal, QString(), &ok);
        if (ok && !name.trimmed().isEmpty()) {
            int newId = DatabaseManager::instance().addCategory(name.trimmed());
            m_categoryCmb->addItem(name.trimmed(), newId);
            m_categoryCmb->setCurrentIndex(m_categoryCmb->count() - 1);
            updatePreview();
        }
    });
    catRow->addWidget(newCatBtn);
    form->addRow(QStringLiteral("分类:"), catRow);

    connect(m_categoryCmb, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { updatePreview(); });
    layout->addLayout(form);

    // 命名模板与预览
    auto* tmplBox = new QVBoxLayout();
    m_templateLbl = new QLabel(this);
    m_templateLbl->setWordWrap(true);
    m_templateLbl->setStyleSheet("color:#777;font-size:12px;");
    tmplBox->addWidget(m_templateLbl);

    m_previewLbl = new QLabel(this);
    m_previewLbl->setWordWrap(true);
    m_previewLbl->setStyleSheet(
        "background:#f0f7ff;border:1px solid #cfe3ff;border-radius:6px;"
        "padding:8px;font-family:Consolas,monospace;font-size:13px;color:#1a5fb4;");
    tmplBox->addWidget(m_previewLbl);
    layout->addLayout(tmplBox);

    // 按钮
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    cancelBtn->setObjectName("btnSecondary");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(cancelBtn);
    m_okBtn = new QPushButton(QStringLiteral("创建笔记"), this);
    m_okBtn->setObjectName("btnPrimary");
    m_okBtn->setDefault(true);
    connect(m_okBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(m_okBtn);
    layout->addLayout(btnRow);

    updatePreview();
}

// ============================================================================
void NoteDialog::updatePreview()
{
    QString templ = DatabaseManager::instance().getSetting(
        "name_template", QStringLiteral("{date}_{title}"));
    QString prefix = DatabaseManager::instance().getSetting("name_prefix");
    QString suffix = DatabaseManager::instance().getSetting("name_suffix");

    m_templateLbl->setText(QStringLiteral("命名模板：%1").arg(templ));

    int catId = m_categoryCmb->currentData().toInt();
    QString catName = m_categoryCmb->currentText();

    QString name = NameGenerator::preview(templ, m_titleEdit->text(), catName, catId, prefix, suffix);
    m_previewLbl->setText(QStringLiteral("将生成：\n%1").arg(name));
}

// ============================================================================
QString NoteDialog::generatedName() const
{
    QString templ = DatabaseManager::instance().getSetting(
        "name_template", QStringLiteral("{date}_{title}"));
    QString prefix = DatabaseManager::instance().getSetting("name_prefix");
    QString suffix = DatabaseManager::instance().getSetting("name_suffix");

    int catId = m_categoryCmb->currentData().toInt();
    QString catName = m_categoryCmb->currentText();
    return NameGenerator::generate(templ, m_titleEdit->text(), catName, catId, prefix, suffix);
}

int NoteDialog::categoryId() const
{
    return m_categoryCmb->currentData().toInt();
}

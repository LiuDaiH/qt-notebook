#include "SettingsDialog.h"

#include <QLineEdit>
#include <QLabel>
#include <QSpinBox>
#include <QComboBox>
#include <QFontComboBox>
#include <QTabWidget>
#include <QPushButton>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QFileDialog>
#include <QDir>
#include <QDesktopServices>
#include <QUrl>
#include <QApplication>
#include <QFileInfo>
#include <QDoubleSpinBox>
#include <QColorDialog>
#include <QColor>

#include "DatabaseManager.h"
#include "NameGenerator.h"
#include "AiAssistant.h"

// ============================================================================
SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("设置"));
    setMinimumSize(480, 400);

    // 当前主题（决定颜色项默认值）
    bool isDark = DatabaseManager::instance().getSetting("theme", "light") == "dark";

    auto* layout = new QVBoxLayout(this);
    m_tabs = new QTabWidget(this);

    // ============ Tab 1: 命名 ============
    auto* nameTab = new QWidget(m_tabs);
    auto* nameForm = new QFormLayout(nameTab);
    nameForm->setSpacing(12);

    m_templateEdit = new QLineEdit(nameTab);
    m_templateEdit->setPlaceholderText(QStringLiteral("{date}_{title}"));
    connect(m_templateEdit, &QLineEdit::textChanged, this, &SettingsDialog::updatePreview);

    auto* tmplRow = new QHBoxLayout();
    tmplRow->addWidget(m_templateEdit, 1);
    auto* helpBtn = new QPushButton(QStringLiteral("变量说明"), nameTab);
    connect(helpBtn, &QPushButton::clicked, this, [this]() {
        QMessageBox::information(this, QStringLiteral("命名模板变量"), NameGenerator::helpText());
    });
    tmplRow->addWidget(helpBtn);
    nameForm->addRow(QStringLiteral("命名模板:"), tmplRow);

    m_prefixEdit = new QLineEdit(nameTab);
    connect(m_prefixEdit, &QLineEdit::textChanged, this, &SettingsDialog::updatePreview);
    nameForm->addRow(QStringLiteral("前缀 ({prefix}):"), m_prefixEdit);

    m_suffixEdit = new QLineEdit(nameTab);
    connect(m_suffixEdit, &QLineEdit::textChanged, this, &SettingsDialog::updatePreview);
    nameForm->addRow(QStringLiteral("后缀 ({suffix}):"), m_suffixEdit);

    m_previewLbl = new QLabel(nameTab);
    m_previewLbl->setWordWrap(true);
    m_previewLbl->setStyleSheet(
        "background:#f0f7ff;border:1px solid #cfe3ff;border-radius:6px;"
        "padding:8px;font-family:Consolas,monospace;color:#1a5fb4;");
    nameForm->addRow(QStringLiteral("预览:"), m_previewLbl);

    auto* hint = new QLabel(QStringLiteral("提示：在新建笔记对话框中也可看到实时预览效果。"), nameTab);
    hint->setStyleSheet("color:#999;font-size:12px;");
    nameForm->addRow(QString(), hint);

    m_tabs->addTab(nameTab, QStringLiteral("命名"));

    // ============ Tab 2: 通用 ============
    auto* genTab = new QWidget(m_tabs);
    auto* genForm = new QFormLayout(genTab);
    genForm->setSpacing(12);

    m_autosaveSpin = new QSpinBox(genTab);
    m_autosaveSpin->setRange(1, 60);
    m_autosaveSpin->setSuffix(QStringLiteral(" 分钟"));
    genForm->addRow(QStringLiteral("自动保存间隔:"), m_autosaveSpin);

    m_themeCmb = new QComboBox(genTab);
    m_themeCmb->addItem(QStringLiteral("亮色（清爽）"), QStringLiteral("light"));
    m_themeCmb->addItem(QStringLiteral("暗色（护眼）"), QStringLiteral("dark"));
    genForm->addRow(QStringLiteral("主题:"), m_themeCmb);

    m_fontCmb = new QFontComboBox(genTab);
    genForm->addRow(QStringLiteral("默认字体:"), m_fontCmb);

    m_fontSizeSpin = new QSpinBox(genTab);
    m_fontSizeSpin->setRange(8, 40);
    m_fontSizeSpin->setSuffix(QStringLiteral(" pt"));
    genForm->addRow(QStringLiteral("默认字号:"), m_fontSizeSpin);

    auto* pathRow = new QHBoxLayout();
    m_pathLbl = new QLabel(genTab);
    m_pathLbl->setWordWrap(true);
    m_pathLbl->setText(DatabaseManager::instance().databasePath());
    m_pathLbl->setStyleSheet("color:#666;font-size:12px;");
    pathRow->addWidget(m_pathLbl, 1);
    auto* openBtn = new QPushButton(QStringLiteral("打开目录"), genTab);
    connect(openBtn, &QPushButton::clicked, this, &SettingsDialog::openDataDir);
    pathRow->addWidget(openBtn);
    genForm->addRow(QStringLiteral("数据文件:"), pathRow);

    // 吉祥物形象
    m_mascotRoleCmb = new QComboBox(genTab);
    m_mascotRoleCmb->addItem(QStringLiteral("🤖 机器人"), 0);
    m_mascotRoleCmb->addItem(QStringLiteral("🐱 小猫"), 1);
    m_mascotRoleCmb->addItem(QStringLiteral("🐶 小狗"), 2);
    m_mascotRoleCmb->addItem(QStringLiteral("👻 幽灵"), 3);
    genForm->addRow(QStringLiteral("小人形象:"), m_mascotRoleCmb);

    m_mascotColorCmb = new QComboBox(genTab);
    m_mascotColorCmb->addItem(QStringLiteral("经典蓝"), QStringLiteral("blue"));
    m_mascotColorCmb->addItem(QStringLiteral("樱花粉"), QStringLiteral("pink"));
    m_mascotColorCmb->addItem(QStringLiteral("薄荷绿"), QStringLiteral("green"));
    m_mascotColorCmb->addItem(QStringLiteral("活力橙"), QStringLiteral("orange"));
    genForm->addRow(QStringLiteral("小人配色:"), m_mascotColorCmb);

    m_tabs->addTab(genTab, QStringLiteral("通用"));

    // ============ Tab 3: 外观颜色 ============
    auto* colorTab = new QWidget(m_tabs);
    auto* colorForm = new QFormLayout(colorTab);
    colorForm->setSpacing(14);

    // 分割线颜色
    m_colorHrBtn = makeColorButton("color_hr",
                                   isDark ? "#4a5060" : "#d0d5e0");
    m_colorHrBtn->setToolTip(QStringLiteral("编辑器内「— 分割线」的颜色"));
    colorForm->addRow(QStringLiteral("分割线:"), m_colorHrBtn);

    // 链接颜色
    m_colorLinkBtn = makeColorButton("color_link",
                                     isDark ? "#6ea8fe" : "#1a73e8");
    m_colorLinkBtn->setToolTip(QStringLiteral("编辑器内超链接文字的颜色"));
    colorForm->addRow(QStringLiteral("链接文字:"), m_colorLinkBtn);

    // 代码块背景色
    m_colorCodeBgBtn = makeColorButton("color_codebg", "#282c34");
    m_colorCodeBgBtn->setToolTip(QStringLiteral("「</> 代码块」卡片的背景颜色"));
    colorForm->addRow(QStringLiteral("代码块背景:"), m_colorCodeBgBtn);

    auto* colorHint = new QLabel(QStringLiteral(
        "提示：以上颜色应用于笔记正文中的分割线、超链接和代码块卡片。\n"
        "删除线颜色跟随文字颜色（在格式栏「A」中调整）。"), colorTab);
    colorHint->setWordWrap(true);
    colorHint->setStyleSheet("color:#888;font-size:12px;background:#f5f5f8;"
                             "border:1px solid #e0e0e8;border-radius:8px;padding:10px;");
    colorForm->addRow(QString(), colorHint);

    m_tabs->addTab(colorTab, QStringLiteral("外观"));

    // ============ Tab 4: AI 助手 ============
    auto* aiTab = new QWidget(m_tabs);
    auto* aiForm = new QFormLayout(aiTab);
    aiForm->setSpacing(12);

    m_aiUrlEdit = new QLineEdit(aiTab);
    m_aiUrlEdit->setPlaceholderText(QStringLiteral("https://api.deepseek.com"));
    aiForm->addRow(QStringLiteral("API Base URL:"), m_aiUrlEdit);

    m_aiKeyEdit = new QLineEdit(aiTab);
    m_aiKeyEdit->setEchoMode(QLineEdit::Password);
    m_aiKeyEdit->setPlaceholderText(QStringLiteral("sk-..."));
    aiForm->addRow(QStringLiteral("API Key:"), m_aiKeyEdit);

    m_aiModelEdit = new QLineEdit(aiTab);
    m_aiModelEdit->setPlaceholderText(QStringLiteral("deepseek-chat"));
    aiForm->addRow(QStringLiteral("模型:"), m_aiModelEdit);

    m_aiTempSpin = new QDoubleSpinBox(aiTab);
    m_aiTempSpin->setRange(0.0, 2.0);
    m_aiTempSpin->setSingleStep(0.1);
    m_aiTempSpin->setValue(0.7);
    aiForm->addRow(QStringLiteral("温度(0-2):"), m_aiTempSpin);

    auto* aiHint = new QLabel(QStringLiteral(
        "🤖 AI 助手需要自备 API Key，支持任何 OpenAI 兼容接口（DeepSeek / 通义 / Kimi / OpenAI 等）。\n"
        "配置后即可在编辑器中选中文本，使用 🤖 AI 按钮进行总结、翻译、润色、解释等操作。"),
        aiTab);
    aiHint->setWordWrap(true);
    aiHint->setStyleSheet("color:#888;font-size:12px;background:#f5f2ff;border:1px solid #e6ddff;border-radius:8px;padding:10px;");
    aiForm->addRow(QString(), aiHint);

    // 测试连接
    auto* testBtn = new QPushButton(QStringLiteral("🔌 测试连接"), aiTab);
    testBtn->setObjectName("btnSecondary");
    connect(testBtn, &QPushButton::clicked, this, [this]() {
        saveSettings();   // 先把表单写入数据库
        auto* ai = new AiAssistant(this);
        connect(ai, &AiAssistant::responseReady, this, [this, ai](const QString& result) {
            QMessageBox::information(this, QStringLiteral("连接测试"),
                                     QStringLiteral("✅ 连接成功！AI 回复：\n%1").arg(result.left(200)));
            ai->deleteLater();
        });
        connect(ai, &AiAssistant::errorOccurred, this, [this, ai](const QString& msg) {
            QMessageBox::warning(this, QStringLiteral("连接测试"),
                                 QStringLiteral("❌ 连接失败：\n%1").arg(msg));
            ai->deleteLater();
        });
        ai->ask(QStringLiteral("请只回复四个字：连接成功"));
    });
    aiForm->addRow(QString(), testBtn);

    m_tabs->addTab(aiTab, QStringLiteral("AI 助手"));
    layout->addWidget(m_tabs);

    // ============ 按钮 ============
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* cancelBtn = new QPushButton(QStringLiteral("取消"), this);
    cancelBtn->setObjectName("btnSecondary");
    connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
    btnRow->addWidget(cancelBtn);
    auto* okBtn = new QPushButton(QStringLiteral("保存"), this);
    okBtn->setObjectName("btnPrimary");
    okBtn->setDefault(true);
    connect(okBtn, &QPushButton::clicked, this, [this]() {
        saveSettings();
        accept();
    });
    btnRow->addWidget(okBtn);
    layout->addLayout(btnRow);

    // ============ 加载当前值 ============
    DatabaseManager& db = DatabaseManager::instance();
    m_templateEdit->setText(db.getSetting("name_template", QStringLiteral("{date}_{title}")));
    m_prefixEdit->setText(db.getSetting("name_prefix"));
    m_suffixEdit->setText(db.getSetting("name_suffix"));
    m_autosaveSpin->setValue(db.getSetting("autosave_interval", "3").toInt());

    QString theme = db.getSetting("theme", "light");
    int ti = m_themeCmb->findData(theme);
    m_themeCmb->setCurrentIndex(ti >= 0 ? ti : 0);

    m_fontCmb->setCurrentFont(QFont(db.getSetting("default_font", "微软雅黑")));
    m_fontSizeSpin->setValue(db.getSetting("default_font_size", "14").toInt());

    // 吉祥物形象
    int roleIdx = m_mascotRoleCmb->findData(db.getSetting("mascot_role", "0").toInt());
    m_mascotRoleCmb->setCurrentIndex(roleIdx >= 0 ? roleIdx : 0);
    int cIdx = m_mascotColorCmb->findData(db.getSetting("mascot_color", "blue"));
    m_mascotColorCmb->setCurrentIndex(cIdx >= 0 ? cIdx : 0);

    // AI 配置
    m_aiUrlEdit->setText(db.getSetting("ai_base_url", QStringLiteral("https://api.deepseek.com")));
    m_aiKeyEdit->setText(db.getSetting("ai_api_key"));
    m_aiModelEdit->setText(db.getSetting("ai_model", QStringLiteral("deepseek-chat")));
    m_aiTempSpin->setValue(db.getSetting("ai_temperature", "0.7").toDouble());

    updatePreview();
}

// ============================================================================
void SettingsDialog::updatePreview()
{
    QString templ = m_templateEdit->text().trimmed();
    if (templ.isEmpty()) templ = QStringLiteral("{date}_{title}");
    QString name = NameGenerator::preview(templ, QStringLiteral("示例笔记"),
                                          QStringLiteral("RL"), 0,
                                          m_prefixEdit->text(), m_suffixEdit->text());
    m_previewLbl->setText(name);
}

// ============================================================================
// 外观颜色按钮：显示色块 + 颜色名，点击弹出取色器
// ============================================================================
QPushButton* SettingsDialog::makeColorButton(const QString& key, const QString& def)
{
    auto* btn = new QPushButton(this);
    btn->setObjectName("btnSecondary");
    btn->setFixedWidth(160);
    btn->setCursor(Qt::PointingHandCursor);
    QColor c = DatabaseManager::instance().getSetting(key, def);
    if (!c.isValid()) c = QColor(def);
    // 关联按钮与设置键、当前颜色值（保存时才写入数据库）
    btn->setProperty("colorKey", key);
    btn->setProperty("colorValue", c.name());
    connect(btn, &QPushButton::clicked, this, [this, btn]() { pickColor(btn->property("colorKey").toString(), btn); });
    // 初始化按钮外观
    QString style = QStringLiteral(
        "QPushButton{background:%1;border:1px solid #c8c4d8;border-radius:8px;"
        "color:%2;font-weight:600;padding:6px 12px;text-align:left;}")
        .arg(c.name(),
             (c.lightness() > 128) ? QStringLiteral("#333333") : QStringLiteral("#ffffff"));
    btn->setStyleSheet(style);
    btn->setText(QStringLiteral("●  %1").arg(c.name().toUpper()));
    return btn;
}

void SettingsDialog::pickColor(const QString& key, QPushButton* btn)
{
    QColor cur(DatabaseManager::instance().getSetting(key, QStringLiteral("#d0d5e0")));
    if (!cur.isValid()) cur = QColor(QStringLiteral("#d0d5e0"));
    QColor c = QColorDialog::getColor(cur, this, QStringLiteral("选择颜色"));
    if (!c.isValid()) return;
    btn->setProperty("colorValue", c.name());
    QString style = QStringLiteral(
        "QPushButton{background:%1;border:1px solid #c8c4d8;border-radius:8px;"
        "color:%2;font-weight:600;padding:6px 12px;text-align:left;}")
        .arg(c.name(),
             (c.lightness() > 128) ? QStringLiteral("#333333") : QStringLiteral("#ffffff"));
    btn->setStyleSheet(style);
    btn->setText(QStringLiteral("●  %1").arg(c.name().toUpper()));
}

void SettingsDialog::saveSettings()
{
    DatabaseManager& db = DatabaseManager::instance();
    db.setSetting("name_template", m_templateEdit->text().trimmed());
    db.setSetting("name_prefix", m_prefixEdit->text().trimmed());
    db.setSetting("name_suffix", m_suffixEdit->text().trimmed());
    db.setSetting("autosave_interval", QString::number(m_autosaveSpin->value()));
    db.setSetting("theme", m_themeCmb->currentData().toString());
    db.setSetting("default_font", m_fontCmb->currentFont().family());
    db.setSetting("default_font_size", QString::number(m_fontSizeSpin->value()));

    // AI 配置
    db.setSetting("ai_base_url", m_aiUrlEdit->text().trimmed());
    db.setSetting("ai_api_key", m_aiKeyEdit->text().trimmed());
    db.setSetting("ai_model", m_aiModelEdit->text().trimmed());
    db.setSetting("ai_temperature", QString::number(m_aiTempSpin->value()));

    // 吉祥物形象
    db.setSetting("mascot_role", QString::number(m_mascotRoleCmb->currentData().toInt()));
    db.setSetting("mascot_color", m_mascotColorCmb->currentData().toString());

    // 外观颜色
    db.setSetting("color_hr", m_colorHrBtn->property("colorValue").toString());
    db.setSetting("color_link", m_colorLinkBtn->property("colorValue").toString());
    db.setSetting("color_codebg", m_colorCodeBgBtn->property("colorValue").toString());
}

void SettingsDialog::openDataDir()
{
    QString dir = QFileInfo(DatabaseManager::instance().databasePath()).absolutePath();
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

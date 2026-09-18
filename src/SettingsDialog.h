#pragma once

#include <QDialog>

class QLineEdit;
class QLabel;
class QSpinBox;
class QDoubleSpinBox;
class QComboBox;
class QFontComboBox;
class QTabWidget;
class QPushButton;
class QColor;

// ============================================================================
// SettingsDialog - 设置中心
// 命名模板 / 前缀后缀 / 自动保存 / 主题 / 默认字体 / 数据路径 / 外观颜色
// ============================================================================
class SettingsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* parent = nullptr);

private slots:
    void updatePreview();
    void saveSettings();
    void openDataDir();

private:
    QPushButton* makeColorButton(const QString& key, const QString& def);
    void pickColor(const QString& key, QPushButton* btn);

    QTabWidget*    m_tabs = nullptr;

    // 命名
    QLineEdit*     m_templateEdit = nullptr;
    QLineEdit*     m_prefixEdit = nullptr;
    QLineEdit*     m_suffixEdit = nullptr;
    QLabel*        m_previewLbl = nullptr;

    // 通用
    QSpinBox*      m_autosaveSpin = nullptr;
    QComboBox*     m_themeCmb = nullptr;
    QFontComboBox* m_fontCmb = nullptr;
    QSpinBox*      m_fontSizeSpin = nullptr;
    QLabel*        m_pathLbl = nullptr;

    // AI 助手
    QLineEdit*      m_aiUrlEdit = nullptr;
    QLineEdit*      m_aiKeyEdit = nullptr;
    QLineEdit*      m_aiModelEdit = nullptr;
    QDoubleSpinBox* m_aiTempSpin = nullptr;

    // 吉祥物形象
    QComboBox*      m_mascotRoleCmb = nullptr;
    QComboBox*      m_mascotColorCmb = nullptr;

    // 外观颜色（分割线 / 链接 / 代码块背景）
    QPushButton*    m_colorHrBtn = nullptr;
    QPushButton*    m_colorLinkBtn = nullptr;
    QPushButton*    m_colorCodeBgBtn = nullptr;
};

#pragma once

#include <QDialog>
#include <QVector>
#include <QPair>

class QLabel;

// ============================================================================
// LearningDashboard - 学习仪表盘
// 总体学习状态统计 + 各分类学习进度条（学习伴侣核心视图）
// ============================================================================
class LearningDashboard : public QDialog
{
    Q_OBJECT
public:
    explicit LearningDashboard(QWidget* parent = nullptr);
};

#pragma once

#include <QDialog>
#include <QVector>

class QLabel;

// ============================================================================
// StatsDialog - 近期 7 天写作战报
// 柱状图展示每日字数 + 摘要统计
// ============================================================================
class StatsDialog : public QDialog
{
    Q_OBJECT
public:
    explicit StatsDialog(QWidget* parent = nullptr);

    // 单日统计（供柱状图使用）
    struct DayStat {
        QString date;      // MM-dd
        int     words = 0;
        int     notes = 0;
    };

private:
    QVector<DayStat> m_stats;   // 7 天（旧→新）
    QLabel* m_summaryLbl = nullptr;
};

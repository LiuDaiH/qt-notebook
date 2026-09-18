#include "StatsDialog.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QDate>
#include <QPushButton>

#include "DatabaseManager.h"

// ============================================================================
// BarChart - 柱状图（自绘）
// ============================================================================
namespace {

class BarChart : public QWidget
{
public:
    BarChart(const QVector<StatsDialog::DayStat>& stats, QWidget* parent)
        : QWidget(parent), m_stats(stats)
    {
        setMinimumHeight(230);
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int w = width(), h = height();
        const int padL = 40, padR = 14, padT = 26, padB = 36;
        const int plotW = w - padL - padR;
        const int plotH = h - padT - padB;
        const int n = m_stats.size();
        if (n == 0) return;

        int maxWords = 1;
        for (const auto& s : m_stats)
            maxWords = qMax(maxWords, s.words);

        // 网格线（3 档）+ 刻度
        for (int i = 0; i <= 3; ++i) {
            int y = padT + plotH - plotH * i / 3;
            p.setPen(QPen(QColor(205, 208, 222, 90), 1));
            p.drawLine(padL, y, w - padR, y);
            p.setPen(QColor(150, 155, 175));
            p.drawText(QRect(0, y - 8, padL - 8, 16), Qt::AlignRight,
                       QString::number(maxWords * i / 3));
        }

        // 柱子
        const qreal gap = 14;
        const qreal barW = (plotW - gap * (n - 1)) / n;
        int maxIdx = 0;
        for (int i = 1; i < n; ++i)
            if (m_stats[i].words > m_stats[maxIdx].words) maxIdx = i;

        for (int i = 0; i < n; ++i) {
            qreal x = padL + i * (barW + gap);
            qreal bh = m_stats[i].words == 0 ? 3
                                             : plotH * m_stats[i].words / double(maxWords);
            qreal y = padT + plotH - bh;

            QLinearGradient g(x, y, x + barW, padT + plotH);
            if (i == maxIdx && m_stats[i].words > 0) {
                g.setColorAt(0, QColor(255, 180, 90));
                g.setColorAt(1, QColor(240, 120, 80));
            } else {
                g.setColorAt(0, QColor(110, 150, 255));
                g.setColorAt(1, QColor(124, 92, 240));
            }
            p.setBrush(g);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(x, y, barW, bh), 4, 4);

            // 柱顶字数
            if (m_stats[i].words > 0) {
                p.setPen(QColor(90, 95, 115));
                QFont f = p.font();
                f.setPointSize(8);
                p.setFont(f);
                p.drawText(QRectF(x, y - 15, barW, 14), Qt::AlignCenter,
                           QString::number(m_stats[i].words));
            }

            // 底部日期
            p.setPen(QColor(140, 145, 165));
            p.drawText(QRectF(x, padT + plotH + 6, barW, 20), Qt::AlignCenter,
                       m_stats[i].date);
        }
    }

private:
    QVector<StatsDialog::DayStat> m_stats;
};

} // namespace

// ============================================================================
StatsDialog::StatsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("📊 近期 7 天战报"));
    setMinimumSize(540, 360);

    // ---- 统计最近 7 天（旧→新）----
    const QDate today = QDate::currentDate();
    for (int i = 6; i >= 0; --i) {
        DayStat s;
        s.date = today.addDays(-i).toString("MM-dd");
        m_stats.append(s);
    }
    QVector<Note> notes = DatabaseManager::instance().allNotes();
    int totalWords = 0, activeDays = 0, maxWords = 0;
    QString maxDay;
    for (const Note& n : notes) {
        if (n.updatedAt.size() < 10) continue;
        QDate d = QDate::fromString(n.updatedAt.left(10), "yyyy-MM-dd");
        if (!d.isValid()) continue;
        int daysBack = today.daysTo(d);       // 负数=过去
        if (daysBack > 0 || daysBack < -6) continue;
        int idx = 6 + daysBack;               // 映射 0..6
        int w = n.plainText().size();
        m_stats[idx].words += w;
        m_stats[idx].notes += 1;
    }
    for (const DayStat& s : m_stats) {
        totalWords += s.words;
        if (s.words > 0) ++activeDays;
        if (s.words > maxWords) { maxWords = s.words; maxDay = s.date; }
    }

    // ---- UI ----
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(10);

    auto* title = new QLabel(QStringLiteral("最近 7 天，你写了 %1 字 ✍️").arg(totalWords), this);
    title->setStyleSheet("font-size:15px;font-weight:700;color:#5b3fd4;");
    layout->addWidget(title);

    auto* chart = new BarChart(m_stats, this);
    layout->addWidget(chart, 1);

    m_summaryLbl = new QLabel(
        QStringLiteral("📅 活跃 %1 天 · 🏅 最勤奋 %2（%3 字）")
            .arg(activeDays).arg(maxDay).arg(maxWords),
        this);
    m_summaryLbl->setStyleSheet("color:#666;font-size:12px;");
    layout->addWidget(m_summaryLbl);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* closeBtn = new QPushButton(QStringLiteral("好的，继续写！"), this);
    closeBtn->setObjectName("btnPrimary");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(closeBtn);
    layout->addLayout(btnRow);
}

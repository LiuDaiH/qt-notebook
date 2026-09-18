#include "LearningDashboard.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QScrollArea>
#include <QWidget>

#include "DatabaseManager.h"
#include "Note.h"

// ============================================================================
// ProgressBar - 自绘圆角进度条
// ============================================================================
namespace {

class ProgressBar : public QWidget
{
public:
    ProgressBar(QWidget* parent) : QWidget(parent)
    {
        setFixedHeight(16);
        setMinimumWidth(120);
    }

    void setProgress(int cur, int total, const QString& color)
    {
        m_cur = cur;
        m_total = qMax(1, total);
        m_color = color;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const qreal w = width(), h = height();

        // 轨道
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(210, 214, 226, 140));
        p.drawRoundedRect(QRectF(0, 0, w, h), h / 2, h / 2);

        // 进度
        qreal ratio = m_total > 0 ? qreal(m_cur) / m_total : 0.0;
        if (ratio > 0.01) {
            QColor c(m_color);
            p.setBrush(c);
            p.drawRoundedRect(QRectF(0, 0, w * qMin(1.0, ratio), h), h / 2, h / 2);
        }
    }

private:
    int m_cur = 0;
    int m_total = 1;
    QString m_color;
};

} // namespace

// ============================================================================
LearningDashboard::LearningDashboard(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("📊 学习仪表盘"));
    setMinimumSize(560, 460);
    setAttribute(Qt::WA_DeleteOnClose);

    DatabaseManager& db = DatabaseManager::instance();
    const bool dark = db.getSetting("theme", "light") == "dark";

    auto* root = new QVBoxLayout(this);
    root->setSpacing(12);
    root->setContentsMargins(20, 18, 20, 16);

    // ---- 标题 ----
    auto* title = new QLabel(QStringLiteral("📊 学习仪表盘"), this);
    title->setStyleSheet(QStringLiteral("font-size:18px;font-weight:700;color:%1;")
                             .arg(dark ? "#a5b4fc" : "#5b3fd4"));
    root->addWidget(title);

    auto* subtitle = new QLabel(QStringLiteral("把笔记按学习状态标记好，进度一目了然"), this);
    subtitle->setStyleSheet("color:#8a8f9c;font-size:12px;");
    root->addWidget(subtitle);

    // ---- 总体统计 ----
    QMap<int, int> counts = db.studyStatusCounts();
    int total = 0, mastered = 0, learning = 0, review = 0;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
        total += it.value();
        if (it.key() == StudyStatus::Mastered) mastered = it.value();
        else if (it.key() == StudyStatus::Learning) learning = it.value();
        else if (it.key() == StudyStatus::Review) review = it.value();
    }
    int unstarted = total - mastered - learning - review;
    double mastery = total > 0 ? 100.0 * mastered / total : 0.0;

    auto* statRow = new QHBoxLayout();
    statRow->setSpacing(10);
    struct Stat { QString icon, label, color; };
    const QVector<Stat> stats = {
        {QStringLiteral("📌"), QStringLiteral("未学 %1").arg(unstarted), dark ? "#8a8f9c" : "#9aa0ab"},
        {QStringLiteral("📖"), QStringLiteral("学习中 %1").arg(learning), dark ? "#58c4dd" : "#0e7490"},
        {QStringLiteral("✅"), QStringLiteral("已掌握 %1").arg(mastered), dark ? "#4ade80" : "#15803d"},
        {QStringLiteral("🔄"), QStringLiteral("待复习 %1").arg(review), dark ? "#fbbf24" : "#b45309"},
    };
    for (const Stat& s : stats) {
        auto* box = new QLabel(this);
        box->setAlignment(Qt::AlignCenter);
        box->setStyleSheet(QStringLiteral(
            "background:%1;border-radius:10px;padding:10px 4px;font-size:12px;color:%2;")
            .arg(dark ? "#2a2f3a" : "#f4f5fa", s.color));
        box->setText(QStringLiteral("%1\n%2").arg(s.icon, s.label));
        statRow->addWidget(box, 1);
    }
    root->addLayout(statRow);

    // 掌握率
    auto* masteryLbl = new QLabel(QStringLiteral(
        "🏆 整体掌握率 <b style='font-size:16px;color:%1;'>%2%</b>（%3 / %4 篇笔记）")
        .arg(dark ? "#4ade80" : "#15803d")
        .arg(QString::number(mastery, 'f', 0))
        .arg(mastered).arg(total), this);
    masteryLbl->setStyleSheet("font-size:13px;color:#666;");
    root->addWidget(masteryLbl);

    // ---- 各分类进度 ----
    auto* secTitle = new QLabel(QStringLiteral("各分类学习进度"), this);
    secTitle->setStyleSheet(QStringLiteral("font-size:14px;font-weight:700;color:%1;")
                                .arg(dark ? "#e8eaf0" : "#333"));
    root->addWidget(secTitle);

    QVector<QPair<QString, QVector<int>>> catStats = db.categoryStudyStats();
    if (catStats.isEmpty()) {
        auto* empty = new QLabel(QStringLiteral("还没有笔记。创建笔记后，右键笔记即可标记学习状态。"), this);
        empty->setWordWrap(true);
        empty->setStyleSheet("color:#999;font-size:12px;padding:20px 0;");
        root->addWidget(empty);
    } else {
        auto* scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        auto* container = new QWidget(scroll);
        auto* v = new QVBoxLayout(container);
        v->setContentsMargins(0, 0, 6, 0);
        v->setSpacing(8);

        for (const auto& pair : catStats) {
            const QString& catName = pair.first;
            const QVector<int>& st = pair.second;   // [total, mastered, learning, review, unstarted]
            int totalN = st[0];
            int masteredN = st[1];

            auto* row = new QWidget(container);
            auto* rl = new QHBoxLayout(row);
            rl->setContentsMargins(0, 0, 0, 0);
            rl->setSpacing(10);

            auto* nameLbl = new QLabel(catName, row);
            nameLbl->setStyleSheet(QStringLiteral("font-size:13px;font-weight:600;color:%1;min-width:70px;")
                                       .arg(dark ? "#e8eaf0" : "#333"));
            rl->addWidget(nameLbl, 0, Qt::AlignVCenter);

            auto* bar = new ProgressBar(row);
            QString barColor = dark ? "#6366f1" : "#6a5cff";
            bar->setProgress(masteredN, totalN, barColor);
            rl->addWidget(bar, 1);

            auto* numLbl = new QLabel(QStringLiteral("✅%1 / %2")
                                          .arg(masteredN).arg(totalN), row);
            numLbl->setStyleSheet("color:#8a8f9c;font-size:12px;");
            rl->addWidget(numLbl, 0, Qt::AlignVCenter);

            v->addWidget(row);
        }
        v->addStretch();
        scroll->setWidget(container);
        root->addWidget(scroll, 1);
    }

    // ---- 提示 + 关闭 ----
    auto* hint = new QLabel(QStringLiteral(
        "💡 在笔记列表上右键 →「学习状态」即可标记。\n"
        "建议流转：未学 → 学习中 → 已掌握 → 待复习（定期回顾）"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet("color:#8a8f9c;font-size:12px;background:#f5f4fa;"
                        "border-radius:8px;padding:10px;");
    root->addWidget(hint);

    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    auto* closeBtn = new QPushButton(QStringLiteral("继续学习 💪"), this);
    closeBtn->setObjectName("btnPrimary");
    connect(closeBtn, &QPushButton::clicked, this, &QDialog::accept);
    btnRow->addWidget(closeBtn);
    root->addLayout(btnRow);
}

#include "MainWindow.h"

#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QListWidget>
#include <QListWidgetItem>
#include <QLineEdit>
#include <QLabel>
#include <QSplitter>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMenuBar>
#include <QMenu>
#include <QToolBar>
#include <QStatusBar>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QTimer>
#include <QCloseEvent>
#include <QFile>
#include <QTextStream>
#include <QDateTime>
#include <QDir>
#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QUrl>
#include <QStyle>
#include <QFileInfo>
#include <QEvent>
#include <QCursor>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGraphicsOpacityEffect>
#include <QPropertyAnimation>
#include <QStackedWidget>
#include <QFrame>
#include <QScrollArea>
#include <QPushButton>
#include <QGridLayout>
#include <QPainter>
#include <QTimer>
#include <QtMath>
#include <cmath>
#include <functional>

#include "DatabaseManager.h"
#include "NoteEditor.h"
#include "NoteDialog.h"
#include "SettingsDialog.h"
#include "TagBar.h"
#include "NameGenerator.h"
#include "StatsDialog.h"
#include "MascotDialog.h"
#include "LearningDashboard.h"

// ============================================================================
// 特殊树项 id（负数避免与分类 id 冲突）
// ============================================================================
static const int kItemAll       = -1;
static const int kItemFavorite  = -2;
static const int kItemTrash     = -3;

// 笔记拖拽用的自定义 MIME 类型（拖动笔记到分类树 = 重新归类）
static const char* kNoteMimeType = "application/x-notebook-notes";

// ============================================================================
// NoteListWidget - 笔记列表
//  拖动时只带"笔记 id"（默认的 model 数据列表太长，且拿不到稳定的 id）
// ============================================================================
class NoteListWidget : public QListWidget
{
public:
    using QListWidget::QListWidget;

protected:
    QMimeData* mimeData(const QList<QListWidgetItem*> items) const override
    {
        auto* md = new QMimeData();
        QStringList ids;
        for (QListWidgetItem* it : items) {
            if (!it) continue;
            int id = it->data(Qt::UserRole).toInt();
            if (id > 0)
                ids << QString::number(id);
        }
        if (ids.isEmpty()) {
            delete md;
            return nullptr;
        }
        md->setData(kNoteMimeType, ids.join(',').toUtf8());
        return md;
    }
};

// ============================================================================
// CategoryTreeWidget - 分类树
//  接受从笔记列表拖过来的笔记：落到分类上 = 移入该分类，落到「全部笔记」= 移出分类
// ============================================================================
class CategoryTreeWidget : public QTreeWidget
{
public:
    using QTreeWidget::QTreeWidget;

    // 回调：目标分类 id（0 = 未分类）+ 被拖的笔记 id 列表
    std::function<void(int, QVector<int>)> notesDropped;

protected:
    int dropTargetCategory(const QPoint& pos, bool* valid) const
    {
        if (valid) *valid = false;
        QTreeWidgetItem* item = itemAt(pos);
        if (!item)
            return -1;
        QString type = item->data(0, Qt::UserRole + 1).toString();
        if (type == "cat") {
            int cid = item->data(0, Qt::UserRole).toInt();
            if (cid > 0 && valid) *valid = true;
            return cid;
        }
        if (type == "all") {          // 拖到「全部笔记」= 移出分类
            if (valid) *valid = true;
            return 0;
        }
        return -1;                    // 收藏 / 回收站 不接受
    }

    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->mimeData()->hasFormat(kNoteMimeType)) {
            event->setDropAction(Qt::MoveAction);
            event->accept();
            return;
        }
        QTreeWidget::dragEnterEvent(event);
    }

    void dragMoveEvent(QDragMoveEvent* event) override
    {
        if (event->mimeData()->hasFormat(kNoteMimeType)) {
            QTreeWidgetItem* item = itemAt(event->pos());
            setCurrentItem(item);       // 高亮候选分类，看得见要落到哪
            bool valid = false;
            dropTargetCategory(event->pos(), &valid);
            if (valid) {
                event->setDropAction(Qt::MoveAction);
                event->accept();
            } else {
                event->ignore();
            }
            return;
        }
        QTreeWidget::dragMoveEvent(event);
    }

    void dropEvent(QDropEvent* event) override
    {
        if (event->mimeData()->hasFormat(kNoteMimeType)) {
            bool valid = false;
            int cid = dropTargetCategory(event->pos(), &valid);
            if (!valid) {
                event->ignore();
                return;
            }
            QVector<int> ids;
            const QStringList parts = QString::fromUtf8(event->mimeData()->data(kNoteMimeType))
                                          .split(QLatin1Char(','));
            for (const QString& p : parts) {
                if (!p.trimmed().isEmpty())
                    ids.append(p.toInt());
            }
            event->setDropAction(Qt::MoveAction);
            event->accept();
            if (!ids.isEmpty() && notesDropped)
                notesDropped(cid, ids);
            return;
        }
        QTreeWidget::dropEvent(event);
    }
};

// ============================================================================
// BorderGlowWidget - 宽渐变彩色相框（替代 4px 细边框）
// 边缘 12px 渐变向内晕开，颜色随字数变化，中央内容不受影响
// ============================================================================
class BorderGlowWidget : public QWidget
{
public:
    explicit BorderGlowWidget(QWidget* parent)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
    }

    void setColor(const QColor& c)
    {
        m_color = c;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int w = width(), h = height();
        const int bw = 12;                 // 边框带宽

        QColor base = m_color;
        base.setAlpha(150);                // 边缘浓度
        QColor t0 = base;
        t0.setAlpha(0);

        // 四边渐变（边缘实 → 内部透明）
        QLinearGradient top(0, 0, 0, bw);
        top.setColorAt(0, base); top.setColorAt(1, t0);
        p.fillRect(QRect(0, 0, w, bw), top);

        QLinearGradient bot(0, h, 0, h - bw);
        bot.setColorAt(0, base); bot.setColorAt(1, t0);
        p.fillRect(QRect(0, h - bw, w, bw), bot);

        QLinearGradient left(0, 0, bw, 0);
        left.setColorAt(0, base); left.setColorAt(1, t0);
        p.fillRect(QRect(0, 0, bw, h), left);

        QLinearGradient right(w, 0, w - bw, 0);
        right.setColorAt(0, base); right.setColorAt(1, t0);
        p.fillRect(QRect(w - bw, 0, bw, h), right);

        // 四角径向渐变（自然晕开，不重叠加深）
        const int cr = bw * 2;
        QRadialGradient tl(0, 0, cr);
        tl.setColorAt(0, base); tl.setColorAt(1, t0);
        p.fillRect(QRect(0, 0, cr, cr), tl);

        QRadialGradient tr(w, 0, cr);
        tr.setColorAt(0, base); tr.setColorAt(1, t0);
        p.fillRect(QRect(w - cr, 0, cr, cr), tr);

        QRadialGradient bl(0, h, cr);
        bl.setColorAt(0, base); bl.setColorAt(1, t0);
        p.fillRect(QRect(0, h - cr, cr, cr), bl);

        QRadialGradient br(w, h, cr);
        br.setColorAt(0, base); br.setColorAt(1, t0);
        p.fillRect(QRect(w - cr, h - cr, cr, cr), br);
    }

private:
    QColor m_color = Qt::black;
};

// ============================================================================
// EdgeBarsWidget - 四边能量条（加宽提亮 + 追踪鼠标 + 自动流动混合）
// 顶/底/左/右 四根细长矩形条，光斑 65% 追踪光标 + 35% 自动滑动
// ============================================================================
class EdgeBarsWidget : public QWidget
{
public:
    explicit EdgeBarsWidget(QWidget* parent)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        m_timer.setInterval(30);
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            m_phase += 0.035;
            update();
        });
        m_timer.start();
    }

    // 追踪光标（MainWindow 全局事件过滤驱动）
    void setCursorTarget(const QPoint& globalPos)
    {
        m_cursorLocal = mapFromGlobal(globalPos);
        m_hasCursor = true;
    }

    // 全息彩虹渐变（反光炫彩）
    static QLinearGradient rainbowGrad(const QPointF& a, const QPointF& b, int alpha)
    {
        QLinearGradient g(a, b);
        g.setColorAt(0.00, QColor(255, 70, 70, alpha));     // 红
        g.setColorAt(0.17, QColor(255, 165, 60, alpha));    // 橙
        g.setColorAt(0.34, QColor(255, 225, 70, alpha));    // 黄
        g.setColorAt(0.50, QColor(100, 230, 120, alpha));   // 绿
        g.setColorAt(0.67, QColor(70, 200, 255, alpha));    // 青
        g.setColorAt(0.84, QColor(130, 120, 255, alpha));   // 蓝紫
        g.setColorAt(1.00, QColor(230, 110, 255, alpha));   // 粉紫
        return g;
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int w = width(), h = height();
        const qreal M = 12;        // 距边距离
        const qreal frac = 0.55;   // 条长占边长比例
        const qreal th = 6;        // 条厚（加宽）

        const QColor base(96, 165, 250, 115);
        const QColor baseAlt(139, 92, 246, 100);

        // 顶/底 横条
        {
            qreal len = w * frac;
            qreal x0 = (w - len) / 2;
            for (int pass = 0; pass < 2; ++pass) {
                bool bottom = (pass == 1);
                qreal y = bottom ? h - M - th : M;
                qreal autoPos = bottom ? 0.5 - 0.5 * std::sin(m_phase)
                                       : 0.5 + 0.5 * std::sin(m_phase);
                qreal target = autoPos;
                if (m_hasCursor)
                    target = 0.65 * qBound(0.0, (m_cursorLocal.x() - x0) / len, 1.0)
                             + 0.35 * autoPos;
                m_pos[pass] += (target - m_pos[pass]) * 0.22;
                qreal pos = x0 + len * m_pos[pass];

                p.setPen(Qt::NoPen);
                p.setBrush(base);
                p.drawRoundedRect(QRectF(x0, y, len, th), 3, 3);
                p.setBrush(QColor(170, 210, 255, 235));
                p.drawRoundedRect(QRectF(pos - 20, y, 40, th), 3, 3);
                // 外发光
                p.setBrush(QColor(96, 165, 250, 45));
                p.drawRoundedRect(QRectF(pos - 34, y - 2, 68, th + 4), 5, 5);
            }
        }
        // 左/右 竖条（全息彩虹光斑）
        {
            qreal len = h * frac;
            qreal y0 = (h - len) / 2;
            for (int pass = 0; pass < 2; ++pass) {
                bool right = (pass == 1);
                qreal x = right ? w - M - th : M;
                qreal autoPos = right ? 0.5 - 0.5 * std::sin(m_phase + 0.8)
                                      : 0.5 + 0.5 * std::sin(m_phase + 0.8);
                qreal target = autoPos;
                if (m_hasCursor)
                    target = 0.65 * qBound(0.0, (m_cursorLocal.y() - y0) / len, 1.0)
                             + 0.35 * autoPos;
                m_pos[2 + pass] += (target - m_pos[2 + pass]) * 0.22;
                qreal pos = y0 + len * m_pos[2 + pass];

                p.setPen(Qt::NoPen);
                // 整条底：淡彩虹
                p.setBrush(rainbowGrad(QPointF(x, y0), QPointF(x, y0 + len), 38));
                p.drawRoundedRect(QRectF(x, y0, th, len), 3, 3);
                // 光斑：亮彩虹段（沿条方向 60px，多色反光）
                p.setBrush(rainbowGrad(QPointF(x, pos - 30), QPointF(x, pos + 30), 235));
                p.drawRoundedRect(QRectF(x - 3, pos - 30, th + 6, 60), 8, 8);
                // 中心白色高光线（反光点）
                p.setBrush(QColor(255, 255, 255, 210));
                p.drawRoundedRect(QRectF(x, pos - 2, th, 4), 2, 2);
                // 外发光：更大范围彩虹
                p.setBrush(rainbowGrad(QPointF(x, pos - 46), QPointF(x, pos + 46), 36));
                p.drawRoundedRect(QRectF(x - 7, pos - 46, th + 14, 92), 12, 12);
            }
        }
    }

private:
    QTimer  m_timer;
    qreal   m_phase = 0;
    qreal   m_pos[4] = {0.5, 0.5, 0.5, 0.5};   // 每条光斑当前位置
    QPointF m_cursorLocal{0, 0};
    bool    m_hasCursor = false;
};

// ============================================================================
// HudOverlay - 全界面 HUD 覆盖层
// 全息网格 + 四角角标 + 顶部/底部流动光带，铺满整个界面
// ============================================================================
class HudOverlay : public QWidget
{
public:
    explicit HudOverlay(QWidget* parent)
        : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        m_timer.setInterval(50);
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            m_scanX += 4;
            if (m_scanX > width() + 240)
                m_scanX = -240;
            update();
        });
        m_timer.start();
    }

protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const int w = width(), h = height();

        // 四角 L 形角标（HUD 取景框）
        p.setPen(QPen(QColor(96, 165, 250, 150), 3));
        const int L = 26, m = 10;
        p.drawLine(m, m, m + L, m);   p.drawLine(m, m, m, m + L);
        p.drawLine(w - m - L, m, w - m, m); p.drawLine(w - m, m, w - m, m + L);
        p.drawLine(m, h - m, m + L, h - m); p.drawLine(m, h - m, m, h - m - L);
        p.drawLine(w - m - L, h - m, w - m, h - m); p.drawLine(w - m, h - m - L, w - m, h - m);

        // 顶部流动光带（青蓝，从左到右循环）
        QLinearGradient topGlow(m_scanX, 0, m_scanX + 240, 0);
        topGlow.setColorAt(0, QColor(56, 132, 255, 0));
        topGlow.setColorAt(0.5, QColor(96, 165, 250, 95));
        topGlow.setColorAt(1, QColor(56, 132, 255, 0));
        p.setBrush(topGlow);
        p.setPen(Qt::NoPen);
        p.drawRect(m_scanX, 0, 240, 3);

        // 底部反向流动光带（紫色，从右到左）
        qreal x2 = w - m_scanX - 240;
        QLinearGradient bottomGlow(x2, h, x2 + 240, h);
        bottomGlow.setColorAt(0, QColor(124, 92, 240, 0));
        bottomGlow.setColorAt(0.5, QColor(139, 92, 246, 85));
        bottomGlow.setColorAt(1, QColor(124, 92, 240, 0));
        p.setBrush(bottomGlow);
        p.setPen(Qt::NoPen);
        p.drawRect(x2, h - 3, 240, 3);
    }

private:
    QTimer m_timer;
    qreal  m_scanX = 0;    // 光带位置
};

// ============================================================================
// MascotWidget - 互动吉祥物（悬浮底部巡逻的小机器人）
// 左右走路（起伏摇摆）/ 眼睛追踪鼠标 / 眨眼 / 胸口呼吸灯
// 说话气泡（点击/保存/靠近/主动搭话）/ 庆祝三连跳+翻跟斗
// ============================================================================
class MascotWidget : public QWidget
{
public:
    explicit MascotWidget(QWidget* parent = nullptr)
        : QWidget(parent)
    {
        setFixedSize(150, 122);
        setCursor(Qt::PointingHandCursor);
        setToolTip(QStringLiteral("🤖 右键找我聊～"));
        // 读取形象设置
        m_role = DatabaseManager::instance().getSetting("mascot_role", "0").toInt();
        m_colorKey = DatabaseManager::instance().getSetting("mascot_color", "blue");
        // 半透明让路：不挡正文（鼠标靠近/悬停时恢复清晰）
        m_effect = new QGraphicsOpacityEffect(this);
        m_effect->setOpacity(m_opacity);
        setGraphicsEffect(m_effect);
        m_timer.setInterval(40);
        connect(&m_timer, &QTimer::timeout, this, [this]() {
            // 巡逻走路（左右往返）
            m_x += m_dir * 1.1;
            if (m_x <= m_xMin) { m_x = m_xMin; m_dir = 1; }
            if (m_x >= m_xMax - width()) { m_x = m_xMax - width(); m_dir = -1; }
            m_walkPhase += 0.22;
            move(qRound(m_x), m_baseY);

            // ---- 让路：鼠标在编辑区/正文附近 → 淡出让位；悬停在自己身上 → 完全显示 ----
            {
                QPoint g = QCursor::pos();
                bool overMe = rect().contains(mapFromGlobal(g));
                bool busy   = m_busyRect.isValid() && m_busyRect.contains(g);
                double target = overMe ? 1.0 : (busy ? 0.20 : 0.62);
                if (qAbs(target - m_opacity) > 0.005) {
                    m_opacity += (target - m_opacity) * 0.18;   // 平滑过渡
                    if (m_effect) m_effect->setOpacity(m_opacity);
                }
            }

            // 眨眼周期
            if (!m_blink) {
                m_blinkCounter += 40;
                if (m_blinkCounter >= m_blinkInterval) { m_blink = true; m_blinkDuration = 0; }
            } else {
                m_blinkDuration += 40;
                if (m_blinkDuration >= 140) {
                    m_blink = false; m_blinkCounter = 0;
                    m_blinkInterval = 2000 + (qrand() % 3000);
                }
            }
            // 眼睛追踪
            QPointF diff = m_eyeTarget - m_eyePos;
            if (std::hypot(diff.x(), diff.y()) > 0.1)
                m_eyePos += diff * 0.3;
            // 庆祝动画：三连跳 → 翻跟斗
            if (m_celebrateT >= 0) {
                m_celebrateT += 40;
                if (m_celebrateT < 600) {
                    double tt = m_celebrateT / 200.0;
                    m_bounce = std::abs(std::sin(tt * kPI)) * (0.6 + m_celebrateT / 1000.0) * 1.4;
                } else if (m_celebrateT < 1200) {
                    m_bounce = 0;
                    m_rotation = (m_celebrateT - 600) / 600.0 * 360.0;
                } else {
                    m_celebrateT = -1;
                    m_rotation = 0;
                    m_bounce = 0;
                }
            }
            // 开心衰减
            if (m_happy > 0.0) m_happy = qMax(0.0, m_happy - 0.03);
            // 呼吸
            m_breathe += 0.12;
            // 说话计时
            if (m_speechTime > 0) {
                m_speechTime -= 40;
                if (m_speechTime <= 0) m_speech.clear();
            }
            // 偶尔主动搭话
            m_idleTalk += 40;
            if (m_idleTalk > 20000 + (qrand() % 10000)) {
                m_idleTalk = 0;
                say(m_sayings[qrand() % m_sayings.size()]);
            }
            update();
        });
        m_timer.start();
    }

    // 自定义形象
    void setStyle(int role, const QString& colorKey)
    {
        m_role = role;
        m_colorKey = colorKey;
        update();
    }

    // 巡逻区域（x 范围）与底部 y 位置
    void setPlayArea(int xMin, int xMax) { m_xMin = xMin; m_xMax = xMax; }
    void setBaseY(int y) { m_baseY = y; }

    // 遮挡敏感区（全局坐标，通常是编辑区/笔记列表）：鼠标在这里面时小人自动淡出
    void setBusyRect(const QRect& globalRect) { m_busyRect = globalRect; }

    // 眼睛看向鼠标
    void setLookTarget(const QPoint& globalPos)
    {
        QPointF local = mapFromGlobal(globalPos);
        QPointF head(48, 66);
        QPointF dir = local - head;
        double len = std::hypot(dir.x(), dir.y());
        const double maxR = 3.2;
        if (len > maxR && len > 0)
            dir = dir * (maxR / len);
        m_eyeTarget = head + dir;
    }

    // 说话
    void say(const QString& text)
    {
        m_speech = text;
        m_speechTime = 3600;
        m_idleTalk = 0;
        update();
    }

    // 庆祝：三连跳 + 翻跟斗
    void celebrate()
    {
        m_celebrateT = 0;
        m_happy = 3.0;
        update();
    }

    // 战报 / 问答对话框入口回调（由 MainWindow 注入）
    std::function<void()> statsRequested;
    std::function<void()> dialogRequested;
    // 巡逻范围切换回调（true = 全窗口自由巡逻）
    std::function<void(bool)> roamToggleRequested;

    bool roamFull() const { return m_roamFull; }
    void setRoamFull(bool on) { m_roamFull = on; m_dir = 1; }

protected:
    void mousePressEvent(QMouseEvent*) override
    {
        celebrate();
        say(m_sayings[qrand() % m_sayings.size()]);
    }

    void enterEvent(QEvent*) override
    {
        m_happy = qMax(m_happy, 1.2);
        say(QStringLiteral("你在看我吗？"));
        update();
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        QMenu menu(this);
        if (statsRequested)
            menu.addAction(QStringLiteral("📊 近期 7 天战报"), [this]() { statsRequested(); });
        if (dialogRequested)
            menu.addAction(QStringLiteral("❓ 问我问题…"), [this]() { dialogRequested(); });
        menu.addSeparator();
        menu.addAction(QStringLiteral("🎉 再庆祝一次"), [this]() {
            celebrate();
            say(QStringLiteral("哈哈，再来一次！"));
        });
        menu.addSeparator();
        QAction* roamAct = menu.addAction(QStringLiteral("🧭 自由巡逻（全窗口）"));
        roamAct->setCheckable(true);
        roamAct->setChecked(m_roamFull);
        roamAct->setToolTip(QStringLiteral("不勾选时只在左侧栏待着，绝不挡正文；\n"
                                           "勾选后全场散步（半透明，鼠标靠近自动淡出）"));
        connect(roamAct, &QAction::triggered, this, [this](bool on) {
            m_roamFull = on;
            DatabaseManager::instance().setSetting("mascot_roam", on ? "1" : "0");
            m_dir = 1;
            if (roamToggleRequested)
                roamToggleRequested(on);
            say(on ? QStringLiteral("好嘞，全场随便逛～")
                   : QStringLiteral("那我就在左边待着，不挡你写字"));
        });
        menu.exec(event->globalPos());
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);

        // 说话气泡（自动换行，最多 3 行）
        if (!m_speech.isEmpty() && m_speechTime > 0) {
            QFont f = p.font();
            f.setPointSize(9);
            p.setFont(f);
            const int charW = p.fontMetrics().horizontalAdvance(QStringLiteral("中"));
            const int maxPerLine = qMax(4, (width() - 26) / charW);
            int lines = qMax(1, (m_speech.size() + maxPerLine - 1) / maxPerLine);
            lines = qMin(lines, 3);
            int bubbleW = qMin(width() - 8,
                              p.fontMetrics().horizontalAdvance(m_speech.left(maxPerLine)) + 20);
            int bubbleH = 12 + lines * 14;
            QRectF bubble(48 - bubbleW / 2.0, 2, bubbleW, bubbleH);
            bubble.moveLeft(qBound(4.0, bubble.left(), width() - bubble.width() - 4));
            p.setBrush(QColor(255, 255, 255, 240));
            p.setPen(QPen(QColor(150, 160, 220), 1));
            p.drawRoundedRect(bubble, 8, 8);
            QPainterPath tri;
            tri.moveTo(bubble.center().x() - 5, bubble.bottom() - 1);
            tri.lineTo(bubble.center().x() + 5, bubble.bottom() - 1);
            tri.lineTo(bubble.center().x(), bubble.bottom() + 7);
            tri.closeSubpath();
            p.drawPath(tri);
            p.setPen(QColor(60, 70, 120));
            p.drawText(bubble.adjusted(6, 2, -6, -3),
                       Qt::AlignCenter | Qt::TextWordWrap, m_speech);
        }

        // 角色动画：走路起伏 + 倾斜 + 弹跳 + 翻跟斗 + 幽灵漂浮
        qreal bob = m_dir == 0 ? 0 : std::sin(m_walkPhase) * 2.2;
        qreal tilt = m_dir == 0 ? 0 : std::sin(m_walkPhase) * 4.0;
        p.translate(0, -m_bounce * 8.0 - bob);
        if (m_role == 3)
            p.translate(0, std::sin(m_walkPhase * 0.7) * 3.0);   // 幽灵漂浮
        if (m_rotation != 0) {
            p.translate(48, 84);
            p.rotate(m_rotation);
            p.translate(-48, -84);
        }
        if (tilt != 0) {
            p.translate(48, 84);
            p.rotate(tilt);
            p.translate(-48, -84);
        }

        const QColor main = mainColor();
        const QColor deep = deepColor();
        const QColor light = lightColor();

        // 天线（仅机器人）
        if (m_role == 0) {
            p.setPen(QPen(deep, 2));
            p.drawLine(QPointF(48, 52), QPointF(48, 42));
            p.setBrush(QColor(255, 200, 80));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(48, 41), 3.2, 3.2);
        }

        // 猫耳 / 狗耳
        if (m_role == 1) {
            p.setBrush(light);
            p.setPen(QPen(deep, 2));
            QPainterPath earL;
            earL.moveTo(33, 53); earL.lineTo(29, 40); earL.lineTo(42, 48); earL.closeSubpath();
            p.drawPath(earL);
            QPainterPath earR;
            earR.moveTo(63, 53); earR.lineTo(67, 40); earR.lineTo(54, 48); earR.closeSubpath();
            p.drawPath(earR);
            p.setBrush(QColor(255, 180, 190));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(36, 46), 2, 2.6);
            p.drawEllipse(QPointF(60, 46), 2, 2.6);
        } else if (m_role == 2) {
            p.setBrush(light);
            p.setPen(QPen(deep, 2));
            p.drawEllipse(QPointF(29, 59), 7, 10);
            p.drawEllipse(QPointF(67, 59), 7, 10);
        }

        // 头
        QRadialGradient headG(42, 62, 20);
        headG.setColorAt(0, light);
        headG.setColorAt(1, main);
        p.setBrush(headG);
        p.setPen(QPen(deep, 2));
        if (m_role == 3) {
            // 幽灵头：水滴形
            QPainterPath ghost;
            ghost.moveTo(48, 47);
            ghost.cubicTo(62, 49, 67, 62, 66, 74);
            ghost.lineTo(30, 74);
            ghost.cubicTo(29, 62, 34, 49, 48, 47);
            ghost.closeSubpath();
            p.drawPath(ghost);
        } else {
            p.drawEllipse(QPointF(48, 66), 17, 17);
        }

        // 眼睛
        const QPointF le(43, 64), re(53, 64);
        if (!m_blink) {
            p.setBrush(Qt::white);
            p.setPen(QPen(deep, 1));
            p.drawEllipse(le, 4, 4.5);
            p.drawEllipse(re, 4, 4.5);
            p.setBrush(QColor(QStringLiteral("#2b3a5e")));
            p.setPen(Qt::NoPen);
            QPointF off = (m_eyePos - QPointF(48, 66)) * 0.5;
            p.drawEllipse(le + off, 1.8, 1.8);
            p.drawEllipse(re + off, 1.8, 1.8);
        } else {
            p.setPen(QPen(deep, 1.5));
            p.drawLine(le + QPointF(-3, 0), le + QPointF(3, 0));
            p.drawLine(re + QPointF(-3, 0), re + QPointF(3, 0));
        }

        // 嘴（按角色）
        if (m_role == 1) {
            // 猫：ω 嘴
            p.setPen(QPen(deep, 1.6));
            p.setBrush(Qt::NoBrush);
            QPainterPath w;
            w.moveTo(44, 75);
            w.quadTo(46, 78, 48, 75);
            w.quadTo(50, 78, 52, 75);
            p.drawPath(w);
        } else if (m_role == 2) {
            // 狗：开心吐舌 / 微笑
            if (m_happy > 0.4) {
                p.setBrush(QColor(255, 140, 150));
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(48, 79), 3, 4);
            } else {
                p.setPen(QPen(deep, 1.6));
                p.setBrush(Qt::NoBrush);
                QPainterPath mouth;
                mouth.moveTo(44, 74.5);
                mouth.quadTo(48, 77.5, 52, 74.5);
                p.drawPath(mouth);
            }
        } else if (m_happy > 0.6) {
            // 开心张嘴（机器人/幽灵）
            p.setBrush(QColor(QStringLiteral("#ff8a8a")));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(48, 76), 4.5, 4.2);
        } else {
            p.setPen(QPen(deep, 1.6));
            p.setBrush(Qt::NoBrush);
            QPainterPath mouth;
            mouth.moveTo(44, 74.5);
            mouth.quadTo(48, 77.8, 52, 74.5);
            p.drawPath(mouth);
        }

        // 猫胡须
        if (m_role == 1) {
            p.setPen(QPen(deep, 1.2));
            p.drawLine(29, 69, 38, 72);
            p.drawLine(29, 76, 38, 76);
            p.drawLine(67, 69, 58, 72);
            p.drawLine(67, 76, 58, 76);
        }
        // 狗鼻子
        if (m_role == 2) {
            p.setBrush(QColor(90, 90, 110));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(48, 71), 2.2, 2);
        }

        // 脸颊红晕
        if (m_happy > 0.3) {
            p.setBrush(QColor(255, 150, 150, 95));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(38, 70), 2.5, 1.8);
            p.drawEllipse(QPointF(58, 70), 2.5, 1.8);
        }

        // 身体
        if (m_role == 3) {
            // 幽灵：无脚，直接波浪下摆
            QLinearGradient bodyG(34, 82, 62, 104);
            bodyG.setColorAt(0, light);
            bodyG.setColorAt(1, main);
            p.setBrush(bodyG);
            p.setPen(QPen(deep, 2));
            QPainterPath body;
            body.moveTo(35, 82);
            body.quadTo(31, 100, 40, 103);
            body.lineTo(56, 103);
            body.quadTo(65, 100, 61, 82);
            body.closeSubpath();
            p.drawPath(body);
        } else {
            QLinearGradient bodyG(34, 84, 62, 100);
            bodyG.setColorAt(0, light);
            bodyG.setColorAt(1, main);
            p.setBrush(bodyG);
            p.setPen(QPen(deep, 2));
            p.drawRoundedRect(QRectF(34, 84, 28, 16), 7, 7);
        }

        // 胸口呼吸灯（机器人/幽灵）
        if (m_role != 2) {
            int lightA = 120 + qRound(80 * (0.5 + 0.5 * std::sin(m_breathe)));
            p.setBrush(QColor(255, 170, 60, lightA));
            p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(48, 92), 3, 3);
        }

        // 脚（幽灵无）
        if (m_role != 3) {
            qreal footSwing = m_dir == 0 ? 0 : std::sin(m_walkPhase) * 2.0;
            p.setBrush(light);
            p.setPen(QPen(deep, 2));
            p.drawEllipse(QPointF(40 + footSwing, 103), 4.5, 3);
            p.drawEllipse(QPointF(56 - footSwing, 103), 4.5, 3);
        }

        // 尾巴摆动（猫/狗）
        if (m_role == 1 || m_role == 2) {
            qreal wag = std::sin(m_walkPhase * 1.5) * 4.0;
            p.setPen(QPen(deep, 3));
            p.setBrush(Qt::NoBrush);
            QPainterPath tail;
            tail.moveTo(66, 92);
            tail.quadTo(75 + wag, 86, 70 + wag * 1.5, 77);
            p.drawPath(tail);
        }
    }

private:
    static constexpr double kPI = 3.14159265358979323846;
    static const QStringList m_sayings;

    QColor mainColor() const
    {
        if (m_colorKey == "pink") return QColor(255, 150, 200);
        if (m_colorKey == "green") return QColor(110, 210, 160);
        if (m_colorKey == "orange") return QColor(255, 180, 100);
        return QColor(150, 170, 240);   // blue
    }
    QColor deepColor() const { return mainColor().darker(150); }
    QColor lightColor() const { return mainColor().lighter(165); }

    QTimer  m_timer;
    // 移动
    qreal   m_x = 0, m_dir = 1;
    int     m_xMin = 0, m_xMax = 0;
    int     m_baseY = 0;
    qreal   m_walkPhase = 0;
    // 眼睛/表情
    QPointF m_eyeTarget{48, 66};
    QPointF m_eyePos{48, 66};
    bool    m_blink = false;
    int     m_blinkCounter = 0, m_blinkDuration = 0, m_blinkInterval = 2500;
    qreal   m_happy = 0, m_breathe = 0;
    // 庆祝
    qreal   m_celebrateT = -1;
    qreal   m_bounce = 0, m_rotation = 0;
    // 说话
    QString m_speech;
    int     m_speechTime = 0;
    int     m_idleTalk = 20000;
    // 形象
    int     m_role = 0;
    QString m_colorKey = QStringLiteral("blue");
    // 让路（半透明 / 遮挡敏感区）
    QGraphicsOpacityEffect* m_effect = nullptr;
    double  m_opacity = 0.62;
    QRect   m_busyRect;
    bool    m_roamFull = false;     // true = 全窗口自由巡逻
};

const QStringList MascotWidget::m_sayings = {
    QStringLiteral("写得好！"),
    QStringLiteral("继续加油～"),
    QStringLiteral("今天也要开心鸭"),
    QStringLiteral("要不要试试 AI 助手？"),
    QStringLiteral("点我干嘛~"),
    QStringLiteral("我的雷达酷吧"),
    QStringLiteral("代码卡片超好用"),
    QStringLiteral("记得保存哦"),
};


// ============================================================================
// 构造
// ============================================================================
MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent)
{
    buildUi();
    buildMenusAndToolBar();

    // 主题（默认浅色）
    m_theme = DatabaseManager::instance().getSetting("theme", "light");
    applyTheme(m_theme);

    // 默认字体
    QFont defFont(DatabaseManager::instance().getSetting("default_font", "微软雅黑"));
    defFont.setPointSize(DatabaseManager::instance().getSetting("default_font_size", "14").toInt());
    m_editor->applyDefaultFont(defFont);

    refreshCategoryTree();
    refreshTagBar();
    setCurrentView(ViewAll);

    // 自动保存定时器（间隔分钟，默认 3）
    int intervalMin = DatabaseManager::instance().getSetting("autosave_interval", "3").toInt();
    if (intervalMin < 1) intervalMin = 1;
    m_autoSaveTimer = new QTimer(this);
    m_autoSaveTimer->setInterval(intervalMin * 60 * 1000);
    connect(m_autoSaveTimer, &QTimer::timeout, this, &MainWindow::onAutoSave);
    m_autoSaveTimer->start();

    // 动画
    setupGlowFollower();
    setupBorderColorLink();
    qApp->installEventFilter(this);

    // 全息 HUD 覆盖层（铺满整个界面）
    m_hudOverlay = new HudOverlay(this);
    m_hudOverlay->setGeometry(rect());
    m_hudOverlay->raise();

    // 四边能量条（覆盖全窗口，替代雷达）
    m_edgeBars = new EdgeBarsWidget(this);
    m_edgeBars->setGeometry(rect());
    m_edgeBars->raise();

    // 互动吉祥物（底部巡逻）—— 常驻半透明，靠边待着不挡正文
    m_mascot = new MascotWidget(this);
    m_mascot->setRoamFull(DatabaseManager::instance().getSetting("mascot_roam", "0") == "1");
    m_mascotRoam = m_mascot->roamFull();
    m_mascot->roamToggleRequested = [this](bool) { updateMascotPlayArea(); };
    updateMascotPlayArea();
    m_mascot->move(8, height() - statusBar()->height() - 122);
    m_mascot->raise();
    // 左侧栏宽度变化 → 重新计算巡逻范围
    connect(m_vSplitter, &QSplitter::splitterMoved, this, [this](int, int) {
        updateMascotPlayArea();
    });
    m_mascot->statsRequested = [this]() {
        StatsDialog dlg(this);
        dlg.exec();
    };
    m_mascot->dialogRequested = [this]() {
        MascotDialog dlg(this);
        dlg.exec();
    };

    // 吉祥物 ↔ 功能联动
    connect(m_editor, &NoteEditor::cardInserted, this, [this](const QString& type) {
        if (!m_mascot) return;
        if (type == "code")       m_mascot->say(QStringLiteral("代码卡片 +1，程序员の浪漫 💻"));
        else if (type == "callout") m_mascot->say(QStringLiteral("提示卡！重点划起来 ✨"));
        else if (type == "table") m_mascot->say(QStringLiteral("表格排好啦 📊"));
        else if (type == "image") m_mascot->say(QStringLiteral("图片贴上啦 🖼️"));
        else if (type == "link")  m_mascot->say(QStringLiteral("链接挂上啦 🔗"));
        else if (type == "formula") m_mascot->say(QStringLiteral("公式卡！数学的美 🧮"));
    });
    connect(m_editor, &NoteEditor::aiBusy, this, [this]() {
        if (m_mascot) m_mascot->say(QStringLiteral("🤖 正在呼叫 AI 帮手…"));
    });
    connect(m_editor, &NoteEditor::aiDone, this, [this]() {
        if (m_mascot) m_mascot->say(QStringLiteral("AI 说好了！快看看结果 ✨"));
    });
    // 字数里程碑鼓励
    connect(m_editor, &NoteEditor::contentChanged, this, [this]() {
        if (!m_mascot) return;
        int c = m_editor->wordCount();
        if (c >= 1200 && m_lastMilestone < 1200) {
            m_mascot->celebrate(); m_mascot->say(QStringLiteral("1200 字！文思泉涌 🌟"));
        } else if (c >= 800 && m_lastMilestone < 800) {
            m_mascot->celebrate(); m_mascot->say(QStringLiteral("800 字！渐入佳境 🚀"));
        } else if (c >= 400 && m_lastMilestone < 400) {
            m_mascot->celebrate(); m_mascot->say(QStringLiteral("突破 400 字！不错嘛 ✨"));
        }
        m_lastMilestone = c;
    });

    statusBar()->showMessage(QStringLiteral("就绪 — 数据文件: %1").arg(DatabaseManager::instance().databasePath()));
}

MainWindow::~MainWindow()
{
}

// ============================================================================
// UI 构建：三栏布局
// ============================================================================
void MainWindow::buildUi()
{
    setWindowTitle(QStringLiteral("NoteBook 笔记整理系统"));
    resize(1280, 800);
    setMinimumSize(960, 600);

    // ---------------- 左栏：搜索 + 分类树 + 标签 ----------------
    auto* leftWidget = new QWidget(this);
    auto* leftLayout = new QVBoxLayout(leftWidget);
    leftLayout->setContentsMargins(6, 6, 6, 6);
    leftLayout->setSpacing(6);

    m_searchEdit = new QLineEdit(leftWidget);
    m_searchEdit->setPlaceholderText(QStringLiteral("🔍 搜索笔记…"));
    m_searchEdit->setClearButtonEnabled(true);
    connect(m_searchEdit, &QLineEdit::textChanged, this, &MainWindow::onSearchTextChanged);
    leftLayout->addWidget(m_searchEdit);

    m_categoryTree = new CategoryTreeWidget(leftWidget);
    m_categoryTree->setHeaderHidden(true);
    m_categoryTree->setMinimumWidth(170);
    // 接受从笔记列表拖过来的笔记（拖到分类上 = 重新归类）
    m_categoryTree->setAcceptDrops(true);
    m_categoryTree->setDragDropMode(QAbstractItemView::DropOnly);
    m_categoryTree->setDropIndicatorShown(true);
    static_cast<CategoryTreeWidget*>(m_categoryTree)->notesDropped =
        [this](int cid, QVector<int> ids) {
            moveNotesToCategory(ids, cid);
        };
    connect(m_categoryTree, &QTreeWidget::currentItemChanged,
            this, [this](QTreeWidgetItem* cur, QTreeWidgetItem*) { onCategoryChanged(); Q_UNUSED(cur); });
    leftLayout->addWidget(m_categoryTree, 3);

    auto* tagLabel = new QLabel(QStringLiteral("标签"), leftWidget);
    tagLabel->setStyleSheet("color:#888;font-size:12px;");
    leftLayout->addWidget(tagLabel);

    m_tagBar = new TagBar(leftWidget);
    connect(m_tagBar, &TagBar::tagClicked, this, &MainWindow::onTagClicked);
    connect(m_tagBar, &TagBar::tagRemoved, this, [this](const QString& tag) {
        int nid = currentNoteId();
        if (nid > 0) {
            DatabaseManager::instance().removeTagFromNote(nid, tag);
            refreshTagBar();
        }
    });
    connect(m_tagBar, &TagBar::tagAdded, this, &MainWindow::onAddTagToNote);
    leftLayout->addWidget(m_tagBar);

    // ---------------- 中栏：视图标题 + 排序 + 笔记列表 ----------------
    auto* midWidget = new QWidget(this);
    auto* midLayout = new QVBoxLayout(midWidget);
    midLayout->setContentsMargins(6, 6, 6, 6);
    midLayout->setSpacing(6);

    auto* midHeader = new QHBoxLayout();
    m_viewTitle = new QLabel(QStringLiteral("全部笔记"), midWidget);
    m_viewTitle->setStyleSheet("font-size:16px;font-weight:bold;");
    midHeader->addWidget(m_viewTitle);
    midHeader->addStretch();

    m_sortCmb = new QComboBox(midWidget);
    m_sortCmb->addItem(QStringLiteral("最近更新"));
    m_sortCmb->addItem(QStringLiteral("创建时间"));
    m_sortCmb->addItem(QStringLiteral("标题"));
    connect(m_sortCmb, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onSortChanged);
    midHeader->addWidget(m_sortCmb);
    midLayout->addLayout(midHeader);

    m_noteList = new NoteListWidget(midWidget);
    m_noteList->setSelectionMode(QAbstractItemView::ExtendedSelection);   // 支持多选后批量归类
    m_noteList->setSpacing(2);
    m_noteList->setUniformItemSizes(false);
    // 允许把笔记拖到左侧分类树上（重新归类）
    m_noteList->setDragEnabled(true);
    m_noteList->setDragDropMode(QAbstractItemView::DragOnly);
    m_noteList->setDefaultDropAction(Qt::MoveAction);
    connect(m_noteList, &QListWidget::itemClicked, this, &MainWindow::onNoteListItemClicked);
    connect(m_noteList, &QListWidget::itemDoubleClicked, this, &MainWindow::onNoteListItemDoubleClicked);
    // 右键菜单：学习状态 + 移动到分类 + 收藏 + 删除
    m_noteList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_noteList, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QListWidgetItem* item = m_noteList->itemAt(pos);
        if (!item) return;
        if (!item->isSelected())
            m_noteList->setCurrentItem(item);
        int nid = item->data(Qt::UserRole).toInt();
        if (nid <= 0) return;
        Note n = DatabaseManager::instance().noteById(nid);

        // 选中的笔记（右键的那条也算在内）
        QVector<int> targets;
        for (QListWidgetItem* it : m_noteList->selectedItems()) {
            int id = it->data(Qt::UserRole).toInt();
            if (id > 0) targets << id;
        }
        if (!targets.contains(nid))
            targets << nid;

        QMenu menu(this);
        // 学习状态子菜单
        QMenu* statusMenu = menu.addMenu(QStringLiteral("🎯 学习状态"));
        const int statuses[] = {StudyStatus::Unstarted, StudyStatus::Learning,
                                StudyStatus::Mastered, StudyStatus::Review};
        for (int s : statuses) {
            QString label = QStringLiteral("%1 %2").arg(StudyStatus::icon(s), StudyStatus::label(s));
            QAction* act = statusMenu->addAction(label, this, [this, nid, s]() {
                DatabaseManager::instance().setNoteStudyStatus(nid, s);
                refreshNoteList();
                if (m_mascot) {
                    m_mascot->say(QStringLiteral("状态更新：%1").arg(StudyStatus::label(s)));
                }
            });
            if (n.studyStatus == s) {
                act->setCheckable(true);
                act->setChecked(true);
            }
        }
        menu.addSeparator();
        // 重命名笔记（标题即文件名）
        menu.addAction(QStringLiteral("✏️ 重命名…"), this, [this, nid, n]() {
            bool ok = false;
            QString newTitle = QInputDialog::getText(
                this, QStringLiteral("重命名笔记"), QStringLiteral("新标题（也是文件名）:"),
                QLineEdit::Normal, n.title, &ok);
            if (!ok || newTitle.trimmed().isEmpty() || newTitle.trimmed() == n.title)
                return;
            QString t = newTitle.trimmed();
            // 保存时编辑器会用 m_editor->title() 覆盖标题，必须同步
            if (nid == m_editingNoteId)
                m_editor->setTitle(t);
            Note updated = DatabaseManager::instance().noteById(nid);
            updated.title = t;
            DatabaseManager::instance().updateNote(updated);
            refreshNoteList();
            refreshTitle();
            if (m_mascot)
                m_mascot->say(QStringLiteral("已改名为「%1」").arg(t));
        });
        menu.addSeparator();
        // 📂 移动到分类（解决"新建的笔记不能重新归类 / 新建分类吸纳不了旧笔记"）
        {
            QMenu* moveMenu = menu.addMenu(targets.size() > 1
                ? QStringLiteral("📂 移动到分类（%1 篇）").arg(targets.size())
                : QStringLiteral("📂 移动到分类"));
            QAction* unCat = moveMenu->addAction(QStringLiteral("🚫 未分类（移出分类）"),
                                                 this, [this, targets]() {
                moveNotesToCategory(targets, 0);
            });
            if (n.categoryId <= 0)
                unCat->setEnabled(false);
            moveMenu->addSeparator();

            QVector<Category> allCats = DatabaseManager::instance().allCategories();
            if (allCats.isEmpty()) {
                QAction* empty = moveMenu->addAction(QStringLiteral("（还没有分类，先在左侧新建）"));
                empty->setEnabled(false);
            } else {
                std::function<void(int, int)> addCats = [&](int parentId, int depth) {
                    for (const Category& c : allCats) {
                        if (c.parentId != parentId)
                            continue;
                        QString label;
                        for (int i = 0; i < depth; ++i)
                            label += QStringLiteral("　");
                        if (depth > 0)
                            label += QStringLiteral("└ ");
                        label += c.name;
                        QAction* act = moveMenu->addAction(label, this, [this, targets, id = c.id]() {
                            moveNotesToCategory(targets, id);
                        });
                        if (c.id == n.categoryId) {
                            act->setCheckable(true);
                            act->setChecked(true);
                        }
                        addCats(c.id, depth + 1);
                    }
                };
                addCats(0, 0);
            }
        }
        menu.addAction(n.isFavorite ? QStringLiteral("★ 取消收藏") : QStringLiteral("☆ 收藏"),
                       this, &MainWindow::onToggleFavorite);
        menu.addAction(QStringLiteral("🗑 删除"), this, &MainWindow::onDeleteNote);
        menu.exec(m_noteList->viewport()->mapToGlobal(pos));
    });
    midLayout->addWidget(m_noteList, 1);

    m_noteCountLabel = new QLabel(midWidget);
    m_noteCountLabel->setStyleSheet("color:#999;font-size:12px;");
    midLayout->addWidget(m_noteCountLabel);

    // ---------------- 右栏：欢迎页 / 编辑器 堆叠切换 ----------------
    m_editor = new NoteEditor(this);
    connect(m_editor, &NoteEditor::contentChanged, this, [this]() {
        if (m_editingNoteId > 0)
            statusBar()->showMessage(QStringLiteral("正在编辑…（自动保存已开启）"), 1500);
    });

    m_welcomePage = buildWelcomePage();
    m_editorStack = new QStackedWidget(this);
    m_editorStack->addWidget(m_welcomePage);
    m_editorStack->addWidget(m_editor);
    m_editorStack->setCurrentWidget(m_welcomePage);

    // ---------------- 组合 ----------------
    m_vSplitter = new QSplitter(Qt::Horizontal, this);
    m_vSplitter->addWidget(leftWidget);
    m_vSplitter->addWidget(midWidget);
    m_vSplitter->addWidget(m_editorStack);
    m_vSplitter->setStretchFactor(0, 0);
    m_vSplitter->setStretchFactor(1, 1);
    m_vSplitter->setStretchFactor(2, 3);
    m_vSplitter->setSizes({220, 300, 700});
    m_vSplitter->setChildrenCollapsible(false);
    setCentralWidget(m_vSplitter);
}

// ============================================================================
// 菜单栏 + 工具栏
// ============================================================================
void MainWindow::buildMenusAndToolBar()
{
    // ---------------- 菜单 ----------------
    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("文件(&F)"));
    QAction* actNew = fileMenu->addAction(QStringLiteral("新建笔记"), this, &MainWindow::onNewNote);
    actNew->setShortcut(QKeySequence::New);
    QAction* actSave = fileMenu->addAction(QStringLiteral("保存"), this, [this]() { saveCurrentNote(true); });
    actSave->setShortcut(QKeySequence::Save);
    fileMenu->addAction(QStringLiteral("导入笔记文件…"), this, &MainWindow::onImportFile);
    QMenu* exportMenu = fileMenu->addMenu(QStringLiteral("导出"));
    exportMenu->addAction(QStringLiteral("导出当前笔记为 Markdown"), this, &MainWindow::onExportNoteAsMd);
    exportMenu->addAction(QStringLiteral("导出当前笔记为 TXT"), this, &MainWindow::onExportNoteAsTxt);
    exportMenu->addAction(QStringLiteral("导出当前笔记为 HTML"), this, &MainWindow::onExportNoteAsHtml);
    m_actExportCategory = exportMenu->addAction(QStringLiteral("导出当前分类全部笔记…"), this, &MainWindow::onExportCategory);
    fileMenu->addSeparator();
    fileMenu->addAction(QStringLiteral("退出(&Q)"), this, &QWidget::close);

    QMenu* catMenu = menuBar()->addMenu(QStringLiteral("分类(&C)"));
    m_actAddCategory = catMenu->addAction(QStringLiteral("新建分类…"), this, &MainWindow::onAddCategory);
    m_actRenameCategory = catMenu->addAction(QStringLiteral("重命名分类…"), this, &MainWindow::onRenameCategory);
    m_actDeleteCategory = catMenu->addAction(QStringLiteral("删除分类…"), this, &MainWindow::onDeleteCategory);

    QMenu* viewMenu = menuBar()->addMenu(QStringLiteral("视图(&V)"));
    viewMenu->addAction(QStringLiteral("全部笔记"), this, &MainWindow::showAllNotes);
    viewMenu->addAction(QStringLiteral("收藏"), this, &MainWindow::showFavorites);
    viewMenu->addAction(QStringLiteral("回收站"), this, &MainWindow::showTrash);
    viewMenu->addSeparator();
    // 全屏专注编辑（隐藏侧栏，编辑器占满窗口）—— 菜单 + 工具栏共用同一开关
    m_actFocus = viewMenu->addAction(QStringLiteral("🖥️ 专注编辑"), this, &MainWindow::toggleFocusMode);
    m_actFocus->setCheckable(true);
    m_actFocus->setToolTip(QStringLiteral("隐藏左侧栏，编辑器占满整个窗口（再点一次恢复）"));

    QMenu* toolMenu = menuBar()->addMenu(QStringLiteral("工具(&T)"));
    toolMenu->addAction(QStringLiteral("📊 学习仪表盘"), this, &MainWindow::onOpenDashboard);
    toolMenu->addAction(QStringLiteral("设置…"), this, &MainWindow::onOpenSettings);

    QMenu* helpMenu = menuBar()->addMenu(QStringLiteral("帮助(&H)"));
    helpMenu->addAction(QStringLiteral("🎉 功能介绍"), this, [this]() {
        m_editorStack->setCurrentWidget(m_welcomePage);
    });
    helpMenu->addAction(QStringLiteral("📊 近期 7 天战报"), this, [this]() {
        StatsDialog dlg(this);
        dlg.exec();
    });
    helpMenu->addSeparator();
    helpMenu->addAction(QStringLiteral("ℹ️ 关于 NoteBook"), this, [this]() {
        QMessageBox::about(this, QStringLiteral("关于 NoteBook"),
            QStringLiteral("<h3>📒 NoteBook 笔记整理系统</h3>"
                           "<p>版本 1.0.0</p>"
                           "<p>本地优先的桌面笔记应用 · Qt 5.14 · SQLite</p>"
                           "<p>富文本编辑 · 自动命名 · 分类标签 · 代码卡片 · AI 助手</p>"
                           "<p style='color:#888;'>由 岱宗 & AI 助手共同打造 🧡</p>"));
    });

    // ---------------- 工具栏 ----------------
    QToolBar* tb = addToolBar(QStringLiteral("主工具栏"));
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_actNew = tb->addAction(QStringLiteral("＋ 新建"), this, &MainWindow::onNewNote);
    QAction* actSaveTb = tb->addAction(QStringLiteral("💾 保存"), this, [this]() { saveCurrentNote(true); });
    actSaveTb->setShortcut(QKeySequence::Save);
    m_actFavorite = tb->addAction(QStringLiteral("☆ 收藏"), this, &MainWindow::onToggleFavorite);
    m_actDelete = tb->addAction(QStringLiteral("🗑 删除"), this, &MainWindow::onDeleteNote);
    tb->addSeparator();
    m_actRestore = tb->addAction(QStringLiteral("↩ 恢复"), this, &MainWindow::onRestoreNote);
    m_actPurge = tb->addAction(QStringLiteral("✕ 彻底删除"), this, &MainWindow::onPurgeNote);
    m_actEmptyTrash = tb->addAction(QStringLiteral("清空回收站"), this, &MainWindow::onEmptyTrash);
    tb->addSeparator();
    m_actExportMd = tb->addAction(QStringLiteral("⤓ MD"), this, &MainWindow::onExportNoteAsMd);
    m_actExportTxt = tb->addAction(QStringLiteral("⤓ TXT"), this, &MainWindow::onExportNoteAsTxt);
    m_actExportHtml = tb->addAction(QStringLiteral("⤓ HTML"), this, &MainWindow::onExportNoteAsHtml);
    tb->addSeparator();
    tb->addAction(m_actFocus);   // 🖥️ 专注编辑（与菜单共用）

    // 右键菜单（分类树）
    m_categoryTree->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_categoryTree, &QWidget::customContextMenuRequested, this, [this](const QPoint& pos) {
        QMenu menu(this);
        menu.addAction(QStringLiteral("新建分类…"), this, &MainWindow::onAddCategory);
        menu.addAction(QStringLiteral("新建子分类…"), this, [this]() {
            QTreeWidgetItem* item = m_categoryTree->currentItem();
            if (item) {
                int pid = item->data(0, Qt::UserRole).toInt();
                if (pid > 0) {
                    bool ok = false;
                    QString name = QInputDialog::getText(this, QStringLiteral("新建子分类"),
                                                         QStringLiteral("分类名称:"), QLineEdit::Normal, QString(), &ok);
                    if (ok && !name.trimmed().isEmpty()) {
                        DatabaseManager::instance().addCategory(name.trimmed(), pid);
                        refreshCategoryTree();
                    }
                } else {
                    onAddCategory();
                }
            } else {
                onAddCategory();
            }
        });
        menu.addAction(QStringLiteral("重命名…"), this, &MainWindow::onRenameCategory);
        menu.addAction(QStringLiteral("删除分类…"), this, &MainWindow::onDeleteCategory);
        menu.exec(m_categoryTree->viewport()->mapToGlobal(pos));
    });
}

// ============================================================================
// 分类树刷新
// ============================================================================
void MainWindow::refreshCategoryTree()
{
    m_categoryTree->blockSignals(true);
    m_categoryTree->clear();

    // 特殊项
    auto* allItem = new QTreeWidgetItem(m_categoryTree, {QStringLiteral("📚 全部笔记")});
    allItem->setData(0, Qt::UserRole, kItemAll);
    allItem->setData(0, Qt::UserRole + 1, QStringLiteral("all"));

    auto* favItem = new QTreeWidgetItem(m_categoryTree, {QStringLiteral("⭐ 收藏")});
    favItem->setData(0, Qt::UserRole, kItemFavorite);
    favItem->setData(0, Qt::UserRole + 1, QStringLiteral("fav"));

    auto* trashItem = new QTreeWidgetItem(m_categoryTree, {QStringLiteral("🗑 回收站")});
    trashItem->setData(0, Qt::UserRole, kItemTrash);
    trashItem->setData(0, Qt::UserRole + 1, QStringLiteral("trash"));

    // 分类树（递归构建）
    QVector<Category> cats = DatabaseManager::instance().allCategories();
    std::function<void(int, QTreeWidgetItem*)> build = [&](int parentId, QTreeWidgetItem* parent) {
        for (const Category& c : cats) {
            if (c.parentId != parentId) continue;
            auto* item = new QTreeWidgetItem({c.name});
            item->setData(0, Qt::UserRole, c.id);
            item->setData(0, Qt::UserRole + 1, QStringLiteral("cat"));
            item->setIcon(0, style()->standardIcon(QStyle::SP_DirIcon));
            if (parent)
                parent->addChild(item);
            else
                m_categoryTree->addTopLevelItem(item);
            build(c.id, item);
        }
    };
    build(0, nullptr);
    m_categoryTree->expandAll();
    m_categoryTree->blockSignals(false);

    // 恢复选中
    if (m_viewMode == ViewCategory) {
        // 尝试选中当前分类
        QList<QTreeWidgetItem*> matches = m_categoryTree->findItems(QString(), Qt::MatchContains);
        for (auto* item : matches) {
            if (item->data(0, Qt::UserRole).toInt() == m_viewCategoryId) {
                m_categoryTree->setCurrentItem(item);
                break;
            }
        }
    }
}

// ============================================================================
// 笔记列表刷新
// ============================================================================
void MainWindow::refreshNoteList()
{
    m_noteList->blockSignals(true);
    m_noteList->clear();

    // 取数据
    DatabaseManager& db = DatabaseManager::instance();
    QVector<Note> notes;
    switch (m_viewMode) {
    case ViewAll:        notes = db.allNotes(); break;
    case ViewCategory:   notes = db.notesByCategory(m_viewCategoryId); break;
    case ViewFavorite:   notes = db.favoriteNotes(); break;
    case ViewTrash:      notes = db.notesInRecycleBin(); break;
    case ViewTag:        notes = db.notesByTag(m_viewTag); break;
    case ViewSearch:     notes = db.search(m_searchEdit->text()); break;
    }
    m_displayNotes = notes;

    // 排序
    int sortIdx = m_sortCmb->currentIndex();
    std::sort(m_displayNotes.begin(), m_displayNotes.end(), [sortIdx](const Note& a, const Note& b) {
        if (sortIdx == 2) return a.title.toLower() < b.title.toLower();
        if (sortIdx == 1) return a.createdAt > b.createdAt;
        return a.updatedAt > b.updatedAt;
    });

    // 填充列表（卡片式：彩色分类点 + 标题 + 摘要 + 时间 + 收藏星）
    static const QVector<QColor> kCatColors = {
        QColor("#4a6cf7"), QColor("#7c3aed"), QColor("#0ea5e9"), QColor("#10b981"),
        QColor("#f59e0b"), QColor("#ef4444"), QColor("#ec4899"), QColor("#14b8a6")
    };
    bool dark = (m_theme == "dark");
    QString titleColor = dark ? QStringLiteral("#e8eaf0") : QStringLiteral("#333");
    QString subColor   = dark ? QStringLiteral("#8a8f9c") : QStringLiteral("#999");
    QString timeColor  = dark ? QStringLiteral("#7a7f8c") : QStringLiteral("#aaa");

    for (const Note& n : m_displayNotes) {
        auto* item = new QListWidgetItem();
        item->setData(Qt::UserRole, n.id);
        item->setSizeHint(QSize(0, 56));

        auto* card = new QWidget(m_noteList);
        auto* row = new QHBoxLayout(card);
        row->setContentsMargins(8, 4, 8, 4);
        row->setSpacing(8);

        // 彩色分类圆点
        auto* dot = new QLabel(card);
        int cid = n.categoryId;
        QColor dotColor = (cid > 0) ? kCatColors[cid % kCatColors.size()] : QColor("#b0b4c0");
        dot->setFixedSize(10, 10);
        dot->setStyleSheet(QStringLiteral("background:%1;border-radius:5px;").arg(dotColor.name()));
        row->addWidget(dot, 0, Qt::AlignVCenter);

        // 中间两行：标题 + 摘要
        auto* mid = new QVBoxLayout();
        mid->setSpacing(2);

        QString titleText = n.title;
        if (n.isFavorite)
            titleText = QStringLiteral("★ ") + titleText;
        auto* titleLbl = new QLabel(titleText, card);
        titleLbl->setStyleSheet(QStringLiteral("font-size:13px;font-weight:600;color:%1;").arg(titleColor));
        titleLbl->setTextInteractionFlags(Qt::NoTextInteraction);
        mid->addWidget(titleLbl);

        QString sub = n.summary(42);
        if (sub.isEmpty()) sub = QStringLiteral("（无内容）");
        auto* subLbl = new QLabel(sub, card);
        subLbl->setStyleSheet(QStringLiteral("font-size:11px;color:%1;").arg(subColor));
        subLbl->setTextInteractionFlags(Qt::NoTextInteraction);
        mid->addWidget(subLbl);

        row->addLayout(mid, 1);

        // 学习状态徽标（未学 / 学习中 / 已掌握 / 待复习）
        auto* statusLbl = new QLabel(QStringLiteral("%1 %2")
                                         .arg(StudyStatus::icon(n.studyStatus),
                                              StudyStatus::label(n.studyStatus)), card);
        QColor sc = QColor(StudyStatus::color(n.studyStatus, dark));
        statusLbl->setStyleSheet(QStringLiteral(
            "background:%1;color:#ffffff;border-radius:7px;padding:1px 6px;"
            "font-size:10px;font-weight:600;").arg(sc.name()));
        statusLbl->setTextInteractionFlags(Qt::NoTextInteraction);
        row->addWidget(statusLbl, 0, Qt::AlignVCenter);

        // 右侧：更新时间
        QString ts = n.updatedAt;
        if (ts.length() >= 16)
            ts = ts.mid(5, 11);   // MM-dd HH:mm
        auto* timeLbl = new QLabel(ts, card);
        timeLbl->setStyleSheet(QStringLiteral("font-size:11px;color:%1;").arg(timeColor));
        timeLbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        row->addWidget(timeLbl, 0, Qt::AlignVCenter);

        m_noteList->addItem(item);
        m_noteList->setItemWidget(item, card);
    }

    // 计数
    m_noteCountLabel->setText(QStringLiteral("共 %1 篇").arg(m_displayNotes.size()));
    m_noteList->blockSignals(false);
    updateNoteListActions();

    // 淡入动画（笔记量不大时启用，避免性能开销）
    if (m_displayNotes.size() <= 200 && m_displayNotes.size() > 0) {
        if (auto* oldEff = m_noteList->graphicsEffect()) {
            oldEff->deleteLater();
            m_noteList->setGraphicsEffect(nullptr);
        }
        auto* eff = new QGraphicsOpacityEffect(m_noteList);
        m_noteList->setGraphicsEffect(eff);
        auto* anim = new QPropertyAnimation(eff, "opacity", m_noteList);
        anim->setDuration(180);
        anim->setStartValue(0.25);
        anim->setEndValue(1.0);
        anim->start(QAbstractAnimation::DeleteWhenStopped);
    }
}

// ============================================================================
// 刷新标签栏（显示当前笔记的标签）
// ============================================================================
void MainWindow::refreshTagBar()
{
    int nid = currentNoteId();
    m_tagBar->setAllTags(DatabaseManager::instance().allTags());
    if (nid > 0)
        m_tagBar->setTags(DatabaseManager::instance().tagsOfNote(nid));
    else
        m_tagBar->clear();
}

// ============================================================================
// 刷新编辑器（显示当前笔记内容）
// ============================================================================
void MainWindow::refreshEditor()
{
    int nid = currentNoteId();
    if (nid <= 0) {
        // 没有选中笔记 → 显示欢迎页
        m_editorStack->setCurrentWidget(m_welcomePage);
        m_editingNoteId = -1;
        m_editor->setEnabled(false);
        return;
    }
    m_editorStack->setCurrentWidget(m_editor);
    m_editor->setEnabled(true);
    Note n = DatabaseManager::instance().noteById(nid);
    m_switching = true;
    m_editor->setContent(n.content);
    m_editor->setTitle(n.title);
    m_editor->setModified(false);
    m_editingNoteId = nid;
    m_switching = false;
    refreshTitle();
}

// ============================================================================
// 加载笔记（切换前保存旧笔记）
// ============================================================================
void MainWindow::loadNote(int noteId)
{
    if (noteId == m_editingNoteId && noteId > 0)
        return;
    saveCurrentNote();
    m_currentNoteId = noteId;
    refreshEditor();
    refreshTagBar();
}

void MainWindow::saveCurrentNote(bool force)
{
    if (m_editingNoteId <= 0 || m_switching)
        return;
    if (!force && !m_editor->isModified())
        return;

    Note n = DatabaseManager::instance().noteById(m_editingNoteId);
    n.content = m_editor->content();
    n.title   = m_editor->title();
    DatabaseManager::instance().updateNote(n);
    m_editor->setModified(false);
    m_editor->markSaved();   // 更新底部"已保存"标记
    if (m_mascot) {
        m_mascot->celebrate();   // 三连跳 + 翻跟斗
        static const QStringList praises = {
            QStringLiteral("已保存！"), QStringLiteral("安全了~"),
            QStringLiteral("记录得好！"), QStringLiteral("干得漂亮！")
        };
        m_mascot->say(praises[qrand() % praises.size()]);
    }
    statusBar()->showMessage(QStringLiteral("已保存：%1").arg(n.title), 2000);

    // 若列表可见则局部刷新（标题可能变化）
    if (m_viewMode == ViewCategory || m_viewMode == ViewAll ||
        m_viewMode == ViewFavorite || m_viewMode == ViewSearch) {
        refreshNoteList();
        // 恢复选中
        for (int i = 0; i < m_noteList->count(); ++i) {
            if (m_noteList->item(i)->data(Qt::UserRole).toInt() == m_editingNoteId) {
                m_noteList->setCurrentRow(i);
                break;
            }
        }
    }
}

// ============================================================================
// 当前选中的笔记 id
// ============================================================================
int MainWindow::currentNoteId() const
{
    if (m_viewMode == ViewTrash) {
        auto* item = m_noteList->currentItem();
        return item ? item->data(Qt::UserRole).toInt() : -1;
    }
    return m_currentNoteId;
}

// ============================================================================
// 视图切换
// ============================================================================
void MainWindow::setCurrentView(ViewMode mode, int categoryId, const QString& tag)
{
    saveCurrentNote();
    m_viewMode = mode;
    m_viewCategoryId = categoryId;
    m_viewTag = tag;
    m_currentNoteId = -1;

    switch (mode) {
    case ViewAll:      m_viewTitle->setText(QStringLiteral("📚 全部笔记")); break;
    case ViewCategory: m_viewTitle->setText(QStringLiteral("📁 %1").arg(
                            DatabaseManager::instance().categoryName(categoryId).isEmpty()
                                ? QStringLiteral("未分类") : DatabaseManager::instance().categoryName(categoryId))); break;
    case ViewFavorite: m_viewTitle->setText(QStringLiteral("⭐ 收藏")); break;
    case ViewTrash:    m_viewTitle->setText(QStringLiteral("🗑 回收站")); break;
    case ViewTag:      m_viewTitle->setText(QStringLiteral("# %1").arg(tag)); break;
    case ViewSearch:   m_viewTitle->setText(QStringLiteral("🔍 搜索: %1").arg(m_searchEdit->text())); break;
    }

    refreshNoteList();
    refreshEditor();
    refreshTagBar();
    updateNoteListActions();
    refreshTitle();
}

void MainWindow::showAllNotes()    { setCurrentView(ViewAll); }
void MainWindow::showFavorites()   { setCurrentView(ViewFavorite); }
void MainWindow::showTrash()       { setCurrentView(ViewTrash); }

// ============================================================================
// 分类操作
// ============================================================================
void MainWindow::onAddCategory()
{
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("新建分类"),
                                         QStringLiteral("分类名称:"), QLineEdit::Normal, QString(), &ok);
    if (ok && !name.trimmed().isEmpty()) {
        DatabaseManager::instance().addCategory(name.trimmed());
        refreshCategoryTree();
    }
}

void MainWindow::onRenameCategory()
{
    QTreeWidgetItem* item = m_categoryTree->currentItem();
    if (!item) return;
    int cid = item->data(0, Qt::UserRole).toInt();
    if (cid <= 0) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, QStringLiteral("重命名分类"),
                                         QStringLiteral("新名称:"), QLineEdit::Normal,
                                         item->text(0), &ok);
    if (ok && !name.trimmed().isEmpty()) {
        DatabaseManager::instance().updateCategory(cid, name.trimmed(), 0);
        refreshCategoryTree();
        if (m_viewMode == ViewCategory && m_viewCategoryId == cid)
            setCurrentView(ViewCategory, cid);
    }
}

void MainWindow::onDeleteCategory()
{
    QTreeWidgetItem* item = m_categoryTree->currentItem();
    if (!item) return;
    int cid = item->data(0, Qt::UserRole).toInt();
    if (cid <= 0) return;

    int count = DatabaseManager::instance().countNotesInCategory(cid);
    QString msg = QStringLiteral("删除分类「%1」？\n该分类下的 %2 篇笔记将移入「未分类」。")
                          .arg(item->text(0)).arg(count);
    if (QMessageBox::question(this, QStringLiteral("删除分类"), msg) == QMessageBox::Yes) {
        DatabaseManager::instance().deleteCategory(cid);
        refreshCategoryTree();
        if (m_viewMode == ViewCategory)
            setCurrentView(ViewAll);
    }
}

void MainWindow::onCategoryChanged()
{
    QTreeWidgetItem* item = m_categoryTree->currentItem();
    if (!item) return;
    int id = item->data(0, Qt::UserRole).toInt();
    QString type = item->data(0, Qt::UserRole + 1).toString();

    if (type == "all")   setCurrentView(ViewAll);
    else if (type == "fav") setCurrentView(ViewFavorite);
    else if (type == "trash") setCurrentView(ViewTrash);
    else if (type == "cat") setCurrentView(ViewCategory, id);
}

// ============================================================================
// 笔记重新归类（笔记列表右键「移动到分类」/ 拖拽到左侧分类树）
// ============================================================================
void MainWindow::moveNotesToCategory(const QVector<int>& noteIds, int categoryId)
{
    if (noteIds.isEmpty())
        return;

    DatabaseManager& db = DatabaseManager::instance();
    int moved = 0;
    for (int id : noteIds) {
        if (id > 0 && db.setNoteCategory(id, categoryId))
            ++moved;
    }
    if (moved <= 0)
        return;

    QString name = (categoryId > 0) ? db.categoryName(categoryId) : QString();
    if (name.isEmpty())
        name = QStringLiteral("未分类");

    refreshCategoryTree();
    refreshNoteList();

    if (m_mascot) {
        m_mascot->say(moved > 1
            ? QStringLiteral("%1 篇笔记都搬到「%2」了 📂").arg(moved).arg(name)
            : QStringLiteral("已移入「%1」📂").arg(name));
    }
    statusBar()->showMessage(QStringLiteral("已把 %1 篇笔记移到「%2」").arg(moved).arg(name), 2500);
}

// ============================================================================
// 吉祥物：巡逻范围（靠边 / 全窗口）+ 让路区（编辑区）
// ============================================================================
void MainWindow::updateMascotPlayArea()
{
    if (!m_mascot)
        return;

    m_mascotRoam = m_mascot->roamFull();

    // 靠边模式：只在左侧栏范围内走动，绝不压到编辑区
    int leftW = 220;
    if (m_vSplitter) {
        if (QWidget* left = m_vSplitter->widget(0)) {
            if (left->isVisible() && left->width() > 60)
                leftW = left->width();
        }
    }

    const int xMin = 4;
    const int xMax = m_mascotRoam ? qMax(leftW, width() - 4) : qMax(leftW, 200);
    m_mascot->setPlayArea(xMin, xMax);
    m_mascot->setBaseY(height() - statusBar()->height() - 122);

    // 让路区：编辑区（鼠标在这里时小人自动淡出，不抢视线）
    QRect busy;
    if (m_editorStack && m_editorStack->isVisible())
        busy = QRect(m_editorStack->mapToGlobal(QPoint(0, 0)), m_editorStack->size());
    m_mascot->setBusyRect(m_mascotRoam ? busy : QRect());

    // 越界校正（切模式后立刻回到合法范围）
    QPoint p = m_mascot->pos();
    int nx = qBound(xMin, p.x(), qMax(xMin, xMax - m_mascot->width()));
    if (nx != p.x())
        m_mascot->move(nx, p.y());
}

// ============================================================================
// 笔记操作
// ============================================================================
void MainWindow::onNewNote()
{
    NoteDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted)
        return;

    Note note;
    note.title    = dlg.generatedName();
    note.content  = QStringLiteral("<p></p>");
    note.categoryId = dlg.categoryId();

    int newId = DatabaseManager::instance().addNote(note);
    if (newId > 0) {
        // 切换到该分类视图并选中新笔记
        m_viewMode = ViewCategory;
        m_viewCategoryId = note.categoryId;
        refreshCategoryTree();
        setCurrentView(ViewCategory, note.categoryId);
        m_currentNoteId = newId;
        refreshEditor();
        refreshTagBar();
        if (m_mascot)
            m_mascot->say(QStringLiteral("新笔记！🎉 加油写～"));
        statusBar()->showMessage(QStringLiteral("已创建笔记：%1").arg(note.title), 2000);
    }
}

void MainWindow::onDeleteNote()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    if (QMessageBox::question(this, QStringLiteral("删除笔记"),
                              QStringLiteral("将笔记移入回收站？")) == QMessageBox::Yes) {
        DatabaseManager::instance().deleteNote(nid);
        if (m_editingNoteId == nid) {
            m_editingNoteId = -1;
            m_currentNoteId = -1;
        }
        if (m_mascot)
            m_mascot->say(QStringLiteral("移入回收站啦，还能找回哦"));
        setCurrentView(m_viewMode, m_viewCategoryId, m_viewTag);
    }
}

void MainWindow::onRestoreNote()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    DatabaseManager::instance().restoreNote(nid);
    setCurrentView(ViewTrash);
}

void MainWindow::onPurgeNote()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    if (QMessageBox::warning(this, QStringLiteral("彻底删除"),
                             QStringLiteral("彻底删除该笔记？此操作不可恢复！")) == QMessageBox::Yes) {
        DatabaseManager::instance().purgeNote(nid);
        setCurrentView(ViewTrash);
    }
}

void MainWindow::onEmptyTrash()
{
    if (DatabaseManager::instance().notesInRecycleBin().isEmpty()) {
        QMessageBox::information(this, QStringLiteral("回收站"), QStringLiteral("回收站是空的"));
        return;
    }
    if (QMessageBox::warning(this, QStringLiteral("清空回收站"),
                             QStringLiteral("确定清空回收站？所有笔记将被永久删除，不可恢复！")) == QMessageBox::Yes) {
        DatabaseManager::instance().purgeAllDeleted();
        setCurrentView(ViewTrash);
    }
}

void MainWindow::onToggleFavorite()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    Note n = DatabaseManager::instance().noteById(nid);
    n.isFavorite = !n.isFavorite;
    DatabaseManager::instance().updateNote(n);
    refreshNoteList();
    refreshTitle();
    if (m_mascot)
        m_mascot->say(n.isFavorite ? QStringLiteral("⭐ 收藏成功！它很重要吧")
                                   : QStringLiteral("取消收藏了"));
    statusBar()->showMessage(n.isFavorite ? QStringLiteral("已收藏 ★") : QStringLiteral("已取消收藏"), 1500);
}

void MainWindow::onNoteListItemClicked(QListWidgetItem* item)
{
    if (!item) return;
    int nid = item->data(Qt::UserRole).toInt();
    if (m_viewMode == ViewTrash) {
        // 回收站：仅预览，不允许编辑
        m_currentNoteId = nid;
        refreshEditor();
        refreshTagBar();
    } else {
        loadNote(nid);
    }
    updateNoteListActions();
}

void MainWindow::onNoteListItemDoubleClicked(QListWidgetItem* item)
{
    if (!item) return;
    int nid = item->data(Qt::UserRole).toInt();
    if (m_viewMode == ViewTrash) {
        onRestoreNote();
    } else {
        loadNote(nid);
    }
}

// ============================================================================
// 自动保存
// ============================================================================
void MainWindow::onAutoSave()
{
    saveCurrentNote(true);
    statusBar()->showMessage(QStringLiteral("自动保存完成"), 1500);
}

// ============================================================================
// 搜索 / 标签 / 排序
// ============================================================================
void MainWindow::onSearchTextChanged(const QString& text)
{
    if (text.trimmed().isEmpty()) {
        if (m_viewMode == ViewSearch)
            setCurrentView(ViewAll);
        return;
    }
    if (m_viewMode != ViewSearch)
        saveCurrentNote();
    m_viewMode = ViewSearch;
    m_viewTitle->setText(QStringLiteral("🔍 搜索: %1").arg(text.trimmed()));
    refreshNoteList();
    refreshEditor();
}

void MainWindow::onTagClicked(const QString& tag)
{
    setCurrentView(ViewTag, 0, tag);
}

void MainWindow::onAddTagToNote()
{
    int nid = currentNoteId();
    if (nid <= 0) {
        statusBar()->showMessage(QStringLiteral("请先选择一篇笔记"), 1500);
        return;
    }
    // 弹出输入框
    bool ok = false;
    QString tag = QInputDialog::getText(this, QStringLiteral("添加标签"),
                                        QStringLiteral("标签名:"), QLineEdit::Normal, QString(), &ok);
    if (ok && !tag.trimmed().isEmpty()) {
        DatabaseManager::instance().addTagToNote(nid, tag.trimmed());
        refreshTagBar();
    }
}

void MainWindow::onSortChanged(int)
{
    refreshNoteList();
    // 保持当前选中笔记
    int nid = m_currentNoteId;
    if (nid > 0) {
        for (int i = 0; i < m_noteList->count(); ++i) {
            if (m_noteList->item(i)->data(Qt::UserRole).toInt() == nid) {
                m_noteList->setCurrentRow(i);
                break;
            }
        }
    }
}

// ============================================================================
// 导入导出
// ============================================================================
void MainWindow::onImportFile()
{
    QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("导入笔记文件"), QString(),
        QStringLiteral("笔记文件 (*.md *.txt);;所有文件 (*)"));
    if (files.isEmpty()) return;

    int catId = (m_viewMode == ViewCategory) ? m_viewCategoryId : 0;
    for (const QString& f : files) {
        QFile file(f);
        if (!file.open(QFile::ReadOnly | QFile::Text)) continue;
        QTextStream ts(&file);
        ts.setCodec("UTF-8");
        QString text = ts.readAll();
        file.close();

        QFileInfo fi(f);
        Note n;
        n.title = fi.completeBaseName();
        // 纯文本 → HTML（简单转义 + 换行）
        QString escaped = text.toHtmlEscaped().replace("\n", "<br>");
        n.content = QStringLiteral("<p>%1</p>").arg(escaped);
        n.categoryId = catId;
        DatabaseManager::instance().addNote(n);
    }
    setCurrentView(ViewCategory, catId);
    if (m_mascot)
        m_mascot->say(QStringLiteral("导入完成 📥"));
    statusBar()->showMessage(QStringLiteral("导入完成：%1 篇").arg(files.size()), 2000);
}

void MainWindow::onExportNoteAsMd()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    Note n = DatabaseManager::instance().noteById(nid);
    QString defaultName = n.title + QStringLiteral(".md");
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出 Markdown"),
                                                defaultName, QStringLiteral("Markdown (*.md)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QFile::WriteOnly | QFile::Text)) return;
    QTextStream ts(&f);
    ts.setCodec("UTF-8");
    ts << "# " << n.title << "\n\n"
       << "> 创建: " << n.createdAt << "　更新: " << n.updatedAt << "\n\n"
       << "---\n\n"
       << n.plainText() << "\n";
    f.close();
    if (m_mascot)
        m_mascot->say(QStringLiteral("导出成功 📤"));
    statusBar()->showMessage(QStringLiteral("已导出: %1").arg(path), 2000);
}

void MainWindow::onExportNoteAsTxt()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    Note n = DatabaseManager::instance().noteById(nid);
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出 TXT"),
                                                n.title + QStringLiteral(".txt"), QStringLiteral("文本 (*.txt)"));
    if (path.isEmpty()) return;
    QFile f(path);
    if (!f.open(QFile::WriteOnly | QFile::Text)) return;
    QTextStream ts(&f);
    ts.setCodec("UTF-8");
    ts << n.plainText() << "\n";
    f.close();
    if (m_mascot)
        m_mascot->say(QStringLiteral("导出成功 📤"));
    statusBar()->showMessage(QStringLiteral("已导出: %1").arg(path), 2000);
}

void MainWindow::onExportNoteAsHtml()
{
    int nid = currentNoteId();
    if (nid <= 0) return;
    Note n = DatabaseManager::instance().noteById(nid);
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出 HTML"),
                                                n.title + QStringLiteral(".html"), QStringLiteral("HTML (*.html)"));
    if (path.isEmpty()) return;

    // 主题适配：暗色主题导出深底浅字（否则浅色文字在白底上看不清）
    const bool dark = (m_theme == "dark");
    const QString bg        = dark ? QStringLiteral("#1e2230") : QStringLiteral("#ffffff");
    const QString textColor = dark ? QStringLiteral("#d8dbe2") : QStringLiteral("#333333");
    const QString borderC   = dark ? QStringLiteral("#3a4154") : QStringLiteral("#d0d5e0");

    QString html = QStringLiteral(
        "<!DOCTYPE html>\n"
        "<html lang=\"zh-CN\"><head><meta charset=\"utf-8\">\n"
        "<title>%1</title>\n"
        "<style>\n"
        "  body{background:%2;color:%3;font-family:'Microsoft YaHei UI','微软雅黑',sans-serif;"
        "font-size:14px;line-height:1.8;padding:28px 40px;margin:0;max-width:1000px;}\n"
        "  h1,h2,h3,h4{color:%3;}\n"
        "  a{color:%4;}\n"
        "  table{border-collapse:collapse;width:96%;margin:10px auto;}\n"
        "  td,th{border:1px solid %5;padding:7px 10px;text-align:left;}\n"
        "  img{max-width:100%;height:auto;}\n"
        "  code,pre{font-family:Consolas,'Courier New',monospace;}\n"
        "  pre{background:#262a32;color:#ececec;border:1px solid %5;border-radius:8px;padding:12px 14px;white-space:pre-wrap;word-break:break-all;}\n"
        "</style></head>\n"
        "<body>%6\n"
        "</body></html>\n")
        .arg(n.title.toHtmlEscaped(),
             bg, textColor,
             dark ? QStringLiteral("#6ea8fe") : QStringLiteral("#1a73e8"),
             borderC,
             n.content);

    QFile f(path);
    if (!f.open(QFile::WriteOnly | QFile::Text)) {
        QMessageBox::warning(this, QStringLiteral("导出 HTML"),
                             QStringLiteral("无法写入文件，请检查路径"));
        return;
    }
    QTextStream ts(&f);
    ts.setCodec("UTF-8");
    ts << html;
    f.close();
    if (m_mascot)
        m_mascot->say(QStringLiteral("导出成功 📤"));
    statusBar()->showMessage(QStringLiteral("已导出: %1").arg(path), 2000);
}

void MainWindow::onExportCategory()
{
    if (m_viewMode != ViewCategory) {
        QMessageBox::information(this, QStringLiteral("导出分类"),
                                 QStringLiteral("请先在左侧选择一个分类"));
        return;
    }
    QVector<Note> notes = DatabaseManager::instance().notesByCategory(m_viewCategoryId);
    if (notes.isEmpty()) {
        QMessageBox::information(this, QStringLiteral("导出分类"), QStringLiteral("该分类下没有笔记"));
        return;
    }
    QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("选择导出目录"));
    if (dir.isEmpty()) return;

    QString catName = DatabaseManager::instance().categoryName(m_viewCategoryId);
    if (catName.isEmpty()) catName = QStringLiteral("未分类");
    QDir d(dir);
    d.mkpath(catName);
    QString outDir = d.filePath(catName);

    for (const Note& n : notes) {
        QString safeName = n.title;
        safeName.replace(QRegExp("[\\\\/:*?\"<>|]"), "_");
        QFile f(outDir + "/" + safeName + ".md");
        if (!f.open(QFile::WriteOnly | QFile::Text)) continue;
        QTextStream ts(&f);
        ts.setCodec("UTF-8");
        ts << "# " << n.title << "\n\n"
           << "> 创建: " << n.createdAt << "　更新: " << n.updatedAt << "\n\n"
           << "---\n\n"
           << n.plainText() << "\n";
        f.close();
    }
    if (m_mascot)
        m_mascot->say(QStringLiteral("批量导出成功 📤"));
    statusBar()->showMessage(QStringLiteral("已导出 %1 篇到: %2").arg(notes.size()).arg(outDir), 3000);
    QDesktopServices::openUrl(QUrl::fromLocalFile(outDir));
}

// ============================================================================
// 设置 / 标题 / 动作状态
// ============================================================================
void MainWindow::onOpenSettings()
{
    SettingsDialog dlg(this);
    if (dlg.exec() == QDialog::Accepted) {
        // 应用主题
        QString newTheme = DatabaseManager::instance().getSetting("theme", "light");
        if (newTheme != m_theme) {
            m_theme = newTheme;
            applyTheme(m_theme);
        }
        // 重启自动保存定时器
        int intervalMin = DatabaseManager::instance().getSetting("autosave_interval", "3").toInt();
        if (intervalMin < 1) intervalMin = 1;
        m_autoSaveTimer->setInterval(intervalMin * 60 * 1000);
        // 刷新吉祥物形象
        if (m_mascot) {
            m_mascot->setStyle(
                DatabaseManager::instance().getSetting("mascot_role", "0").toInt(),
                DatabaseManager::instance().getSetting("mascot_color", "blue"));
            m_mascot->say(QStringLiteral("换新形象，好看吧～"));
        }
        statusBar()->showMessage(QStringLiteral("设置已应用"), 1500);
    }
}

void MainWindow::refreshTitle()
{
    if (m_editingNoteId > 0) {
        Note n = DatabaseManager::instance().noteById(m_editingNoteId);
        QString fav = n.isFavorite ? " ★" : "";
        setWindowTitle(QStringLiteral("%1 — NoteBook 笔记整理系统").arg(n.title + fav));
    } else {
        setWindowTitle(QStringLiteral("NoteBook 笔记整理系统"));
    }
}

// ============================================================================
// 学习仪表盘
// ============================================================================
void MainWindow::onOpenDashboard()
{
    LearningDashboard dlg(this);
    dlg.exec();
}

// ============================================================================
// 全屏专注编辑：隐藏左侧（分类树+列表），编辑器占满整个窗口
// ============================================================================
void MainWindow::toggleFocusMode()
{
    m_focusMode = !m_focusMode;
    QWidget* left = m_vSplitter->widget(0);
    QWidget* mid  = m_vSplitter->widget(1);
    if (!left || !mid)
        return;

    if (m_focusMode) {
        m_normalSizes = m_vSplitter->sizes();
        left->hide();
        mid->hide();
        // 专注模式：小人先撤（别挡着一整屏正文）
        if (m_mascot)
            m_mascot->hide();
        statusBar()->showMessage(
            QStringLiteral("专注模式：再点一次工具栏「🖥️ 专注编辑」退出"), 3000);
    } else {
        left->show();
        mid->show();
        if (!m_normalSizes.isEmpty())
            m_vSplitter->setSizes(m_normalSizes);
        if (m_mascot) {
            m_mascot->show();
            m_mascot->raise();
            m_mascot->say(QStringLiteral("我回来啦～"));
        }
        updateMascotPlayArea();
        statusBar()->showMessage(QStringLiteral("已退出专注模式"), 2000);
    }
    m_editor->setFocus();
}

void MainWindow::updateNoteListActions()
{
    bool isTrash = (m_viewMode == ViewTrash);
    int nid = currentNoteId();
    bool hasNote = nid > 0;

    m_actNew->setEnabled(true);
    m_actFavorite->setVisible(!isTrash);
    m_actDelete->setVisible(!isTrash);
    m_actRestore->setVisible(isTrash);
    m_actPurge->setVisible(isTrash);
    m_actEmptyTrash->setVisible(isTrash);
    m_actExportMd->setVisible(!isTrash);
    m_actExportTxt->setVisible(!isTrash);
    m_actExportHtml->setVisible(!isTrash);

    m_actFavorite->setEnabled(hasNote && !isTrash);
    m_actDelete->setEnabled(hasNote && !isTrash);
    m_actRestore->setEnabled(hasNote);
    m_actPurge->setEnabled(hasNote);
    m_actExportMd->setEnabled(hasNote && !isTrash);
    m_actExportTxt->setEnabled(hasNote && !isTrash);
    m_actExportHtml->setEnabled(hasNote && !isTrash);
    m_actExportCategory->setEnabled(m_viewMode == ViewCategory);
}

// ============================================================================
// 主题
// ============================================================================
void MainWindow::applyTheme(const QString& theme)
{
    QString qssFile = (theme == "dark") ? QStringLiteral("qss/dark.qss")
                                        : QStringLiteral("qss/style.qss");
    QFile f(QApplication::applicationDirPath() + "/" + qssFile);
    if (f.open(QFile::ReadOnly))
        qApp->setStyleSheet(QString::fromUtf8(f.readAll()));
    // 刷新列表卡片样式
    refreshNoteList();
}

// ============================================================================
// 关闭事件：保存
// ============================================================================
void MainWindow::closeEvent(QCloseEvent* event)
{
    saveCurrentNote(true);
    event->accept();
}

// ============================================================================
// 动画：鼠标光晕跟随（双层：外层拖尾 + 内层亮点紧贴）
// ============================================================================
void MainWindow::setupGlowFollower()
{
    bool dark = (m_theme == "dark");

    // 外层大光晕（拖尾感，跟得慢）
    m_glow = new QLabel(this);
    m_glow->setFixedSize(360, 360);
    m_glow->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_glow->setAttribute(Qt::WA_TranslucentBackground);
    m_glow->setStyleSheet(dark
        ? QStringLiteral("background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5,"
                         "stop:0 rgba(56,132,255,0.38), stop:0.6 rgba(56,132,255,0.14), stop:1 rgba(56,132,255,0));")
        : QStringLiteral("background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5,"
                         "stop:0 rgba(124,92,240,0.38), stop:0.6 rgba(124,92,240,0.14), stop:1 rgba(124,92,240,0));"));

    // 内层亮点（紧贴鼠标，跟得快）
    m_glowCore = new QLabel(this);
    m_glowCore->setFixedSize(130, 130);
    m_glowCore->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_glowCore->setAttribute(Qt::WA_TranslucentBackground);
    m_glowCore->setStyleSheet(dark
        ? QStringLiteral("background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5,"
                         "stop:0 rgba(96,165,250,0.55), stop:1 rgba(96,165,250,0));")
        : QStringLiteral("background: qradialgradient(cx:0.5, cy:0.5, radius:0.5, fx:0.5, fy:0.5,"
                         "stop:0 rgba(139,92,246,0.50), stop:1 rgba(139,92,246,0));"));

    // 初始定位：窗口中央偏下
    m_glowTarget = QPoint(width() / 2, height() / 2);
    m_glow->move(m_glowTarget - QPoint(180, 180));
    m_glowCore->move(m_glowTarget - QPoint(65, 65));
    m_glow->hide();
    m_glowCore->hide();

    // 30ms 插值移动，平滑跟手
    m_glowTimer = new QTimer(this);
    m_glowTimer->setInterval(30);
    connect(m_glowTimer, &QTimer::timeout, this, &MainWindow::onGlowTick);
    m_glowTimer->start();
}

// 全局事件过滤：跟踪鼠标位置
bool MainWindow::eventFilter(QObject* /*obj*/, QEvent* event)
{
    switch (event->type()) {
    case QEvent::MouseMove:
        m_glowTarget = mapFromGlobal(QCursor::pos());
        if (!m_glow->isVisible()) {
            m_glow->show();
            m_glowCore->show();
        }
        if (m_mascot)
            m_mascot->setLookTarget(QCursor::pos());
        if (m_edgeBars)
            m_edgeBars->setCursorTarget(QCursor::pos());
        break;
    case QEvent::Leave:
        m_glow->hide();
        m_glowCore->hide();
        break;
    default:
        break;
    }
    return false;   // 不拦截事件
}

void MainWindow::onGlowTick()
{
    QPoint center = m_glow->pos() + QPoint(180, 180);
    QPoint diff = m_glowTarget - center;
    if (diff.manhattanLength() > 2)
        m_glow->move(m_glow->pos() + diff * 0.12);      // 外层：慢，拖尾

    QPoint coreCenter = m_glowCore->pos() + QPoint(65, 65);
    QPoint cdiff = m_glowTarget - coreCenter;
    if (cdiff.manhattanLength() > 2)
        m_glowCore->move(m_glowCore->pos() + cdiff * 0.34);   // 内层：快，紧贴

    m_glow->raise();
    m_glowCore->raise();
}

// ============================================================================
// 动画：窗口彩色边框随字数变色（蓝→红），输入区保持白色不受影响
// ============================================================================
void MainWindow::setupBorderColorLink()
{
    m_borderGlow = new BorderGlowWidget(this);
    m_borderGlow->setGeometry(rect());

    bool dark = (m_theme == "dark");
    m_borderColor = QColor::fromHsv(220, dark ? 90 : 120, dark ? 160 : 130);
    applyBorderColor(m_borderColor);

    m_borderAnim = new QVariantAnimation(this);
    m_borderAnim->setDuration(800);
    m_borderAnim->setEasingCurve(QEasingCurve::InOutQuad);
    connect(m_borderAnim, &QVariantAnimation::valueChanged, this, &MainWindow::onBorderColorTick);

    // 字数变化 → 边框颜色联动
    connect(m_editor, &NoteEditor::contentChanged, this, &MainWindow::updateBorderColor);
    updateBorderColor();
}

void MainWindow::updateBorderColor()
{
    int count = m_editor->wordCount();
    double t = qBound(0.0, std::sqrt(double(count) / 2500.0), 1.0);
    int hue = qRound(220 - 220 * t);
    bool dark = (m_theme == "dark");
    QColor target = QColor::fromHsv(hue, dark ? 110 : 150, dark ? 170 : 145);

    m_borderAnim->stop();
    m_borderAnim->setStartValue(m_borderColor);
    m_borderAnim->setEndValue(target);
    m_borderAnim->start();
}

void MainWindow::onBorderColorTick(const QVariant& color)
{
    m_borderColor = color.value<QColor>();
    applyBorderColor(m_borderColor);
}

void MainWindow::applyBorderColor(const QColor& c)
{
    m_borderGlow->setColor(c);
    m_borderGlow->raise();
    if (m_hudOverlay) m_hudOverlay->raise();
    if (m_edgeBars) m_edgeBars->raise();
    if (m_mascot) m_mascot->raise();
    if (m_glow) m_glow->raise();
    if (m_glowCore) m_glowCore->raise();
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    QMainWindow::resizeEvent(event);
    if (m_borderGlow)
        m_borderGlow->setGeometry(rect());
    if (m_hudOverlay)
        m_hudOverlay->setGeometry(rect());
    if (m_edgeBars)
        m_edgeBars->setGeometry(rect());
    if (m_mascot) {
        updateMascotPlayArea();
        m_mascot->raise();
    }
}

// ============================================================================
// 欢迎页：功能介绍板块
// 样式定义在 qss（#welcomePage / #featCard / #welcomeTitle 等），随主题切换
// ============================================================================
QWidget* MainWindow::buildWelcomePage()
{
    auto* page = new QWidget(this);
    page->setObjectName(QStringLiteral("welcomePage"));

    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(44, 28, 44, 28);
    outer->setSpacing(14);

    // 标题
    auto* title = new QLabel(QStringLiteral("🎉 欢迎使用 NoteBook"), page);
    title->setObjectName(QStringLiteral("welcomeTitle"));
    title->setAlignment(Qt::AlignCenter);
    outer->addWidget(title);

    auto* subtitle = new QLabel(QStringLiteral("你的学习笔记 · 代码 · 灵感之家"), page);
    subtitle->setObjectName(QStringLiteral("welcomeSub"));
    subtitle->setAlignment(Qt::AlignCenter);
    outer->addWidget(subtitle);
    outer->addSpacing(10);

    // 功能卡片网格（4 列）
    struct Feature { QString icon, name, desc; };
    const QVector<Feature> feats = {
        {QStringLiteral("📝"), QStringLiteral("富文本笔记"), QStringLiteral("图文混排，所见即所得\n粗体 / 颜色 / 列表 / 对齐")},
        {QStringLiteral("⚡"), QStringLiteral("自动命名"), QStringLiteral("{date}_{title} 模板\n实时预览，一键生成")},
        {QStringLiteral("📁"), QStringLiteral("分类 + 标签"), QStringLiteral("多级分类树\n跨分类标签检索")},
        {QStringLiteral("🖥️"), QStringLiteral("代码卡片"), QStringLiteral("IDE 风格代码块\n9 种语言 + Tab 缩进")},
        {QStringLiteral("🎴"), QStringLiteral("多彩卡片"), QStringLiteral("提示 / 表格 / 图片 / 链接\n公式卡片随心排版")},
        {QStringLiteral("🤖"), QStringLiteral("AI 助手"), QStringLiteral("总结 / 翻译 / 润色 / 解释\n选中即用")},
        {QStringLiteral("🔍"), QStringLiteral("搜索收藏"), QStringLiteral("全文搜索 + 收藏\n回收站防误删")},
        {QStringLiteral("💾"), QStringLiteral("数据安全"), QStringLiteral("SQLite 单文件存储\n自动保存 + 双主题")},
    };

    auto* grid = new QGridLayout();
    grid->setSpacing(12);
    int col = 0, row = 0;
    for (const Feature& f : feats) {
        auto* card = new QFrame(page);
        card->setObjectName(QStringLiteral("featCard"));
        auto* lay = new QVBoxLayout(card);
        lay->setSpacing(4);

        auto* iconLbl = new QLabel(f.icon, card);
        iconLbl->setObjectName(QStringLiteral("featIcon"));
        auto* nameLbl = new QLabel(f.name, card);
        nameLbl->setObjectName(QStringLiteral("featTitle"));
        auto* descLbl = new QLabel(f.desc, card);
        descLbl->setObjectName(QStringLiteral("featDesc"));
        descLbl->setWordWrap(true);

        lay->addWidget(iconLbl);
        lay->addWidget(nameLbl);
        lay->addWidget(descLbl);
        lay->addStretch();
        grid->addWidget(card, row, col);
        if (++col >= 4) { col = 0; ++row; }
    }
    outer->addLayout(grid);
    outer->addSpacing(8);

    // 快捷上手
    auto* tips = new QLabel(QStringLiteral(
        "🚀 快捷上手：\n"
        "1. 点左侧「📚 全部笔记」→ 工具栏「＋ 新建」创建第一篇笔记\n"
        "2. 用工具栏卡片模块排版：代码卡 / 提示卡 / 表格 / 图片 / 公式\n"
        "3. 建分类、贴标签整理笔记，选中文字用 🤖 AI 助手协助"), page);
    tips->setObjectName(QStringLiteral("welcomeTips"));
    tips->setWordWrap(true);
    outer->addWidget(tips);

    // 开始按钮
    auto* startBtn = new QPushButton(QStringLiteral("🚀 开始写第一篇笔记"), page);
    startBtn->setObjectName(QStringLiteral("btnPrimary"));
    startBtn->setCursor(Qt::PointingHandCursor);
    startBtn->setStyleSheet(QStringLiteral("font-size:15px;padding:12px 42px;"));
    connect(startBtn, &QPushButton::clicked, this, &MainWindow::onNewNote);
    auto* btnRow = new QHBoxLayout();
    btnRow->addStretch();
    btnRow->addWidget(startBtn);
    btnRow->addStretch();
    outer->addLayout(btnRow);
    outer->addStretch();

    return page;
}

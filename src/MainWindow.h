#pragma once

#include <QMainWindow>
#include <QVector>

#include "Note.h"

class QTreeWidget;
class QTreeWidgetItem;
class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QLabel;
class QSplitter;
class QTimer;
class QMenu;
class QToolBar;
class QVariantAnimation;
class QStackedWidget;
class QFrame;
class BorderGlowWidget;
class EdgeBarsWidget;
class HudOverlay;
class MascotWidget;
class NoteEditor;
class TagBar;
class QComboBox;

// ============================================================================
// MainWindow - 主窗口
// 三栏布局：分类树 | 笔记列表 | 编辑器
// ============================================================================
class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // 视图模式
    enum ViewMode {
        ViewAll,        // 全部笔记
        ViewCategory,   // 分类视图
        ViewFavorite,   // 收藏
        ViewTrash,      // 回收站
        ViewTag,        // 标签
        ViewSearch      // 搜索结果
    };

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

private slots:
    // 分类
    void onAddCategory();
    void onRenameCategory();
    void onDeleteCategory();
    void onCategoryChanged();
    // 笔记
    void onNewNote();
    void onDeleteNote();
    void onPurgeNote();
    void onRestoreNote();
    void onEmptyTrash();
    void onToggleFavorite();
    void onNoteListItemClicked(QListWidgetItem* item);
    void onNoteListItemDoubleClicked(QListWidgetItem* item);
    // 编辑
    void onAutoSave();
    void onSearchTextChanged(const QString& text);
    void onTagClicked(const QString& tag);
    void onSortChanged(int index);
    // 视图切换
    void showAllNotes();
    void showFavorites();
    void showTrash();
    // 导入导出
    void onExportNoteAsMd();
    void onExportNoteAsTxt();
    void onExportNoteAsHtml();
    void onExportCategory();
    void onImportFile();
    // 其他
    void onOpenSettings();
    void onAddTagToNote();
    void onOpenDashboard();          // 学习仪表盘
    void toggleFocusMode();          // 全屏专注编辑（隐藏侧栏）

    // 动画
    void onGlowTick();
    void onBorderColorTick(const QVariant& color);

private:
    void buildUi();
    void buildMenusAndToolBar();
    void applyTheme(const QString& theme);

    void refreshCategoryTree();
    void refreshNoteList();
    void refreshTagBar();
    void refreshEditor();
    void refreshTitle();

    void loadNote(int noteId);
    void saveCurrentNote(bool force = false);
    int  currentNoteId() const;
    void setCurrentView(ViewMode mode, int categoryId = 0, const QString& tag = QString());
    void updateNoteListActions();
    void moveNotesToCategory(const QVector<int>& noteIds, int categoryId);   // 笔记重新归类
    void updateMascotPlayArea();                                            // 吉祥物巡逻范围/让路区

    // 动画辅助
    void setupGlowFollower();
    void setupBorderColorLink();
    void updateBorderColor();
    void applyBorderColor(const QColor& c);
    // 欢迎页
    QWidget* buildWelcomePage();

    // 内部状态
    ViewMode m_viewMode = ViewAll;
    int      m_viewCategoryId = 0;
    QString  m_viewTag;
    int      m_currentNoteId = -1;
    int      m_editingNoteId = -1;   // 编辑器中正在编辑的笔记
    bool     m_switching = false;    // 防止切换时误保存
    QVector<Note> m_displayNotes;

    // 控件
    QTreeWidget* m_categoryTree = nullptr;
    QListWidget* m_noteList = nullptr;
    QLineEdit*   m_searchEdit = nullptr;
    QLabel*      m_noteCountLabel = nullptr;
    QLabel*      m_viewTitle = nullptr;
    QSplitter*   m_hSplitter = nullptr;
    QSplitter*   m_vSplitter = nullptr;
    bool         m_focusMode = false;       // 专注编辑模式
    QList<int>   m_normalSizes;             // 专注模式前的分栏宽度
    QAction*     m_actFocus = nullptr;      // 专注编辑开关（菜单+工具栏共用）
    NoteEditor*  m_editor = nullptr;
    TagBar*      m_tagBar = nullptr;
    QComboBox*   m_sortCmb = nullptr;
    QTimer*      m_autoSaveTimer = nullptr;

    // 动作
    QAction* m_actNew = nullptr;
    QAction* m_actDelete = nullptr;
    QAction* m_actFavorite = nullptr;
    QAction* m_actRestore = nullptr;
    QAction* m_actPurge = nullptr;
    QAction* m_actEmptyTrash = nullptr;
    QAction* m_actExportMd = nullptr;
    QAction* m_actExportTxt = nullptr;
    QAction* m_actExportHtml = nullptr;
    QAction* m_actExportCategory = nullptr;
    QAction* m_actAddCategory = nullptr;
    QAction* m_actRenameCategory = nullptr;
    QAction* m_actDeleteCategory = nullptr;

    // 动画
    QLabel*          m_glow = nullptr;           // 鼠标光晕（外层）
    QLabel*          m_glowCore = nullptr;       // 鼠标光晕（内层亮点）
    QPoint           m_glowTarget;               // 光晕目标位置
    QTimer*          m_glowTimer = nullptr;
    BorderGlowWidget* m_borderGlow = nullptr;   // 宽渐变彩色相框（随字数变色）
    QVariantAnimation* m_borderAnim = nullptr;   // 边框颜色过渡动画
    QColor           m_borderColor;              // 当前边框颜色
    EdgeBarsWidget*  m_edgeBars = nullptr;       // 四边能量条
    HudOverlay*      m_hudOverlay = nullptr;     // 全息 HUD 覆盖层
    MascotWidget*    m_mascot = nullptr;         // 互动吉祥物（底部巡逻）
    bool             m_mascotRoam = false;       // 吉祥物是否全窗口自由巡逻
    int              m_lastMilestone = 0;        // 字数里程碑（小人鼓励用）

    // 欢迎页
    QStackedWidget*  m_editorStack = nullptr;    // 右栏：编辑器 / 欢迎页 切换
    QWidget*         m_welcomePage = nullptr;

    QString m_theme;
};

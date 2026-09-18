#include <QApplication>
#include <QFile>
#include <QFont>
#include <QDir>
#include <QTranslator>
#include <QLibraryInfo>

#include "MainWindow.h"
#include "DatabaseManager.h"

// ============================================================================
// NoteBook 笔记整理系统 - 程序入口
// ============================================================================
int main(int argc, char* argv[])
{
    // 高 DPI 支持（必须在 QApplication 创建前设置）
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);

    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("NoteBook"));
    QApplication::setApplicationVersion(QStringLiteral("1.0.0"));
    QApplication::setOrganizationName(QStringLiteral("DaiZong"));

    // 加载 Qt 中文翻译（右键菜单/标准对话框变中文）
    // 优先从程序目录加载（部署场景），其次用 Qt 安装目录
    QTranslator qtTranslator;
    QString localTrans = QApplication::applicationDirPath() + "/translations";
    if (!qtTranslator.load(QStringLiteral("qt_zh_CN"), localTrans))
        qtTranslator.load(QStringLiteral("qt_zh_CN"),
                          QLibraryInfo::location(QLibraryInfo::TranslationsPath));
    app.installTranslator(&qtTranslator);

    // 全局字体
    QFont appFont(QStringLiteral("微软雅黑"));
    appFont.setPointSize(10);
    app.setFont(appFont);

    // 打开数据库（默认在可执行文件目录下）
    DatabaseManager::instance().open();

    // 初始主题（避免闪白，先加载 QSS 再显示窗口）
    QString theme = DatabaseManager::instance().getSetting("theme", "light");
    QString qssFile = (theme == "dark") ? QStringLiteral("qss/dark.qss")
                                        : QStringLiteral("qss/style.qss");
    QFile f(QApplication::applicationDirPath() + "/" + qssFile);
    if (f.open(QFile::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(f.readAll()));

    MainWindow w;
    w.show();
    return app.exec();
}

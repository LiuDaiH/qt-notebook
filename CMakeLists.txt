# ============================================================================
# 笔记整理系统 NoteBook - CMake 构建脚本
# 面向 Qt5 + MSVC2017 + CMake，VSCode 友好
# ============================================================================
cmake_minimum_required(VERSION 3.16)

project(NoteBook VERSION 1.0.0 LANGUAGES CXX)

# ---- C++ 标准 ----
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- 自动 MOC / UIC / RCC ----
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

# ----------------------------------------------------------------------------
# Qt 安装路径（本机已配置，与 music-player 保持一致）
# ----------------------------------------------------------------------------
set(CMAKE_PREFIX_PATH "D:/myVScode/QT/5.14.2/msvc2017_64" CACHE PATH "Qt 安装路径")

# ---- 查找 Qt5 组件 ----
# Widgets: 界面; Sql: SQLite 数据库; Network: AI 助手 HTTP 请求; Core/Gui: 基础
find_package(Qt5 COMPONENTS Widgets Sql Network Core Gui REQUIRED)

# ---- 源文件 ----
set(SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/DatabaseManager.cpp
    src/NameGenerator.cpp
    src/NoteEditor.cpp
    src/NoteDialog.cpp
    src/SettingsDialog.cpp
    src/TagBar.cpp
    src/AiAssistant.cpp
    src/AiDialog.cpp
    src/AiHistoryDialog.cpp
    src/StatsDialog.cpp
    src/MascotDialog.cpp
    src/CodeHighlighter.cpp
    src/LearningDashboard.cpp
    src/RichCardUtils.cpp
    src/AnnotationDialog.cpp
)

set(HEADERS
    src/MainWindow.h
    src/DatabaseManager.h
    src/Note.h
    src/Category.h
    src/NameGenerator.h
    src/NoteEditor.h
    src/NoteDialog.h
    src/SettingsDialog.h
    src/TagBar.h
    src/AiAssistant.h
    src/AiDialog.h
    src/AiHistoryDialog.h
    src/StatsDialog.h
    src/MascotDialog.h
    src/CodeHighlighter.h
    src/LearningDashboard.h
    src/RichCardUtils.h
    src/AnnotationDialog.h
)

# ---- 可执行目标 ----
# WIN32 让 Windows 下不弹出黑色控制台窗口
# 附带应用图标（icons/app.rc + app.ico）
add_executable(${PROJECT_NAME} WIN32 ${SOURCES} ${HEADERS}
    ${CMAKE_CURRENT_SOURCE_DIR}/icons/app.rc)

# ---- 链接 Qt5 库 ----
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt5::Widgets
    Qt5::Sql
    Qt5::Network
    Qt5::Core
    Qt5::Gui
)

# ---- 编译选项 (MSVC) ----
if(MSVC)
    # UTF-8 源码编码，避免中文注释乱码
    target_compile_options(${PROJECT_NAME} PRIVATE /utf-8 /W3)
endif()

# ---- 把 qss 样式表复制到构建目录，便于运行时加载 ----
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/qss
            $<TARGET_FILE_DIR:${PROJECT_NAME}>/qss
    COMMENT "复制 QSS 样式表到构建目录"
)

# ---- 数据库文件默认存放于构建目录，同时复制一份默认模板 ----
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_CURRENT_SOURCE_DIR}/resources
            $<TARGET_FILE_DIR:${PROJECT_NAME}>/resources
    COMMENT "复制资源文件到构建目录"
)

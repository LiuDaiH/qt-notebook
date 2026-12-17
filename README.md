# NoteBook 笔记整理系统

一个本地优先的桌面笔记应用，基于 **Qt 5.14.2 + C++17 + SQLite**。

所有数据保存在本地单个 SQLite 文件里，不依赖任何云端服务。

## 📦 下载预编译版（Windows）

不想自己装 Qt 和 Visual Studio 的，直接下编译好的压缩包：

**[NoteBook v1.0.0 — Windows 64 位免安装版（14.5 MB）](https://github.com/LiuDaiH/qt-notebook/releases/download/v1.0.0/NoteBook-v1.0.0-win64.zip)**

解压整个文件夹后双击 `NoteBook.exe` 即可，首次启动会在同目录自动生成空的 `notebook.db`。
系统要求 Windows 10 64 位及以上；包内已带 Qt 运行时、SQLite 驱动、OpenSSL 与 VC++ 运行库。

其他版本和更新记录见 [Releases](https://github.com/LiuDaiH/qt-notebook/releases)。

## ✨ 功能特性

| 模块 | 说明 |
|------|------|
| 📝 富文本编辑 | 粗体/斜体/下划线/删除线、字体字号、颜色/高亮、列表、对齐、代码块、引用块、分割线 |
| 📝 批注 | 正文插 📝 标记，点击弹窗查看/编辑；批注内同样支持代码块与卡片，随笔记一起保存 |
| 📁 分类管理 | 多级文件夹树、递归删除、右键菜单、标签系统、**笔记重新归类（右键菜单 / 拖到分类树上）** |
| ⚡ 自动命名 | 模板变量引擎 `{date}` `{time}` `{category}` `{title}` `{seq}` `{prefix}` `{suffix}`，实时预览 |
| 🔍 搜索排序 | 全文搜索（标题+内容）、收藏、回收站、三种排序方式 |
| 💾 数据安全 | SQLite 单文件存储、自动保存（可设间隔）、回收站防误删 |
| 📤 导入导出 | 导出 Markdown/TXT/HTML、批量导出分类、导入 md/txt |
| 🎨 界面 | 三栏布局、亮/暗双主题、侧栏可折叠 |
| 🤖 AI 助手 | 可配置 API 地址与模型，对话式问答，历史记录留存 |
| 📊 学习面板 | 笔记量统计、学习热力图、分类分布 |
| 🐾 桌面宠物 | 提醒与互动的吉祥物窗口（可选） |
| 🧩 代码高亮 | 笔记内代码块语法高亮 |

## 🚀 构建

环境要求：

- **Qt 5.14.2**（MSVC2017 64bit）
- **CMake** ≥ 3.16
- **Visual Studio 2019/2022**（MSVC 工具链）

```bash
cmake -B build -DCMAKE_PREFIX_PATH="<你的 Qt 安装路径，例如 C:/Qt/5.14.2/msvc2017_64>"
cmake --build build --config Release
```

也可以直接运行仓库内的批处理脚本（Windows）：

| 脚本 | 作用 |
|---|---|
| `configure.bat` | 配置 CMake 工程 |
| `build.bat` | 编译 |
| `deploy.bat` | 收集运行时依赖（windeployqt）到 `deploy/` |

> 首次构建前，请把 `CMakeLists.txt` 中的 `CMAKE_PREFIX_PATH` 改为本机 Qt 路径，
> 或在命令行用 `-DCMAKE_PREFIX_PATH=...` 覆盖。

## 📂 目录结构

```
my-notes/
├── CMakeLists.txt
├── build.bat / configure.bat / deploy.bat   # Windows 构建脚本
├── qss/                 # 主题样式表（style.qss 亮色 / dark.qss 暗色）
├── icons/               # 应用图标与资源脚本
├── resources/           # 运行时资源目录
└── src/
    ├── main.cpp
    ├── MainWindow.*         # 主窗口三栏布局与全部交互
    ├── DatabaseManager.*    # SQLite 封装（单例，自动建库建表）
    ├── Note.h / Category.h  # 数据实体
    ├── NameGenerator.*      # 自动命名模板引擎
    ├── NoteEditor.*         # 富文本编辑器
    ├── NoteDialog.*         # 新建笔记对话框（命名预览）
    ├── SettingsDialog.*     # 设置中心
    ├── TagBar.*             # 标签栏组件
    ├── CodeHighlighter.*    # 代码语法高亮
    ├── AiAssistant.*        # AI 接口封装
    ├── AiDialog.* / AiHistoryDialog.*   # AI 对话与历史
    ├── LearningDashboard.*  # 学习统计面板
    ├── StatsDialog.*        # 统计对话框
    └── MascotDialog.*       # 桌面宠物窗口
```

## 💾 数据文件

- 数据库默认位于**可执行文件同目录**下的 `notebook.db`
- **程序首次启动会自动创建数据库与全部数据表**，无需手动初始化
- 备份 = 复制这一个文件即可

> ⚠️ `notebook.db` 属于**个人数据**，已在 `.gitignore` 中排除，不会被提交。
> 仓库中的 `.gitignore` 同时排除了 `build/`、`deploy/`、`ssl/` 等构建与部署产物。

## 🔧 常用设置

- **命名模板**：工具 → 设置 → 命名，例如 `{category}_{date}_{seq}_{title}`
- **自动保存**：工具 → 设置 → 通用，默认每 3 分钟
- **主题切换**：工具 → 设置 → 通用，亮色/暗色
- **AI 助手**：工具 → 设置 → AI，填写 API 地址、API Key 与模型名称
  （API Key 仅保存在本地数据库中，不会上传）

## 📄 许可

本项目采用 [MIT License](LICENSE)。

## 🙏 说明

本项目为个人学习项目，使用 Qt 与 SQLite 构建，遵循其各自的许可条款。

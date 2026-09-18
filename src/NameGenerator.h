#pragma once

#include <QString>

// ============================================================================
// NameGenerator - 笔记自动命名模板引擎
//
// 模板中可用变量：
//   {date}      日期      → 2026-08-16
//   {time}      时间      → 14-30-05
//   {yy}        两位年    → 26
//   {mm}        两位月    → 08
//   {dd}        两位日    → 16
//   {category}  分类名    → RL / 未分类
//   {title}     标题      → 用户输入的标题
//   {seq}       序号      → 同分类下笔记数 + 1，自动补零(3位)
//   {prefix}    前缀      → 用户自定义固定前缀
//   {suffix}    后缀      → 用户自定义固定后缀
//
// 默认模板: {date}_{title}
// ============================================================================
class NameGenerator
{
public:
    // 生成完整笔记标题（文件名）
    static QString generate(const QString& templateStr,
                            const QString& title,
                            const QString& categoryName,
                            int categoryId,
                            const QString& prefix = QString(),
                            const QString& suffix = QString());

    // 仅预览（不消耗序号）：与 generate 相同但 {seq} 用占位符
    static QString preview(const QString& templateStr,
                           const QString& title,
                           const QString& categoryName,
                           int categoryId,
                           const QString& prefix = QString(),
                           const QString& suffix = QString());

    // 返回所有可用变量说明（用于设置界面的帮助文本）
    static QString helpText();
};

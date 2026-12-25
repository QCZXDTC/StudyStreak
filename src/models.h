#pragma once

// StudyStreak 的核心数据模型。
// 本文件只定义数据，不依赖 GUI、JSON 库或文件系统，便于单元测试和后续复用。

#include <cstdint>
#include <string>

namespace studystreak {

// 单机单用户应用中，自增整数比 UUID 更易读、易调试。
// 编号由 DataManager 分配并持久化 nextHabitId，即使永久删除习惯也不会复用旧编号。
using HabitId = std::int64_t;

struct Habit {
    HabitId id = 0;        // 唯一标识，> 0
    std::string name;      // 习惯名称，例如「背单词」
    std::string icon;      // 可选：UI 图标标识或 emoji；空字符串表示不设置
    std::string color;     // 可选：UI 颜色，例如 "#3B82F6"；空字符串表示不设置
    std::string createdAt; // 创建时间，UTC 的 ISO-8601 时间戳，例如 2026-12-23T14:00:00Z
    bool archived = false; // 软删除标记；true 表示已归档，历史打卡仍保留
};

// 同一习惯同一天最多一条记录，逻辑唯一键是 (habitId, date)。
struct CheckInRecord {
    HabitId habitId = 0; // 关联的 Habit::id
    std::string date;    // 本地日历日期，严格使用 YYYY-MM-DD 格式
    std::string note;    // 可选备注；空字符串表示没有备注
};

// 运行时派生统计结果，不序列化到 JSON 文件。
struct HabitStats {
    int currentStreak = 0;     // 当前连续打卡天数（允许今天尚未打卡）
    int longestStreak = 0;     // 历史最长连续打卡天数
    int totalDays = 0;         // 累计打卡天数（去重后的有效日期数）
    double completionRate = 0.0; // 近 30 天完成率，范围 [0.0, 1.0]，不是百分数
};

} // namespace studystreak

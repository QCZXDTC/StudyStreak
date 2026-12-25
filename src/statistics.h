#pragma once

// 连续打卡与汇总统计的纯函数接口。
//
// 约定（所有函数共用）：
//   * 输入日期必须是严格的 YYYY-MM-DD；非法日期、重复日期会被忽略，不抛异常。
//   * 日期晚于 today 的记录不计入任何统计（防止脏数据或改过系统时间造成干扰）。
//   * today 非法时所有统计返回 0 / 0.0。
//   * “连续”按自然日计算，缺少任意一天即断签；不是按每周计划日计算。

#include "models.h"

#include <string>
#include <vector>

namespace studystreak {

inline constexpr int kCompletionWindowDays = 30;

// 当前连续打卡天数。
//
// 规则：从今天向前数；如果今天没有打卡，则从昨天开始数（“今天还没打”不算断签）。
// 但若今天和昨天都没有记录，则当前连续天数为 0。
// 例：today=2024-03-10，dates={2024-03-08, 2024-03-09} => 2。
int calcCurrentStreak(const std::vector<std::string>& dates, const std::string& today);

// 历史最长连续打卡天数（只统计不晚于 today 的有效记录）。
int calcLongestStreak(const std::vector<std::string>& dates, const std::string& today);

// 累计打卡天数：不晚于 today 的有效日期去重后计数。
int calcTotalDays(const std::vector<std::string>& dates, const std::string& today);

// 近 30 天完成率：窗口为 [today - 29 天, today]（含首尾，共 30 个自然日）。
// 返回 [0.0, 1.0] 的小数，例如 3 个有效打卡日返回 3.0 / 30.0 = 0.1。
double calcCompletionRate(const std::vector<std::string>& dates, const std::string& today);

// 一次性计算全部派生字段；等价于分别调用上述四个函数。
HabitStats calcHabitStats(const std::vector<std::string>& dates, const std::string& today);

} // namespace studystreak

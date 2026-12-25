#pragma once

// 日历日期工具：只处理“日期”本身，不把日期转换成某一时刻的时间戳。
// 这样连续打卡的计算不受时区和夏令时切换影响。

#include <cstdint>
#include <optional>
#include <string>

namespace studystreak::date {

// 将严格的 YYYY-MM-DD 日历日期转换为“自 1970-01-01 起的天数”。
// 非法格式、不存在的日期（如 2024-02-30）或年份不在 1..9999 时返回 nullopt。
std::optional<std::int64_t> toSerialDay(const std::string& isoDate) noexcept;

// 校验日期是否严格符合 YYYY-MM-DD 且是真实存在的公历日期。
bool isValidIsoDate(const std::string& isoDate) noexcept;

// 返回本机当前时区的日期（YYYY-MM-DD）；系统时间不可用时返回空字符串。
std::string todayLocalIso();

} // namespace studystreak::date

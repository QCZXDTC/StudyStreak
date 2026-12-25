#include "statistics.h"

#include "date_utils.h"

#include <algorithm>
#include <cstdint>
#include <set>

namespace studystreak {
namespace {

// 把所有有效、不晚于 today 的日期转换成去重后的整数日序号。
// set 同时完成“忽略重复日期 + 按时间排序”两件事。
std::set<std::int64_t> collectCheckedDays(const std::vector<std::string>& dates,
                                         std::int64_t todaySerial) {
    std::set<std::int64_t> days;
    for (const std::string& date : dates) {
        const std::optional<std::int64_t> serial = date::toSerialDay(date);
        if (serial.has_value() && *serial <= todaySerial) {
            days.insert(*serial);
        }
    }
    return days;
}

} // namespace

int calcCurrentStreak(const std::vector<std::string>& dates, const std::string& today) {
    const std::optional<std::int64_t> todaySerial = date::toSerialDay(today);
    if (!todaySerial.has_value()) {
        return 0;
    }

    const std::set<std::int64_t> days = collectCheckedDays(dates, *todaySerial);

    std::int64_t cursor = *todaySerial;
    if (days.count(cursor) == 0) {
        // 规则：今天还没打卡不算断签，所以从昨天开始往前数。
        // 若昨天也没有记录，下面的循环不会执行，结果为 0。
        --cursor;
    }

    int streak = 0;
    while (days.count(cursor) != 0) {
        ++streak;
        --cursor;
    }
    return streak;
}

int calcLongestStreak(const std::vector<std::string>& dates, const std::string& today) {
    const std::optional<std::int64_t> todaySerial = date::toSerialDay(today);
    if (!todaySerial.has_value()) {
        return 0;
    }

    const std::set<std::int64_t> days = collectCheckedDays(dates, *todaySerial);
    int longest = 0;
    int currentRun = 0;
    std::int64_t previous = 0;
    bool hasPrevious = false;

    for (const std::int64_t day : days) {
        currentRun = (hasPrevious && day == previous + 1) ? currentRun + 1 : 1;
        longest = std::max(longest, currentRun);
        previous = day;
        hasPrevious = true;
    }
    return longest;
}

int calcTotalDays(const std::vector<std::string>& dates, const std::string& today) {
    const std::optional<std::int64_t> todaySerial = date::toSerialDay(today);
    if (!todaySerial.has_value()) {
        return 0;
    }
    return static_cast<int>(collectCheckedDays(dates, *todaySerial).size());
}

double calcCompletionRate(const std::vector<std::string>& dates, const std::string& today) {
    const std::optional<std::int64_t> todaySerial = date::toSerialDay(today);
    if (!todaySerial.has_value()) {
        return 0.0;
    }

    const std::set<std::int64_t> days = collectCheckedDays(dates, *todaySerial);
    const std::int64_t windowStart = *todaySerial - (kCompletionWindowDays - 1);
    int checkedInWindow = 0;
    for (const std::int64_t day : days) {
        if (day >= windowStart) { // collectCheckedDays 已保证 day <= todaySerial
            ++checkedInWindow;
        }
    }
    return static_cast<double>(checkedInWindow) /
           static_cast<double>(kCompletionWindowDays);
}

HabitStats calcHabitStats(const std::vector<std::string>& dates, const std::string& today) {
    HabitStats stats;
    stats.currentStreak = calcCurrentStreak(dates, today);
    stats.longestStreak = calcLongestStreak(dates, today);
    stats.totalDays = calcTotalDays(dates, today);
    stats.completionRate = calcCompletionRate(dates, today);
    return stats;
}

} // namespace studystreak

// 连续打卡与派生统计的单元测试。
// 不依赖第三方测试框架，直接运行本可执行文件即可；返回码 0 表示全部通过。

#include "statistics.h"
#include "date_utils.h"

#include <cmath>
#include <cstdio>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

template <typename T, typename U>
void expectEqual(const T& actual, const U& expected, const std::string& expression,
                 const char* file, int line) {
    ++g_checks;
    if (!(actual == expected)) {
        ++g_failures;
        std::cerr << "  FAIL " << file << ":" << line << "  " << expression
                  << "  (actual=" << actual << ", expected=" << expected << ")\n";
    }
}

void expectNear(double actual, double expected, const std::string& expression,
                const char* file, int line) {
    ++g_checks;
    if (std::fabs(actual - expected) > 1e-12) {
        ++g_failures;
        std::cerr << "  FAIL " << file << ":" << line << "  " << expression
                  << "  (actual=" << actual << ", expected=" << expected << ")\n";
    }
}

void expectTrue(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << "  FAIL " << file << ":" << line << "  " << expression << "\n";
    }
}

#define EXPECT_EQ(actual, expected) \
    expectEqual((actual), (expected), #actual " == " #expected, __FILE__, __LINE__)
#define EXPECT_NEAR(actual, expected) \
    expectNear((actual), (expected), #actual " ~= " #expected, __FILE__, __LINE__)
#define EXPECT_TRUE(condition) expectTrue((condition), #condition, __FILE__, __LINE__)

using studystreak::HabitStats;
using studystreak::calcCompletionRate;
using studystreak::calcCurrentStreak;
using studystreak::calcHabitStats;
using studystreak::calcLongestStreak;
using studystreak::calcTotalDays;

void checkStreak(const char* label, const std::vector<std::string>& dates,
                 const std::string& today, int expected) {
    ++g_checks;
    const int actual = calcCurrentStreak(dates, today);
    if (actual != expected) {
        ++g_failures;
        std::cerr << "  FAIL " << label << ": calcCurrentStreak(today=" << today
                  << ") actual=" << actual << ", expected=" << expected << "\n";
    }
}

void testEmptyListReturnsZero() {
    checkStreak("empty list", {}, "2024-03-10", 0);
    EXPECT_EQ(calcLongestStreak({}, "2024-03-10"), 0);
    EXPECT_EQ(calcTotalDays({}, "2024-03-10"), 0);
    EXPECT_NEAR(calcCompletionRate({}, "2024-03-10"), 0.0);
}

void testOnlyTodayReturnsOne() {
    checkStreak("only today", {"2024-03-10"}, "2024-03-10", 1);
}

void testTodayMissingYesterdayPresentKeepsStreak() {
    // 今天（3 月 10 日）还没打卡，但昨天打了：连续记录应保留。
    checkStreak("only yesterday", {"2024-03-09"}, "2024-03-10", 1);
    checkStreak("two days ending yesterday", {"2024-03-08", "2024-03-09"}, "2024-03-10", 2);
}

void testTodayAndYesterdayMissingReturnsZero() {
    // 今天和昨天都为空，最早的一条是前天，不能算连续。
    checkStreak("gap of two days", {"2024-03-08"}, "2024-03-10", 0);
}

void testSingleMissingDayBreaksStreak() {
    // 3 月 8 日缺口把 6-7 日与 9-10 日分开，只计算到 9-10 日这两天。
    checkStreak("missing March 8", {"2024-03-06", "2024-03-07", "2024-03-09", "2024-03-10"},
                "2024-03-10", 2);
    // 今天未打卡，从昨天开始数：9 日在，8 日不在，结果为 1。
    checkStreak("today missing before a gap",
                {"2024-03-06", "2024-03-07", "2024-03-09"}, "2024-03-10", 1);
}

void testUnsortedAndDuplicateDates() {
    checkStreak("unsorted with duplicates",
                {"2024-03-10", "2024-03-09", "2024-03-08", "2024-03-09", "2024-03-10"},
                "2024-03-10", 3);
    EXPECT_EQ(calcTotalDays({"2024-03-10", "2024-03-10", "2024-03-09"}, "2024-03-10"), 2);
}

void testCrossMonth() {
    checkStreak("Jan 30 -> Feb 1", {"2024-01-30", "2024-01-31", "2024-02-01"},
                "2024-02-01", 3);
    // 2 月 2 日还没打卡：从 2 月 1 日开始数，仍是 3。
    checkStreak("cross month, today missing",
                {"2024-01-30", "2024-01-31", "2024-02-01"}, "2024-02-02", 3);
}

void testCrossYear() {
    checkStreak("Dec 30 -> Jan 2",
                {"2024-12-30", "2024-12-31", "2025-01-01", "2025-01-02"},
                "2025-01-02", 4);
    checkStreak("cross year, today missing",
                {"2024-12-30", "2024-12-31", "2025-01-01", "2025-01-02"},
                "2025-01-03", 4);
}

void testLeapYearIncludesFebruary29() {
    checkStreak("leap year with Feb 29",
                {"2024-02-28", "2024-02-29", "2024-03-01"}, "2024-03-01", 3);
    // 缺少 2 月 29 日就是断签，不能把 2 月 28 日和 3 月 1 日直接拼成连续。
    checkStreak("leap year missing Feb 29", {"2024-02-28", "2024-03-01"}, "2024-03-01", 1);
}

void testNonLeapYearRejectsFebruary29() {
    // 2023-02-29 不存在，应被忽略；有效记录是 2 月 27-28 日与 3 月 1 日，
    // 这三天的日序号连续，因此应为 3，而不是把非法日期也算进去的 4。
    checkStreak("non-leap year invalid Feb 29",
                {"2023-02-27", "2023-02-28", "2023-02-29", "2023-03-01"},
                "2023-03-01", 3);
}

void testCenturyLeapYearRules() {
    // 2000 能被 400 整除，是闰年；1900 能被 100 整除但不能被 400 整除，不是闰年。
    checkStreak("year 2000 has Feb 29",
                {"2000-02-28", "2000-02-29", "2000-03-01"}, "2000-03-01", 3);
    checkStreak("year 1900 has no Feb 29",
                {"1900-02-28", "1900-02-29", "1900-03-01"}, "1900-03-01", 2);
}

void testInvalidEntriesAreIgnored() {
    checkStreak("invalid entries",
                {"bad", "2024-02-30", "2024-03-10", "2024-03-09", "2024-3-9", ""},
                "2024-03-10", 2);
}

void testInvalidTodayReturnsZero() {
    checkStreak("invalid today (nonexistent date)", {"2024-03-09", "2024-03-10"},
                "2024-02-30", 0);
    checkStreak("invalid today (empty)", {"2024-03-09", "2024-03-10"}, "", 0);
    // 严格格式：末尾多一个空格也属于非法日期。
    checkStreak("invalid today (trailing space)", {"2024-03-09", "2024-03-10"},
                "2024-03-10 ", 0);
}

void testFutureDatesAreIgnored() {
    checkStreak("future dates ignored",
                {"2024-03-10", "2024-03-11", "2024-03-12"}, "2024-03-10", 1);
    checkStreak("only future dates", {"2024-03-10", "2024-03-11"}, "2024-03-09", 0);
}

void testDaylightSavingTransitionDates() {
    // 2024-03-10 与 2024-11-03 是美国夏令时切换日，但这里只比较日历日期序号，
    // 不把日期转换成秒，因此两个跨 DST 的连续区间都应为 3 天。
    checkStreak("spring DST transition",
                {"2024-03-09", "2024-03-10", "2024-03-11"}, "2024-03-11", 3);
    checkStreak("autumn DST transition",
                {"2024-11-02", "2024-11-03", "2024-11-04"}, "2024-11-04", 3);
}

void testLongestStreakAndTotalDays() {
    const std::vector<std::string> dates = {
        "2024-01-01", "2024-01-02", "2024-01-03", "2024-01-05", "2024-01-06"};
    const std::string today = "2024-01-10";

    EXPECT_EQ(calcLongestStreak(dates, today), 3);
    EXPECT_EQ(calcTotalDays(dates, today), 5);
    EXPECT_EQ(calcCurrentStreak(dates, today), 0); // 1 月 9 日没有打卡
    EXPECT_NEAR(calcCompletionRate(dates, today), 5.0 / 30.0);

    const HabitStats stats = calcHabitStats(dates, today);
    EXPECT_EQ(stats.longestStreak, 3);
    EXPECT_EQ(stats.totalDays, 5);
    EXPECT_EQ(stats.currentStreak, 0);
    EXPECT_NEAR(stats.completionRate, 5.0 / 30.0);
}

void testCompletionRateThirtyDayWindow() {
    // today=2024-04-30，窗口为 2024-04-01..2024-04-30（含首尾共 30 天）。
    // 3 月 31 日不在窗口内，5 月 1 日在未来，都应被完成率忽略。
    // 有效记录：3/31、4/1、4/2、4/30（重复记录只算一次） => totalDays=4。
    const std::vector<std::string> dates = {
        "2024-03-31", "2024-04-01", "2024-04-01", "2024-04-02",
        "2024-04-30", "2024-04-30", "2024-05-01", "bad"};
    const std::string today = "2024-04-30";

    EXPECT_EQ(calcTotalDays(dates, today), 4);
    EXPECT_EQ(calcCurrentStreak(dates, today), 1); // 4 月 29 日断签，今天打过卡
    EXPECT_EQ(calcLongestStreak(dates, today), 3); // 3/31..4/2
    EXPECT_NEAR(calcCompletionRate(dates, today), 3.0 / 30.0);
    EXPECT_NEAR(calcCompletionRate(dates, today), 0.1);

    const HabitStats stats = calcHabitStats(dates, today);
    EXPECT_EQ(stats.totalDays, 4);
    EXPECT_EQ(stats.currentStreak, 1);
    EXPECT_EQ(stats.longestStreak, 3);
    EXPECT_NEAR(stats.completionRate, 0.1);
}

void testFullThirtyDayCompletionRate() {
    std::vector<std::string> dates;
    for (int day = 1; day <= 30; ++day) {
        char buffer[11] = {};
        std::snprintf(buffer, sizeof(buffer), "2024-04-%02d", day);
        dates.emplace_back(buffer);
    }

    EXPECT_NEAR(calcCompletionRate(dates, "2024-04-30"), 1.0);
    EXPECT_EQ(calcCurrentStreak(dates, "2024-04-30"), 30);
    EXPECT_EQ(calcLongestStreak(dates, "2024-04-30"), 30);
    EXPECT_EQ(calcTotalDays(dates, "2024-04-30"), 30);
}

void testInvalidTodayZerosAllDerivedStats() {
    const HabitStats stats = calcHabitStats({"2024-03-09", "2024-03-10"}, "not-a-date");
    EXPECT_EQ(stats.currentStreak, 0);
    EXPECT_EQ(stats.longestStreak, 0);
    EXPECT_EQ(stats.totalDays, 0);
    EXPECT_NEAR(stats.completionRate, 0.0);
}

void testSerialDayAnchorsAndStrictDateParsing() {
    using studystreak::date::toSerialDay;

    // 用 1970-01-01 为 0 的已知日序号，确认公历转换本身不受时区或本地化设置影响。
    EXPECT_TRUE(toSerialDay("1970-01-01") == std::int64_t{0});
    EXPECT_TRUE(toSerialDay("1970-01-02") == std::int64_t{1});
    EXPECT_TRUE(toSerialDay("2000-01-01") == std::int64_t{10957});
    EXPECT_TRUE(toSerialDay("2024-02-29") == std::int64_t{19782});
    EXPECT_TRUE(toSerialDay("2025-01-01") == std::int64_t{20089});
    EXPECT_TRUE(toSerialDay("9999-12-31") == std::int64_t{2932896});

    EXPECT_TRUE(!toSerialDay("2023-02-29").has_value());
    EXPECT_TRUE(!toSerialDay("1900-02-29").has_value());
    EXPECT_TRUE(!toSerialDay("2024-13-01").has_value());
    EXPECT_TRUE(!toSerialDay("2024-00-01").has_value());
    EXPECT_TRUE(!toSerialDay("2024-01-00").has_value());
    EXPECT_TRUE(!toSerialDay("0000-01-01").has_value());
    EXPECT_TRUE(!toSerialDay("2024-1-01").has_value());
    EXPECT_TRUE(!toSerialDay("2024-01-01T00:00:00").has_value());
    EXPECT_TRUE(!toSerialDay("2024-01-01\n").has_value());
}

} // namespace

int main() {
    struct TestCase {
        const char* name;
        void (*run)();
    };

    const TestCase tests[] = {
        {"emptyListReturnsZero", &testEmptyListReturnsZero},
        {"onlyTodayReturnsOne", &testOnlyTodayReturnsOne},
        {"todayMissingYesterdayPresentKeepsStreak", &testTodayMissingYesterdayPresentKeepsStreak},
        {"todayAndYesterdayMissingReturnsZero", &testTodayAndYesterdayMissingReturnsZero},
        {"singleMissingDayBreaksStreak", &testSingleMissingDayBreaksStreak},
        {"unsortedAndDuplicateDates", &testUnsortedAndDuplicateDates},
        {"crossMonth", &testCrossMonth},
        {"crossYear", &testCrossYear},
        {"leapYearIncludesFebruary29", &testLeapYearIncludesFebruary29},
        {"nonLeapYearRejectsFebruary29", &testNonLeapYearRejectsFebruary29},
        {"centuryLeapYearRules", &testCenturyLeapYearRules},
        {"invalidEntriesAreIgnored", &testInvalidEntriesAreIgnored},
        {"invalidTodayReturnsZero", &testInvalidTodayReturnsZero},
        {"futureDatesAreIgnored", &testFutureDatesAreIgnored},
        {"daylightSavingTransitionDates", &testDaylightSavingTransitionDates},
        {"longestStreakAndTotalDays", &testLongestStreakAndTotalDays},
        {"completionRateThirtyDayWindow", &testCompletionRateThirtyDayWindow},
        {"fullThirtyDayCompletionRate", &testFullThirtyDayCompletionRate},
        {"invalidTodayZerosAllDerivedStats", &testInvalidTodayZerosAllDerivedStats},
        {"serialDayAnchorsAndStrictDateParsing", &testSerialDayAnchorsAndStrictDateParsing},
    };

    int failedCases = 0;
    for (const TestCase& test : tests) {
        const int failuresBefore = g_failures;
        test.run();
        const bool passed = g_failures == failuresBefore;
        if (!passed) {
            ++failedCases;
        }
        std::cout << (passed ? "[PASS] " : "[FAIL] ") << test.name << "\n";
    }

    std::cout << "\n" << (sizeof(tests) / sizeof(tests[0])) - failedCases
              << " / " << (sizeof(tests) / sizeof(tests[0]))
              << " test cases passed, " << g_checks << " checks run.\n";
    if (failedCases != 0) {
        std::cerr << g_failures << " check(s) failed.\n";
        return 1;
    }
    return 0;
}

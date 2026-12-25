// 纯 C++ 输入规则测试：习惯名称（非空、1~20 Unicode 字符、去首尾空白后不重名）
// 与打卡日期（合法日历日期、不能晚于今天）。不依赖 Qt。

#include "validator.h"

#include <iostream>
#include <string>
#include <vector>

namespace {

int g_checks = 0;
int g_failures = 0;

using studystreak::validation::TextValidationResult;
using studystreak::validation::DateValidationResult;
using studystreak::validation::characterCount;
using studystreak::validation::trimWhitespace;
using studystreak::validation::validateCheckInDate;
using studystreak::validation::validateHabitName;

void expectTrue(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << "  FAIL " << file << ":" << line << "  " << expression << "\n";
    }
}

#define EXPECT_TRUE(condition) expectTrue((condition), #condition, __FILE__, __LINE__)

void testTrimAndCharacterCount() {
    EXPECT_TRUE(trimWhitespace("  abc\t\n") == "abc");
    EXPECT_TRUE(trimWhitespace("　　全角空格　") == "全角空格");
    EXPECT_TRUE(trimWhitespace(" \t\n ") == "");

    EXPECT_TRUE(characterCount("abc") == 3);
    EXPECT_TRUE(characterCount("背单词") == 3);
    EXPECT_TRUE(characterCount("📚") == 1);       // 4 个 UTF-8 字节，1 个码点
    EXPECT_TRUE(characterCount("a📚学") == 3);
    EXPECT_TRUE(characterCount(std::string("a") + "\xFF") == -1);
}

void testEmptyAndWhitespaceOnlyNamesAreRejected() {
    const TextValidationResult empty = validateHabitName("", {});
    EXPECT_TRUE(!empty.ok);
    EXPECT_TRUE(!empty.error.empty());

    const TextValidationResult whitespace = validateHabitName(" \t　\n", {});
    EXPECT_TRUE(!whitespace.ok);
    EXPECT_TRUE(whitespace.error.find("不能为空") != std::string::npos);
}

void testNameIsTrimmedAndSuccessful() {
    const TextValidationResult result = validateHabitName("  背单词　", {});
    EXPECT_TRUE(result.ok);
    EXPECT_TRUE(result.normalized == "背单词");
    EXPECT_TRUE(result.error.empty());
}

void testLengthBoundaryUsesUnicodeCharacters() {
    std::string twentyChinese;
    for (int i = 0; i < 20; ++i) {
        twentyChinese += "学";
    }
    EXPECT_TRUE(validateHabitName(twentyChinese, {}).ok);

    std::string twentyOneChinese = twentyChinese + "学";
    const TextValidationResult tooLongChinese = validateHabitName(twentyOneChinese, {});
    EXPECT_TRUE(!tooLongChinese.ok);
    EXPECT_TRUE(tooLongChinese.error.find("20") != std::string::npos);

    std::string twentyEmoji;
    for (int i = 0; i < 20; ++i) {
        twentyEmoji += "📚";
    }
    EXPECT_TRUE(validateHabitName(twentyEmoji, {}).ok);
    const TextValidationResult tooLongEmoji = validateHabitName(twentyEmoji + "📚", {});
    EXPECT_TRUE(!tooLongEmoji.ok);
    EXPECT_TRUE(tooLongEmoji.error.find("20") != std::string::npos);

    EXPECT_TRUE(validateHabitName("12345678901234567890", {}).ok);       // 20 个 ASCII
    EXPECT_TRUE(!validateHabitName("123456789012345678901", {}).ok);      // 21 个 ASCII
}

void testDuplicateNamesIgnoreSurroundingWhitespace() {
    const std::vector<std::string> existing = {"背单词", " 刷算法题 "};

    const TextValidationResult leadingTrailing = validateHabitName("  背单词\t", existing);
    EXPECT_TRUE(!leadingTrailing.ok);
    EXPECT_TRUE(leadingTrailing.error.find("同名") != std::string::npos);

    // 已有名称自身带首尾空格时同样按 trim 后比较。
    EXPECT_TRUE(!validateHabitName("刷算法题　", existing).ok);

    // 只去掉首尾空白；中间空格不是同一个名称。
    EXPECT_TRUE(validateHabitName("背 单词", existing).ok);
    // 规则未要求忽略大小写，因此大小写不同视为不同名称。
    EXPECT_TRUE(validateHabitName("read", {"Read"}).ok);
    EXPECT_TRUE(validateHabitName("Read", {" read "}).ok);
}

void testInvalidUtf8NameIsRejected() {
    std::string invalid = "bad";
    invalid.push_back(static_cast<char>(0xFF));
    const TextValidationResult result = validateHabitName(invalid, {});
    EXPECT_TRUE(!result.ok);
    EXPECT_TRUE(result.error.find("无效") != std::string::npos);
}

void testCheckInDateRules() {
    const std::string today = "2026-12-23";

    EXPECT_TRUE(validateCheckInDate("2026-12-23", today).ok); // 今天
    EXPECT_TRUE(validateCheckInDate("2026-12-22", today).ok); // 过去
    EXPECT_TRUE(validateCheckInDate("2024-02-29", today).ok); // 闰日

    const DateValidationResult future = validateCheckInDate("2026-12-24", today);
    EXPECT_TRUE(!future.ok);
    EXPECT_TRUE(future.error.find("未来") != std::string::npos);

    EXPECT_TRUE(!validateCheckInDate("2023-02-29", today).ok);
    EXPECT_TRUE(!validateCheckInDate("2026-02-30", today).ok);
    EXPECT_TRUE(!validateCheckInDate("2026-1-1", today).ok);
    EXPECT_TRUE(!validateCheckInDate("", today).ok);
    EXPECT_TRUE(!validateCheckInDate("2026-12-23", "").ok); // today 无效时也不能通过
}

} // namespace

int main() {
    struct TestCase {
        const char* name;
        void (*run)();
    };

    const TestCase tests[] = {
        {"trimAndCharacterCount", &testTrimAndCharacterCount},
        {"emptyAndWhitespaceOnlyNamesAreRejected", &testEmptyAndWhitespaceOnlyNamesAreRejected},
        {"nameIsTrimmedAndSuccessful", &testNameIsTrimmedAndSuccessful},
        {"lengthBoundaryUsesUnicodeCharacters", &testLengthBoundaryUsesUnicodeCharacters},
        {"duplicateNamesIgnoreSurroundingWhitespace", &testDuplicateNamesIgnoreSurroundingWhitespace},
        {"invalidUtf8NameIsRejected", &testInvalidUtf8NameIsRejected},
        {"checkInDateRules", &testCheckInDateRules},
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
    return failedCases == 0 ? 0 : 1;
}

#pragma once

// 所有“用户输入规则”的唯一来源：
//   * 习惯名称：去首尾空白后非空、1~20 个 Unicode 字符、不能与已有名称重复
//   * 打卡日期：合法 YYYY-MM-DD 日历日期、不能晚于今天
//
// 本模块只依赖 C++17 标准库与 date_utils，不依赖 Qt。
// DataManager（最终守门）和 UI 对话框（即时提示）调用同一套函数，规则不会漂移。

#include <string>
#include <vector>

namespace studystreak::validation {

// 业务规则常量：新增/编辑名称的长度上限。错误文案、校验逻辑与测试都引用它，
// 避免业务规则散落成多个 20。
inline constexpr int kMaxHabitNameLength = 20;

struct TextValidationResult {
    bool ok = false;
    std::string normalized; // 通过校验后的文本（已去除首尾空白）
    std::string error;      // ok=false 时可直接展示给用户的中文原因
};

struct DateValidationResult {
    bool ok = false;
    std::string error;
};

// 去除首尾空白（空格、制表符、换行、全角空格等 Unicode 空白）。
// 非法 UTF-8 时退化为只裁剪首尾 ASCII 空白，便于给出“无效字符”错误。
std::string trimWhitespace(const std::string& text);

// 严格 UTF-8 解码后的 Unicode 码点数量；非法 UTF-8 返回 -1。
// 中文、emoji 各算 1 个字符，而不是按 std::string 字节数或 QString UTF-16 单元计数。
int characterCount(const std::string& text);

// 校验习惯名称。existingNames 应包含同一用户的所有其他习惯（含已归档的习惯）；
// 编辑某个习惯时，调用方需要先把该习惯自己的旧名称从 existingNames 中排除。
// 重名比较在去除双方首尾空白后进行；区分大小写（如 "Read" 与 "read" 可同时存在）。
TextValidationResult validateHabitName(const std::string& rawName,
                                       const std::vector<std::string>& existingNames);

// 校验补打卡/打卡日期；today 必须是本机今天的 YYYY-MM-DD。
DateValidationResult validateCheckInDate(const std::string& date, const std::string& today);

} // namespace studystreak::validation

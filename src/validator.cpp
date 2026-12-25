#include "validator.h"

#include "date_utils.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace studystreak::validation {
namespace {

struct DecodedCodePoint {
    std::uint32_t value = 0;
    std::size_t begin = 0;
    std::size_t end = 0;
};

// 严格 UTF-8 解码：拒绝过长编码、代理区码点、> U+10FFFF 和截断序列。
bool decodeUtf8(const std::string& text, std::vector<DecodedCodePoint>& output) {
    output.clear();
    std::size_t index = 0;
    while (index < text.size()) {
        const unsigned char first = static_cast<unsigned char>(text[index]);
        std::uint32_t codePoint = 0;
        std::size_t length = 0;
        if (first < 0x80) {
            codePoint = first;
            length = 1;
        } else if ((first & 0xE0) == 0xC0) {
            codePoint = first & 0x1F;
            length = 2;
        } else if ((first & 0xF0) == 0xE0) {
            codePoint = first & 0x0F;
            length = 3;
        } else if ((first & 0xF8) == 0xF0) {
            codePoint = first & 0x07;
            length = 4;
        } else {
            return false;
        }

        if (index + length > text.size()) {
            return false;
        }
        for (std::size_t offset = 1; offset < length; ++offset) {
            const unsigned char continuation =
                static_cast<unsigned char>(text[index + offset]);
            if ((continuation & 0xC0) != 0x80) {
                return false;
            }
            codePoint = (codePoint << 6) | (continuation & 0x3F);
        }

        const bool overlong = (length == 2 && codePoint < 0x80) ||
                              (length == 3 && codePoint < 0x800) ||
                              (length == 4 && codePoint < 0x10000);
        const bool surrogate = codePoint >= 0xD800 && codePoint <= 0xDFFF;
        if (overlong || surrogate || codePoint > 0x10FFFF) {
            return false;
        }

        DecodedCodePoint decoded;
        decoded.value = codePoint;
        decoded.begin = index;
        decoded.end = index + length;
        output.push_back(decoded);
        index += length;
    }
    return true;
}

bool isUnicodeWhitespace(std::uint32_t codePoint) noexcept {
    if (codePoint == 0x09 || codePoint == 0x0A || codePoint == 0x0B ||
        codePoint == 0x0C || codePoint == 0x0D || codePoint == 0x20 ||
        codePoint == 0x85 || codePoint == 0xA0 || codePoint == 0x1680 ||
        codePoint == 0x2028 || codePoint == 0x2029 || codePoint == 0x202F ||
        codePoint == 0x205F || codePoint == 0x3000) {
        return true;
    }
    return codePoint >= 0x2000 && codePoint <= 0x200A;
}

std::string trimAsciiWhitespace(const std::string& text) {
    const auto isSpace = [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' ||
               ch == '\v';
    };
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && isSpace(static_cast<unsigned char>(text[begin]))) {
        ++begin;
    }
    while (end > begin && isSpace(static_cast<unsigned char>(text[end - 1]))) {
        --end;
    }
    return text.substr(begin, end - begin);
}

} // namespace

std::string trimWhitespace(const std::string& text) {
    std::vector<DecodedCodePoint> codePoints;
    if (!decodeUtf8(text, codePoints)) {
        return trimAsciiWhitespace(text);
    }

    std::size_t begin = 0;
    std::size_t end = codePoints.size();
    while (begin < end && isUnicodeWhitespace(codePoints[begin].value)) {
        ++begin;
    }
    while (end > begin && isUnicodeWhitespace(codePoints[end - 1].value)) {
        --end;
    }
    if (begin == end) {
        return {};
    }
    return text.substr(codePoints[begin].begin,
                       codePoints[end - 1].end - codePoints[begin].begin);
}

int characterCount(const std::string& text) {
    std::vector<DecodedCodePoint> codePoints;
    if (!decodeUtf8(text, codePoints)) {
        return -1;
    }
    return static_cast<int>(codePoints.size());
}

TextValidationResult validateHabitName(const std::string& rawName,
                                       const std::vector<std::string>& existingNames) {
    TextValidationResult result;

    std::vector<DecodedCodePoint> rawCodePoints;
    if (!decodeUtf8(rawName, rawCodePoints)) {
        result.error = "习惯名称包含无效字符，请重新输入";
        return result;
    }

    result.normalized = trimWhitespace(rawName);
    if (result.normalized.empty()) {
        result.error = "习惯名称不能为空";
        return result;
    }

    const int characterTotal = characterCount(result.normalized);
    if (characterTotal > kMaxHabitNameLength) {
        result.error = "习惯名称不能超过 " + std::to_string(kMaxHabitNameLength) +
                       " 个字符";
        return result;
    }

    for (const std::string& existingName : existingNames) {
        if (trimWhitespace(existingName) == result.normalized) {
            result.error = "已存在同名习惯，请换一个名称";
            return result;
        }
    }

    result.ok = true;
    return result;
}

DateValidationResult validateCheckInDate(const std::string& date, const std::string& today) {
    DateValidationResult result;
    if (!date::isValidIsoDate(date)) {
        result.error = "打卡日期必须是有效的 YYYY-MM-DD 日历日期";
        return result;
    }
    if (!date::isValidIsoDate(today)) {
        result.error = "无法获取本机当前日期，暂时不能打卡";
        return result;
    }
    if (date > today) {
        result.error = "不能给未来日期打卡（今天是 " + today + "）";
        return result;
    }
    result.ok = true;
    return result;
}

} // namespace studystreak::validation

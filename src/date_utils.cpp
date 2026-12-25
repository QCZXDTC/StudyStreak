#include "date_utils.h"

#include <ctime>

namespace studystreak::date {
namespace {

bool isLeapYear(int year) noexcept {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

unsigned daysInMonth(int year, unsigned month) noexcept {
    static constexpr unsigned kDays[] = {31, 28, 31, 30, 31, 30,
                                         31, 31, 30, 31, 30, 31};
    if (month == 2 && isLeapYear(year)) {
        return 29;
    }
    return kDays[month - 1];
}

// 公历日期 -> 自 1970-01-01 起的天数（proleptic Gregorian）。
// 算法来自 Howard Hinnant 的 days_from_civil，属于纯整数运算：
// 不构造 std::tm、不调用 mktime，因此不受时区、夏令时和 2038 年问题影响。
std::int64_t daysFromCivil(int year, unsigned month, unsigned day) noexcept {
    // 把 3 月当作一年的开始，使闰日落在“年末”，简化闰年处理。
    const unsigned shiftedMonth = (month + 9) % 12; // 3 月 -> 0, ..., 2 月 -> 11
    const int adjustedYear = year - (month <= 2 ? 1 : 0);
    const int era = (adjustedYear >= 0 ? adjustedYear : adjustedYear - 399) / 400;
    const unsigned yearOfEra = static_cast<unsigned>(adjustedYear - era * 400);
    const unsigned dayOfYear = (153 * shiftedMonth + 2) / 5 + day - 1;
    const unsigned dayOfEra =
        yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return static_cast<std::int64_t>(era) * 146097 +
           static_cast<std::int64_t>(dayOfEra) - 719468;
}

} // namespace

std::optional<std::int64_t> toSerialDay(const std::string& isoDate) noexcept {
    if (isoDate.size() != 10 || isoDate[4] != '-' || isoDate[7] != '-') {
        return std::nullopt;
    }

    for (std::size_t i = 0; i < isoDate.size(); ++i) {
        if (i == 4 || i == 7) {
            continue;
        }
        if (isoDate[i] < '0' || isoDate[i] > '9') {
            return std::nullopt;
        }
    }

    const int year = (isoDate[0] - '0') * 1000 + (isoDate[1] - '0') * 100 +
                     (isoDate[2] - '0') * 10 + (isoDate[3] - '0');
    const unsigned month = static_cast<unsigned>((isoDate[5] - '0') * 10 + (isoDate[6] - '0'));
    const unsigned day = static_cast<unsigned>((isoDate[8] - '0') * 10 + (isoDate[9] - '0'));

    if (year < 1 || month < 1 || month > 12 || day < 1 ||
        day > daysInMonth(year, month)) {
        return std::nullopt;
    }

    return daysFromCivil(year, month, day);
}

bool isValidIsoDate(const std::string& isoDate) noexcept {
    return toSerialDay(isoDate).has_value();
}

std::string todayLocalIso() {
    const std::time_t now = std::time(nullptr);
    std::tm localTime{};

#if defined(_WIN32)
    if (localtime_s(&localTime, &now) != 0) {
        return {};
    }
#else
    if (localtime_r(&now, &localTime) == nullptr) {
        return {};
    }
#endif

    char buffer[11] = {};
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%d", &localTime) != 10) {
        return {};
    }
    return std::string(buffer);
}

} // namespace studystreak::date

#include "data_manager.h"

#include "date_utils.h"
#include "statistics.h"
#include "validator.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <limits>
#include <set>
#include <sstream>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace studystreak {
namespace {

using nlohmann::json;

// JSON 文件格式版本。修改不兼容的字段结构时递增，并提供迁移逻辑。
constexpr std::int64_t kSchemaVersion = 1;

// 数据目录/文件名只在 defaultDataFilePath() 这一处路径管理函数中使用；
// 提取常量避免 Known Folder、环境变量、临时目录等分支各写一份字面量。
constexpr const char* kAppDataFolderName = "StudyStreak";
constexpr const char* kDataFileName = "data.json";

// 仅裁剪 ASCII 空白，避免受 std::isspace 的当前 locale 影响。
std::string trimCopy(const std::string& text) {
    const auto isSpace = [](unsigned char ch) {
        return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '\f' || ch == '\v';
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

// 只转换 ASCII A-Z；UTF-8 中文字节保持不变，因此中文子串搜索不受影响。
std::string asciiLowerCopy(std::string text) {
    for (char& ch : text) {
        if (ch >= 'A' && ch <= 'Z') {
            ch = static_cast<char>(ch - 'A' + 'a');
        }
    }
    return text;
}

std::string pathToUtf8(const std::filesystem::path& path) {
#if defined(__cpp_char8_t)
    const std::u8string value = path.u8string();
    return std::string(value.begin(), value.end());
#else
    return path.u8string();
#endif
}

std::string filesystemErrorText(const std::error_code& error) {
    return "系统错误码 " + std::to_string(error.value());
}

std::string utcNowIso() {
    const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utcTime{};

#if defined(_WIN32)
    if (gmtime_s(&utcTime, &now) != 0) {
        return "1970-01-01T00:00:00Z";
    }
#else
    if (gmtime_r(&now, &utcTime) == nullptr) {
        return "1970-01-01T00:00:00Z";
    }
#endif

    char buffer[24] = {};
    if (std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &utcTime) == 0) {
        return "1970-01-01T00:00:00Z";
    }
    return std::string(buffer);
}

std::string fileTimestampNow() {
    const std::time_t now = std::time(nullptr);
    std::tm localTime{};

#if defined(_WIN32)
    if (localtime_s(&localTime, &now) != 0) {
        return std::to_string(static_cast<long long>(now));
    }
#else
    if (localtime_r(&now, &localTime) == nullptr) {
        return std::to_string(static_cast<long long>(now));
    }
#endif

    char buffer[32] = {};
    if (std::strftime(buffer, sizeof(buffer), "%Y%m%d-%H%M%S", &localTime) == 0) {
        return std::to_string(static_cast<long long>(now));
    }
    return std::string(buffer);
}

bool jsonToInt64(const json& value, std::int64_t& result) {
    if (value.is_number_unsigned()) {
        const std::uint64_t number = value.get<std::uint64_t>();
        if (number > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) {
            return false;
        }
        result = static_cast<std::int64_t>(number);
        return true;
    }
    if (value.is_number_integer()) {
        result = value.get<std::int64_t>();
        return true;
    }
    return false;
}

bool readRequiredString(const json& object, const char* key, std::string& result) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || !iterator->is_string()) {
        return false;
    }
    result = iterator->get<std::string>();
    return true;
}

// icon、color、note 等可选字符串：字段缺失或为 null 时视为空字符串。
bool readOptionalString(const json& object, const char* key, std::string& result) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || iterator->is_null()) {
        result.clear();
        return true;
    }
    if (!iterator->is_string()) {
        return false;
    }
    result = iterator->get<std::string>();
    return true;
}

bool readOptionalBool(const json& object, const char* key, bool& result) {
    const auto iterator = object.find(key);
    if (iterator == object.end() || iterator->is_null()) {
        result = false;
        return true;
    }
    if (!iterator->is_boolean()) {
        return false;
    }
    result = iterator->get<bool>();
    return true;
}

bool readTextFile(const std::filesystem::path& filePath, std::string& content, std::string& error) {
    std::ifstream input(filePath, std::ios::binary);
    if (!input.is_open()) {
        error = "无法打开数据文件：" + pathToUtf8(filePath);
        return false;
    }

    std::ostringstream buffer;
    buffer << input.rdbuf();
    if (input.bad()) {
        error = "读取数据文件失败：" + pathToUtf8(filePath);
        return false;
    }
    content = buffer.str();
    return true; // input 离开作用域时自动关闭
}

// 在数据文件旁选择一个尚不存在的备份文件名。
bool chooseBackupPath(const std::filesystem::path& dataFilePath,
                      std::filesystem::path& backupPath,
                      std::string& error) {
    const std::string timestamp = fileTimestampNow();
    for (int attempt = 0; attempt < 1000; ++attempt) {
        std::filesystem::path candidate = dataFilePath;
        candidate += ".corrupt-" + timestamp;
        if (attempt > 0) {
            candidate += "-" + std::to_string(attempt);
        }

        std::error_code ec;
        const bool exists = std::filesystem::exists(candidate, ec);
        if (ec) {
            error = "无法检查备份文件名是否可用：" + filesystemErrorText(ec);
            return false;
        }
        if (!exists) {
            backupPath = std::move(candidate);
            return true;
        }
    }
    error = "无法生成不重复的备份文件名";
    return false;
}

#if defined(_WIN32)
std::string win32ErrorText(unsigned long errorCode) {
    return "Windows 错误码 " + std::to_string(errorCode);
}
#endif

// 原子替换：调用前 tempPath 已完全写入并关闭，且与 targetPath 位于同一目录（同一卷）。
// Windows 使用 MoveFileExW 的“替换已有文件”语义；POSIX 的 rename 本身保证原子替换。
bool replaceFileAtomically(const std::filesystem::path& tempPath,
                           const std::filesystem::path& targetPath,
                           std::string& error) {
#if defined(_WIN32)
    if (MoveFileExW(tempPath.c_str(), targetPath.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0) {
        return true;
    }
    error = "无法原子替换数据文件：" + win32ErrorText(static_cast<unsigned long>(GetLastError()));
    return false;
#else
    std::error_code ec;
    std::filesystem::rename(tempPath, targetPath, ec);
    if (ec) {
        error = "无法原子替换数据文件：" + filesystemErrorText(ec);
        return false;
    }
    return true;
#endif
}

} // namespace

DataManager::DataManager(std::filesystem::path dataFilePath)
    : filePath_(dataFilePath.empty() ? defaultDataFilePath() : std::move(dataFilePath)) {}

std::filesystem::path DataManager::defaultDataFilePath() {
#if defined(_WIN32)
    // 首选 Known Folder API，不依赖环境变量是否被修改；
    // FOLDERID_RoamingAppData 对应 %APPDATA%（C:\Users\<用户>\AppData\Roaming）。
    PWSTR folder = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &folder);
    if (SUCCEEDED(hr) && folder != nullptr) {
        std::filesystem::path base(folder);
        CoTaskMemFree(folder);
        if (!base.empty()) {
            return base / kAppDataFolderName / kDataFileName;
        }
    } else if (folder != nullptr) {
        CoTaskMemFree(folder);
    }

    // 极少数受限环境下 Known Folder 获取失败，退回 APPDATA 环境变量。
    if (const char* appData = std::getenv("APPDATA"); appData != nullptr && *appData != '\0') {
        return std::filesystem::path(appData) / kAppDataFolderName / kDataFileName;
    }
#else
    if (const char* xdgDataHome = std::getenv("XDG_DATA_HOME");
        xdgDataHome != nullptr && *xdgDataHome != '\0') {
        return std::filesystem::path(xdgDataHome) / kAppDataFolderName / kDataFileName;
    }
    if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        return std::filesystem::path(home) / ".local" / "share" / kAppDataFolderName /
               kDataFileName;
    }
#endif

    std::error_code ec;
    const std::filesystem::path tempDirectory = std::filesystem::temp_directory_path(ec);
    if (!ec) {
        return tempDirectory / kAppDataFolderName / kDataFileName;
    }
    return std::filesystem::path("StudyStreak-data") / kDataFileName;
}

DataManager::State DataManager::makeSampleState() {
    State sample;
    const std::string now = utcNowIso();

    const auto append = [&sample, &now](const char* name, const char* icon, const char* color) {
        Habit habit;
        habit.id = sample.nextHabitId++;
        habit.name = name;
        habit.icon = icon;
        habit.color = color;
        habit.createdAt = now;
        habit.archived = false;
        sample.habits.push_back(std::move(habit));
    };

    append("背单词", "📚", "#3B82F6");
    append("刷算法题", "💻", "#8B5CF6");
    append("每日阅读", "📖", "#10B981");
    return sample;
}

bool DataManager::parseState(const std::string& text, State& result, std::string& error,
                             bool& unsupportedVersion) {
    unsupportedVersion = false;
    error.clear();

    const json root = json::parse(text, nullptr, false);
    if (root.is_discarded()) {
        error = "JSON 语法错误，数据文件可能已损坏";
        return false;
    }
    if (!root.is_object()) {
        error = "JSON 根节点必须是对象";
        return false;
    }

    const auto versionIterator = root.find("schemaVersion");
    std::int64_t version = 0;
    if (versionIterator == root.end() || !jsonToInt64(*versionIterator, version)) {
        error = "缺少有效的 schemaVersion 字段";
        return false;
    }
    if (version != kSchemaVersion) {
        // 版本不兼容不等于文件损坏：绝不能备份后覆盖用户的新版本数据。
        unsupportedVersion = true;
        error = "数据文件版本为 " + std::to_string(version) + "，当前程序只支持版本 " +
                std::to_string(kSchemaVersion);
        return false;
    }

    const auto habitsIterator = root.find("habits");
    const auto checkInsIterator = root.find("checkIns");
    const auto nextIdIterator = root.find("nextHabitId");
    if (habitsIterator == root.end() || !habitsIterator->is_array()) {
        error = "缺少 habits 数组";
        return false;
    }
    if (checkInsIterator == root.end() || !checkInsIterator->is_array()) {
        error = "缺少 checkIns 数组";
        return false;
    }
    if (nextIdIterator == root.end() || !nextIdIterator->is_number_integer()) {
        error = "缺少有效的 nextHabitId 字段";
        return false;
    }

    State parsed;
    std::set<HabitId> habitIds;
    HabitId largestHabitId = 0;

    for (std::size_t index = 0; index < habitsIterator->size(); ++index) {
        const json& item = (*habitsIterator)[index];
        const std::string where = "habits[" + std::to_string(index) + "]";
        if (!item.is_object()) {
            error = where + " 必须是对象";
            return false;
        }

        Habit habit;
        const auto idIterator = item.find("id");
        if (idIterator == item.end() || !jsonToInt64(*idIterator, habit.id) || habit.id <= 0) {
            error = where + ".id 必须是大于 0 的整数";
            return false;
        }
        if (!habitIds.insert(habit.id).second) {
            error = where + ".id 重复：" + std::to_string(habit.id);
            return false;
        }
        if (!readRequiredString(item, "name", habit.name) || trimCopy(habit.name).empty()) {
            error = where + ".name 必须是非空字符串";
            return false;
        }
        habit.name = trimCopy(habit.name);

        if (!readOptionalString(item, "icon", habit.icon)) {
            error = where + ".icon 必须是字符串或 null";
            return false;
        }
        if (!readOptionalString(item, "color", habit.color)) {
            error = where + ".color 必须是字符串或 null";
            return false;
        }
        habit.icon = trimCopy(habit.icon);
        habit.color = trimCopy(habit.color);

        const auto createdIterator = item.find("createdAt");
        if (createdIterator == item.end() || !createdIterator->is_string() ||
            trimCopy(createdIterator->get<std::string>()).empty()) {
            error = where + ".createdAt 必须是非空字符串";
            return false;
        }
        habit.createdAt = trimCopy(createdIterator->get<std::string>());

        if (!readOptionalBool(item, "archived", habit.archived)) {
            error = where + ".archived 必须是布尔值";
            return false;
        }

        largestHabitId = std::max(largestHabitId, habit.id);
        parsed.habits.push_back(std::move(habit));
    }

    std::set<std::pair<HabitId, std::string>> checkInKeys;
    for (std::size_t index = 0; index < checkInsIterator->size(); ++index) {
        const json& item = (*checkInsIterator)[index];
        const std::string where = "checkIns[" + std::to_string(index) + "]";
        if (!item.is_object()) {
            error = where + " 必须是对象";
            return false;
        }

        CheckInRecord record;
        const auto habitIdIterator = item.find("habitId");
        if (habitIdIterator == item.end() || !jsonToInt64(*habitIdIterator, record.habitId) ||
            record.habitId <= 0) {
            error = where + ".habitId 必须是大于 0 的整数";
            return false;
        }
        if (habitIds.count(record.habitId) == 0) {
            error = where + ".habitId 引用了不存在的习惯";
            return false;
        }
        if (!readRequiredString(item, "date", record.date) ||
            !date::isValidIsoDate(record.date)) {
            error = where + ".date 必须是有效的 YYYY-MM-DD 日期";
            return false;
        }
        if (!readOptionalString(item, "note", record.note)) {
            error = where + ".note 必须是字符串或 null";
            return false;
        }
        if (!checkInKeys.emplace(record.habitId, record.date).second) {
            error = where + " 存在重复打卡记录（同一习惯同一天）";
            return false;
        }
        parsed.checkIns.push_back(std::move(record));
    }

    if (!jsonToInt64(*nextIdIterator, parsed.nextHabitId) || parsed.nextHabitId < 1) {
        error = "nextHabitId 必须是大于等于 1 的整数";
        return false;
    }
    if (parsed.nextHabitId <= largestHabitId) {
        error = "nextHabitId 必须大于现有习惯的最大 id";
        return false;
    }

    std::sort(parsed.habits.begin(), parsed.habits.end(),
              [](const Habit& left, const Habit& right) { return left.id < right.id; });
    std::sort(parsed.checkIns.begin(), parsed.checkIns.end(),
              [](const CheckInRecord& left, const CheckInRecord& right) {
                  if (left.habitId != right.habitId) {
                      return left.habitId < right.habitId;
                  }
                  return left.date < right.date;
              });

    result = std::move(parsed);
    return true;
}

std::string DataManager::serializeState(const State& state) {
    json root;
    root["schemaVersion"] = kSchemaVersion;
    root["nextHabitId"] = state.nextHabitId;
    root["habits"] = json::array();
    root["checkIns"] = json::array();

    for (const Habit& habit : state.habits) {
        json item;
        item["id"] = habit.id;
        item["name"] = habit.name;
        item["icon"] = habit.icon;
        item["color"] = habit.color;
        item["createdAt"] = habit.createdAt;
        item["archived"] = habit.archived;
        root["habits"].push_back(std::move(item));
    }

    for (const CheckInRecord& record : state.checkIns) {
        json item;
        item["habitId"] = record.habitId;
        item["date"] = record.date;
        item["note"] = record.note;
        root["checkIns"].push_back(std::move(item));
    }

    // 2 空格缩进、UTF-8 原样输出中文。
    // 使用默认的严格 UTF-8 检查：若调用方传入非法字节，dump 会抛异常，
    // 由 persist() 捕获并使整次修改失败回滚，而不是悄悄替换字符造成内存与磁盘不一致。
    return root.dump(2) + "\n";
}

bool DataManager::persist(const State& state, std::string& error) const {
    error.clear();

    std::string content;
    try {
        content = serializeState(state);
    } catch (const std::exception& exception) {
        error = std::string("生成 JSON 内容失败：") + exception.what();
        return false;
    }

    const std::filesystem::path parent = filePath_.parent_path();
    if (!parent.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "无法创建数据目录 " + pathToUtf8(parent) + "：" + filesystemErrorText(ec);
            return false;
        }
    }

    std::filesystem::path tempPath = filePath_;
    tempPath += ".tmp";

    // 块作用域确保 ofstream 在原子替换前已析构，Windows 上不会因文件仍被打开而替换失败。
    {
        std::ofstream output(tempPath, std::ios::binary | std::ios::trunc);
        if (!output.is_open()) {
            error = "无法创建临时数据文件：" + pathToUtf8(tempPath) +
                    "（请检查目录写入权限，或是否有同名目录占用）";
            return false;
        }

        output.write(content.data(), static_cast<std::streamsize>(content.size()));
        output.flush();
        const bool writeSucceeded = output.good();
        output.close();

        if (!writeSucceeded || output.fail()) {
            std::error_code ignored;
            std::filesystem::remove(tempPath, ignored);
            error = "写入临时数据文件失败（可能是磁盘已满或没有写入权限）：" + pathToUtf8(tempPath);
            return false;
        }
    }

    std::string replaceError;
    if (!replaceFileAtomically(tempPath, filePath_, replaceError)) {
        // 替换失败时原文件保持不变；只清理本次写入生成的临时文件。
        std::error_code ignored;
        std::filesystem::remove(tempPath, ignored);
        error = replaceError;
        return false;
    }
    return true;
}

bool DataManager::commit(State next) {
    std::string error;
    if (!persist(next, error)) {
        lastError_ = error.empty() ? "保存数据失败" : error;
        return false;
    }
    // 只有磁盘写入成功后才替换内存状态；失败时内存与磁盘都保持修改前的内容。
    state_ = std::move(next);
    lastError_.clear();
    return true;
}

LoadResult DataManager::load() {
    // 每次 load 都从“未就绪”开始；失败时拒绝写操作，避免覆盖损坏或高版本文件。
    ready_ = false;
    state_ = State{};
    lastError_.clear();

    const auto fail = [this](const std::string& message) {
        LoadResult result;
        result.status = LoadStatus::Failed;
        result.message = message;
        lastError_ = message;
        return result;
    };

    std::error_code ec;
    const bool exists = std::filesystem::exists(filePath_, ec);
    if (ec) {
        return fail("无法检查数据文件 " + pathToUtf8(filePath_) + "：" + filesystemErrorText(ec));
    }

    if (!exists) {
        State fresh = makeSampleState();
        std::string saveError;
        if (!persist(fresh, saveError)) {
            return fail("首次启动无法创建示例数据文件：" + saveError);
        }
        state_ = std::move(fresh);
        ready_ = true;

        LoadResult result;
        result.status = LoadStatus::CreatedSampleData;
        result.message = "首次启动：已创建 3 个示例习惯并保存到 " + pathToUtf8(filePath_);
        return result;
    }

    const bool isRegularFile = std::filesystem::is_regular_file(filePath_, ec);
    if (ec || !isRegularFile) {
        return fail("数据文件路径不是可读取的常规文件：" + pathToUtf8(filePath_));
    }

    std::string text;
    std::string readError;
    if (!readTextFile(filePath_, text, readError)) {
        return fail(readError);
    }

    State parsed;
    std::string parseError;
    bool unsupportedVersion = false;
    if (!parseState(text, parsed, parseError, unsupportedVersion)) {
        if (unsupportedVersion) {
            // 对于高版本文件只报错，不备份后重建，避免破坏用户数据。
            return fail("无法加载数据：" + parseError + "。原文件未被修改。");
        }

        std::filesystem::path backupPath;
        std::string backupError;
        if (!chooseBackupPath(filePath_, backupPath, backupError)) {
            return fail("数据文件解析失败（" + parseError + "），且无法生成备份文件名（" +
                        backupError + "）。原文件未被修改。");
        }

        std::error_code copyError;
        std::filesystem::copy_file(filePath_, backupPath, std::filesystem::copy_options::none,
                                   copyError);
        if (copyError) {
            return fail("数据文件解析失败（" + parseError + "），备份也失败（" +
                        filesystemErrorText(copyError) + "）。原文件未被修改。");
        }

        State fresh = makeSampleState();
        std::string saveError;
        if (!persist(fresh, saveError)) {
            return fail("数据文件解析失败（" + parseError + "）。原文件已备份到 " +
                        pathToUtf8(backupPath) + "，但创建新的示例数据失败：" + saveError);
        }

        state_ = std::move(fresh);
        ready_ = true;

        LoadResult result;
        result.status = LoadStatus::RecoveredFromCorrupt;
        result.backupPath = backupPath;
        result.message = "数据文件已损坏（" + parseError + "）。原文件已备份到 " +
                         pathToUtf8(backupPath) + "，并已创建新的示例数据。";
        return result;
    }

    state_ = std::move(parsed);
    ready_ = true;

    LoadResult result;
    result.status = LoadStatus::Loaded;
    result.message = "已加载数据：" + pathToUtf8(filePath_);
    return result;
}

bool DataManager::save() {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能保存";
        return false;
    }

    std::string error;
    if (!persist(state_, error)) {
        lastError_ = error.empty() ? "保存数据失败" : error;
        return false;
    }
    return true;
}

std::optional<Habit> DataManager::addHabit(const std::string& name,
                                           const std::string& icon,
                                           const std::string& color) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能新增习惯";
        return std::nullopt;
    }

    std::vector<std::string> existingNames;
    existingNames.reserve(state_.habits.size());
    for (const Habit& habit : state_.habits) {
        existingNames.push_back(habit.name);
    }
    const validation::TextValidationResult nameValidation =
        validation::validateHabitName(name, existingNames);
    if (!nameValidation.ok) {
        lastError_ = nameValidation.error;
        return std::nullopt;
    }
    if (state_.nextHabitId < 1 ||
        state_.nextHabitId == std::numeric_limits<HabitId>::max()) {
        lastError_ = "习惯编号已用尽，无法继续新增";
        return std::nullopt;
    }

    State next = state_;
    Habit habit;
    habit.id = next.nextHabitId++;
    habit.name = nameValidation.normalized;
    habit.icon = trimCopy(icon);
    habit.color = trimCopy(color);
    habit.createdAt = utcNowIso();
    habit.archived = false;
    next.habits.push_back(habit);

    if (!commit(std::move(next))) {
        return std::nullopt;
    }
    return habit;
}

std::optional<Habit> DataManager::updateHabit(HabitId id,
                                              const std::string& name,
                                              const std::string& icon,
                                              const std::string& color) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能修改习惯";
        return std::nullopt;
    }

    const auto found = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [id](const Habit& habit) { return habit.id == id; });
    if (found == state_.habits.end()) {
        lastError_ = "要修改的习惯不存在";
        return std::nullopt;
    }
    if (found->archived) {
        lastError_ = "已归档的习惯只读，请先恢复后再修改";
        return std::nullopt;
    }

    // 编辑时排除自己的旧名称；其他未归档和已归档习惯的名称都参与重名校验。
    std::vector<std::string> existingNames;
    existingNames.reserve(state_.habits.size());
    for (const Habit& habit : state_.habits) {
        if (habit.id != id) {
            existingNames.push_back(habit.name);
        }
    }
    const validation::TextValidationResult nameValidation =
        validation::validateHabitName(name, existingNames);
    if (!nameValidation.ok) {
        lastError_ = nameValidation.error;
        return std::nullopt;
    }

    State next = state_;
    Habit& target = next.habits[static_cast<std::size_t>(found - state_.habits.begin())];
    target.name = nameValidation.normalized;
    target.icon = trimCopy(icon);
    target.color = trimCopy(color);
    const Habit updated = target;

    if (!commit(std::move(next))) {
        return std::nullopt;
    }
    return updated;
}

bool DataManager::archiveHabit(HabitId id) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能归档习惯";
        return false;
    }

    const auto found = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [id](const Habit& habit) { return habit.id == id; });
    if (found == state_.habits.end()) {
        lastError_ = "要归档的习惯不存在";
        return false;
    }
    if (found->archived) {
        return true; // 已是归档状态，无需重复写盘
    }

    State next = state_;
    next.habits[static_cast<std::size_t>(found - state_.habits.begin())].archived = true;
    return commit(std::move(next));
}

bool DataManager::restoreHabit(HabitId id) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能恢复习惯";
        return false;
    }

    const auto found = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [id](const Habit& habit) { return habit.id == id; });
    if (found == state_.habits.end()) {
        lastError_ = "要恢复的习惯不存在";
        return false;
    }
    if (!found->archived) {
        return true;
    }

    State next = state_;
    next.habits[static_cast<std::size_t>(found - state_.habits.begin())].archived = false;
    return commit(std::move(next));
}

bool DataManager::deleteHabitPermanently(HabitId id) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能删除习惯";
        return false;
    }

    const bool exists = std::any_of(state_.habits.begin(), state_.habits.end(),
                                    [id](const Habit& habit) { return habit.id == id; });
    if (!exists) {
        lastError_ = "要删除的习惯不存在";
        return false;
    }

    State next = state_;
    next.habits.erase(std::remove_if(next.habits.begin(), next.habits.end(),
                                     [id](const Habit& habit) { return habit.id == id; }),
                      next.habits.end());
    next.checkIns.erase(std::remove_if(next.checkIns.begin(), next.checkIns.end(),
                                       [id](const CheckInRecord& record) {
                                           return record.habitId == id;
                                       }),
                        next.checkIns.end());
    return commit(std::move(next));
}

std::optional<Habit> DataManager::habitById(HabitId id) const {
    const auto found = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [id](const Habit& habit) { return habit.id == id; });
    if (found == state_.habits.end()) {
        return std::nullopt;
    }
    return *found;
}

std::vector<Habit> DataManager::listHabits(bool includeArchived) const {
    std::vector<Habit> result;
    for (const Habit& habit : state_.habits) {
        if (includeArchived || !habit.archived) {
            result.push_back(habit);
        }
    }
    std::sort(result.begin(), result.end(),
              [](const Habit& left, const Habit& right) { return left.id < right.id; });
    return result;
}

std::vector<Habit> DataManager::searchHabits(const std::string& keyword,
                                             bool includeArchived) const {
    const std::string needle = asciiLowerCopy(trimCopy(keyword));
    if (needle.empty()) {
        return listHabits(includeArchived);
    }

    std::vector<Habit> result;
    for (const Habit& habit : state_.habits) {
        if (!includeArchived && habit.archived) {
            continue;
        }
        if (asciiLowerCopy(habit.name).find(needle) != std::string::npos) {
            result.push_back(habit);
        }
    }
    std::sort(result.begin(), result.end(),
              [](const Habit& left, const Habit& right) { return left.id < right.id; });
    return result;
}

bool DataManager::addCheckIn(HabitId habitId, const std::string& date, const std::string& note) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能新增打卡";
        return false;
    }

    const auto habit = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [habitId](const Habit& item) { return item.id == habitId; });
    if (habit == state_.habits.end()) {
        lastError_ = "要打卡的习惯不存在";
        return false;
    }
    if (habit->archived) {
        lastError_ = "已归档的习惯不能打卡，请先恢复";
        return false;
    }
    const std::string today = date::todayLocalIso();
    const validation::DateValidationResult dateValidation =
        validation::validateCheckInDate(date, today);
    if (!dateValidation.ok) {
        lastError_ = dateValidation.error;
        return false;
    }

    const bool duplicate = std::any_of(state_.checkIns.begin(), state_.checkIns.end(),
                                       [habitId, &date](const CheckInRecord& record) {
                                           return record.habitId == habitId && record.date == date;
                                       });
    if (duplicate) {
        lastError_ = "该习惯在 " + date + " 已有打卡记录，不能重复打卡";
        return false;
    }

    State next = state_;
    CheckInRecord record;
    record.habitId = habitId;
    record.date = date;
    record.note = note;
    next.checkIns.push_back(std::move(record));
    return commit(std::move(next));
}

bool DataManager::updateCheckIn(HabitId habitId, const std::string& oldDate,
                                const std::string& newDate, const std::string& note) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能修改打卡";
        return false;
    }

    const auto habit = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [habitId](const Habit& item) { return item.id == habitId; });
    if (habit == state_.habits.end()) {
        lastError_ = "打卡记录所属的习惯不存在";
        return false;
    }
    if (habit->archived) {
        lastError_ = "已归档的习惯只读，请先恢复后再修改打卡";
        return false;
    }

    const auto record = std::find_if(state_.checkIns.begin(), state_.checkIns.end(),
                                     [habitId, &oldDate](const CheckInRecord& item) {
                                         return item.habitId == habitId && item.date == oldDate;
                                     });
    if (record == state_.checkIns.end()) {
        lastError_ = "找不到要修改的打卡记录：" + oldDate;
        return false;
    }
    const std::string today = date::todayLocalIso();
    const validation::DateValidationResult dateValidation =
        validation::validateCheckInDate(newDate, today);
    if (!dateValidation.ok) {
        lastError_ = dateValidation.error;
        return false;
    }
    if (newDate != oldDate) {
        const bool duplicate = std::any_of(state_.checkIns.begin(), state_.checkIns.end(),
                                           [habitId, &newDate](const CheckInRecord& item) {
                                               return item.habitId == habitId && item.date == newDate;
                                           });
        if (duplicate) {
            lastError_ = "该习惯在 " + newDate + " 已有打卡记录，不能移动到这一天";
            return false;
        }
    }

    State next = state_;
    CheckInRecord& target = next.checkIns[static_cast<std::size_t>(record - state_.checkIns.begin())];
    target.date = newDate;
    target.note = note;
    return commit(std::move(next));
}

bool DataManager::removeCheckIn(HabitId habitId, const std::string& date) {
    lastError_.clear();
    if (!ready_) {
        lastError_ = "数据尚未成功加载，不能删除打卡";
        return false;
    }

    const auto habit = std::find_if(state_.habits.begin(), state_.habits.end(),
                                    [habitId](const Habit& item) { return item.id == habitId; });
    if (habit == state_.habits.end()) {
        lastError_ = "打卡记录所属的习惯不存在";
        return false;
    }
    if (habit->archived) {
        lastError_ = "已归档的习惯只读，请先恢复后再删除打卡";
        return false;
    }

    const bool exists = std::any_of(state_.checkIns.begin(), state_.checkIns.end(),
                                    [habitId, &date](const CheckInRecord& item) {
                                        return item.habitId == habitId && item.date == date;
                                    });
    if (!exists) {
        lastError_ = "找不到要删除的打卡记录：" + date;
        return false;
    }

    State next = state_;
    next.checkIns.erase(std::remove_if(next.checkIns.begin(), next.checkIns.end(),
                                       [habitId, &date](const CheckInRecord& item) {
                                           return item.habitId == habitId && item.date == date;
                                       }),
                        next.checkIns.end());
    return commit(std::move(next));
}

std::vector<CheckInRecord> DataManager::listCheckIns(HabitId habitId) const {
    std::vector<CheckInRecord> result;
    for (const CheckInRecord& record : state_.checkIns) {
        if (record.habitId == habitId) {
            result.push_back(record);
        }
    }
    std::sort(result.begin(), result.end(),
              [](const CheckInRecord& left, const CheckInRecord& right) {
                  return left.date < right.date;
              });
    return result;
}

std::optional<CheckInRecord> DataManager::findCheckIn(HabitId habitId,
                                                      const std::string& date) const {
    const auto found = std::find_if(state_.checkIns.begin(), state_.checkIns.end(),
                                    [habitId, &date](const CheckInRecord& item) {
                                        return item.habitId == habitId && item.date == date;
                                    });
    if (found == state_.checkIns.end()) {
        return std::nullopt;
    }
    return *found;
}

std::vector<std::string> DataManager::checkInDates(HabitId habitId) const {
    std::vector<std::string> result;
    for (const CheckInRecord& record : listCheckIns(habitId)) {
        result.push_back(record.date);
    }
    return result;
}

std::optional<HabitStats> DataManager::statsForHabit(HabitId habitId) const {
    if (!habitById(habitId).has_value()) {
        return std::nullopt;
    }
    return calcHabitStats(checkInDates(habitId), date::todayLocalIso());
}

} // namespace studystreak

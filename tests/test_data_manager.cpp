// DataManager 的集成测试：CRUD、持久化、首次启动、损坏恢复、保存失败回滚。
// 每个测试都使用系统临时目录下的独立文件夹，不会读写真实的 %APPDATA%/StudyStreak。

#include "data_manager.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;
using studystreak::CheckInRecord;
using studystreak::DataManager;
using studystreak::HabitId;
using studystreak::LoadStatus;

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

void expectTrue(bool condition, const char* expression, const char* file, int line) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << "  FAIL " << file << ":" << line << "  " << expression << "\n";
    }
}

#define EXPECT_EQ(actual, expected) \
    expectEqual((actual), (expected), #actual " == " #expected, __FILE__, __LINE__)
#define EXPECT_TRUE(condition) expectTrue((condition), #condition, __FILE__, __LINE__)

class TempDir {
public:
    explicit TempDir(const std::string& label) {
        static int serial = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory_ = fs::temp_directory_path() /
                     ("studystreak_test_" + label + "_" + std::to_string(stamp) + "_" +
                      std::to_string(serial++));
        std::error_code ec;
        fs::create_directories(directory_, ec);
        if (ec) {
            throw std::runtime_error("无法创建测试临时目录: " + ec.message());
        }
    }

    ~TempDir() {
        std::error_code ignored;
        fs::remove_all(directory_, ignored);
    }

    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    const fs::path& dir() const { return directory_; }
    fs::path dataFile() const { return directory_ / "data.json"; }

private:
    fs::path directory_;
};

std::string readAll(const fs::path& filePath) {
    std::ifstream input(filePath, std::ios::binary);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

void writeAll(const fs::path& filePath, const std::string& content) {
    std::ofstream output(filePath, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        throw std::runtime_error("无法写入测试文件: " + filePath.string());
    }
    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    output.close();
    if (output.fail()) {
        throw std::runtime_error("写入测试文件失败: " + filePath.string());
    }
}

std::size_t countDirectoryEntries(const fs::path& directory) {
    std::size_t count = 0;
    for (const auto& entry : fs::directory_iterator(directory)) {
        (void)entry;
        ++count;
    }
    return count;
}

void testFirstLaunchCreatesSamplesAndReopens() {
    TempDir dir("first");
    const fs::path file = dir.dir() / "nested" / "StudyStreak" / "data.json";
    EXPECT_TRUE(!fs::exists(file));

    {
        DataManager manager(file);
        const studystreak::LoadResult result = manager.load();
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.status == LoadStatus::CreatedSampleData);
        EXPECT_TRUE(result.message.find("示例") != std::string::npos);
        EXPECT_TRUE(result.backupPath.empty());
        EXPECT_TRUE(manager.lastError().empty());
        EXPECT_TRUE(fs::exists(file));
        EXPECT_TRUE(!fs::exists(fs::path(file.string() + ".tmp")));

        const std::vector<studystreak::Habit> all = manager.listHabits(true);
        EXPECT_EQ(all.size(), std::size_t{3});
        if (all.size() == 3) {
            EXPECT_EQ(all[0].id, HabitId{1});
            EXPECT_EQ(all[1].id, HabitId{2});
            EXPECT_EQ(all[0].name, std::string("背单词"));
            EXPECT_EQ(all[1].name, std::string("刷算法题"));
            EXPECT_EQ(all[2].name, std::string("每日阅读"));
            EXPECT_TRUE(!all[0].createdAt.empty());
            EXPECT_TRUE(!all[0].icon.empty());
            EXPECT_TRUE(!all[0].color.empty());
            EXPECT_TRUE(!all[0].archived);
        }

        const nlohmann::json parsed = nlohmann::json::parse(readAll(file), nullptr, false);
        EXPECT_TRUE(!parsed.is_discarded());
        if (!parsed.is_discarded()) {
            EXPECT_EQ(parsed.at("schemaVersion").get<int>(), 1);
            EXPECT_EQ(parsed.at("nextHabitId").get<int>(), 4);
            EXPECT_EQ(parsed.at("habits").size(), std::size_t{3});
            EXPECT_EQ(parsed.at("checkIns").size(), std::size_t{0});
        }
    }

    {
        DataManager reopened(file);
        const studystreak::LoadResult result = reopened.load();
        EXPECT_TRUE(result.ok());
        EXPECT_TRUE(result.status == LoadStatus::Loaded);
        EXPECT_EQ(reopened.listHabits(true).size(), std::size_t{3});
        const auto added = reopened.addHabit("线性代数", "math", "#111111");
        EXPECT_TRUE(added.has_value());
        if (added.has_value()) {
            EXPECT_EQ(added->id, HabitId{4});
        }
    }

    {
        DataManager again(file);
        const studystreak::LoadResult result = again.load();
        EXPECT_TRUE(result.status == LoadStatus::Loaded);
        const auto fourth = again.habitById(4);
        EXPECT_TRUE(fourth.has_value());
        if (fourth.has_value()) {
            EXPECT_EQ(fourth->name, std::string("线性代数"));
        }
    }
}

void testHabitCrudArchiveAndIdNotReused() {
    TempDir dir("habits");
    const fs::path file = dir.dataFile();
    DataManager manager(file);
    EXPECT_TRUE(manager.load().ok());

    const auto added = manager.addHabit("  线性代数  ", " math ", " #123456 ");
    EXPECT_TRUE(added.has_value());
    if (!added.has_value()) {
        return;
    }
    EXPECT_EQ(added->id, HabitId{4});
    EXPECT_EQ(added->name, std::string("线性代数"));
    EXPECT_EQ(added->icon, std::string("math"));
    EXPECT_EQ(added->color, std::string("#123456"));
    EXPECT_TRUE(!added->archived);
    EXPECT_TRUE(!added->createdAt.empty());

    EXPECT_TRUE(manager.addCheckIn(4, "2024-01-03", "归档后仍保留的历史"));

    const auto updated = manager.updateHabit(4, "线性代数复习", "book", "#ABCDEF");
    EXPECT_TRUE(updated.has_value());
    if (updated.has_value()) {
        EXPECT_EQ(updated->id, HabitId{4});
        EXPECT_EQ(updated->name, std::string("线性代数复习"));
        EXPECT_EQ(updated->icon, std::string("book"));
        EXPECT_EQ(updated->color, std::string("#ABCDEF"));
        EXPECT_EQ(updated->createdAt, added->createdAt);
        EXPECT_TRUE(!updated->archived);
    }
    EXPECT_EQ(manager.listHabits().size(), std::size_t{4});

    // 归档是软删除：默认列表不再显示，但记录、历史打卡和按 id 查询都还在。
    EXPECT_TRUE(manager.archiveHabit(4));
    EXPECT_EQ(manager.listHabits().size(), std::size_t{3});
    EXPECT_EQ(manager.listHabits(true).size(), std::size_t{4});
    const auto archived = manager.habitById(4);
    EXPECT_TRUE(archived.has_value() && archived->archived);
    EXPECT_EQ(manager.listCheckIns(4).size(), std::size_t{1});
    EXPECT_EQ(manager.checkInDates(4).size(), std::size_t{1});

    // 已归档习惯只读，相关失败不能改变状态。
    EXPECT_TRUE(!manager.updateHabit(4, "不应成功", "", "").has_value());
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_TRUE(!manager.addCheckIn(4, "2024-01-04", "不应成功"));
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_TRUE(!manager.removeCheckIn(4, "2024-01-03"));
    EXPECT_TRUE(manager.archiveHabit(4)); // 幂等：重复归档不报错

    EXPECT_TRUE(manager.restoreHabit(4));
    const auto restored = manager.habitById(4);
    EXPECT_TRUE(restored.has_value() && !restored->archived);
    EXPECT_EQ(manager.listHabits().size(), std::size_t{4});

    // 硬删除会级联删除打卡记录，且自增编号不会复用。
    EXPECT_TRUE(manager.addCheckIn(1, "2024-01-01", "会被级联删除"));
    EXPECT_TRUE(manager.deleteHabitPermanently(1));
    EXPECT_TRUE(!manager.habitById(1).has_value());
    EXPECT_TRUE(manager.listCheckIns(1).empty());
    EXPECT_TRUE(!manager.findCheckIn(1, "2024-01-01").has_value());

    const auto next = manager.addHabit("编号不复用");
    EXPECT_TRUE(next.has_value());
    if (next.has_value()) {
        EXPECT_EQ(next->id, HabitId{5});
    }

    {
        DataManager reopened(file);
        EXPECT_TRUE(reopened.load().status == LoadStatus::Loaded);
        EXPECT_EQ(reopened.listHabits(true).size(), std::size_t{4}); // id 2,3,4,5
        EXPECT_TRUE(!reopened.habitById(1).has_value());
        EXPECT_TRUE(reopened.habitById(4).has_value());
        if (reopened.habitById(4).has_value()) {
            EXPECT_EQ(reopened.habitById(4)->name, std::string("线性代数复习"));
            EXPECT_TRUE(!reopened.habitById(4)->archived);
        }
        EXPECT_EQ(reopened.listCheckIns(4).size(), std::size_t{1});
        EXPECT_EQ(reopened.findCheckIn(4, "2024-01-03")->note,
                  std::string("归档后仍保留的历史"));
    }

    {
        // 归档状态也必须跨进程重启保留。
        DataManager reopened(file);
        EXPECT_TRUE(reopened.load().ok());
        EXPECT_TRUE(reopened.archiveHabit(4));
    }
    {
        DataManager reopenedAgain(file);
        EXPECT_TRUE(reopenedAgain.load().status == LoadStatus::Loaded);
        const auto archivedAgain = reopenedAgain.habitById(4);
        EXPECT_TRUE(archivedAgain.has_value() && archivedAgain->archived);
        EXPECT_EQ(reopenedAgain.listHabits().size(), std::size_t{3});
        EXPECT_EQ(reopenedAgain.listCheckIns(4).size(), std::size_t{1});
    }
}

void testCheckInCrudAndValidation() {
    TempDir dir("checkins");
    const fs::path file = dir.dataFile();
    DataManager manager(file);
    EXPECT_TRUE(manager.load().ok());

    EXPECT_TRUE(manager.addCheckIn(2, "2024-01-03", "third"));
    EXPECT_TRUE(manager.addCheckIn(2, "2024-01-01", "first"));
    EXPECT_TRUE(manager.addCheckIn(2, "2024-01-02", "second"));

    const std::vector<std::string> expectedDates = {"2024-01-01", "2024-01-02", "2024-01-03"};
    EXPECT_TRUE(manager.checkInDates(2) == expectedDates);
    const std::vector<CheckInRecord> records = manager.listCheckIns(2);
    EXPECT_EQ(records.size(), std::size_t{3});
    if (records.size() == 3) {
        EXPECT_EQ(records[0].note, std::string("first"));
        EXPECT_EQ(records[1].note, std::string("second"));
        EXPECT_EQ(records[2].note, std::string("third"));
    }

    // 重复、非法日期、未来日期、不存在的习惯全部拒绝。
    EXPECT_TRUE(!manager.addCheckIn(2, "2024-01-02", "duplicate"));
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_TRUE(!manager.addCheckIn(2, "2023-02-29", "invalid non-leap day"));
    EXPECT_TRUE(!manager.addCheckIn(2, "2024-02-30", "invalid day"));
    EXPECT_TRUE(!manager.addCheckIn(2, "2024-1-1", "not strict format"));
    EXPECT_TRUE(!manager.addCheckIn(2, "2999-01-01", "future"));
    EXPECT_TRUE(!manager.addCheckIn(999, "2024-01-01", "missing habit"));

    EXPECT_TRUE(manager.addCheckIn(2, "2024-02-29", "leap"));
    const auto leap = manager.findCheckIn(2, "2024-02-29");
    EXPECT_TRUE(leap.has_value());
    if (leap.has_value()) {
        EXPECT_EQ(leap->note, std::string("leap"));
    }

    // 只改备注，日期不变。
    EXPECT_TRUE(manager.updateCheckIn(2, "2024-02-29", "2024-02-29", "leap note"));
    const auto afterNoteUpdate = manager.findCheckIn(2, "2024-02-29");
    EXPECT_TRUE(afterNoteUpdate.has_value());
    if (afterNoteUpdate.has_value()) {
        EXPECT_EQ(afterNoteUpdate->note, std::string("leap note"));
    }

    // 改日期时不能撞上同习惯已有的日期；失败时原记录必须保持不变。
    EXPECT_TRUE(!manager.updateCheckIn(2, "2024-02-29", "2024-01-02", "duplicate target"));
    const auto unchanged = manager.findCheckIn(2, "2024-02-29");
    EXPECT_TRUE(unchanged.has_value());
    if (unchanged.has_value()) {
        EXPECT_EQ(unchanged->date, std::string("2024-02-29"));
        EXPECT_EQ(unchanged->note, std::string("leap note"));
    }

    // 同时修改日期和备注。
    EXPECT_TRUE(manager.updateCheckIn(2, "2024-02-29", "2024-02-28", "moved"));
    EXPECT_TRUE(!manager.findCheckIn(2, "2024-02-29").has_value());
    const auto moved = manager.findCheckIn(2, "2024-02-28");
    EXPECT_TRUE(moved.has_value());
    if (moved.has_value()) {
        EXPECT_EQ(moved->date, std::string("2024-02-28"));
        EXPECT_EQ(moved->note, std::string("moved"));
    }
    EXPECT_TRUE(!manager.updateCheckIn(2, "2024-02-28", "2023-02-29", "bad date"));
    EXPECT_TRUE(!manager.updateCheckIn(2, "2024-02-28", "2999-01-01", "future"));
    EXPECT_TRUE(!manager.updateCheckIn(999, "2024-01-01", "2024-01-02", "missing habit"));

    EXPECT_TRUE(manager.removeCheckIn(2, "2024-01-03"));
    EXPECT_TRUE(!manager.removeCheckIn(2, "2024-01-03"));

    const std::vector<std::string> expectedAfterDelete = {
        "2024-01-01", "2024-01-02", "2024-02-28"};
    EXPECT_TRUE(manager.checkInDates(2) == expectedAfterDelete);

    {
        DataManager reopened(file);
        EXPECT_TRUE(reopened.load().status == LoadStatus::Loaded);
        EXPECT_TRUE(reopened.checkInDates(2) == expectedAfterDelete);
        const auto reloaded = reopened.findCheckIn(2, "2024-02-28");
        EXPECT_TRUE(reloaded.has_value());
        if (reloaded.has_value()) {
            EXPECT_EQ(reloaded->note, std::string("moved"));
        }

        // 打卡按习惯隔离。
        EXPECT_TRUE(reopened.addCheckIn(3, "2024-01-01", "other habit"));
        EXPECT_EQ(reopened.listCheckIns(2).size(), std::size_t{3});
        EXPECT_EQ(reopened.listCheckIns(3).size(), std::size_t{1});

        const auto stats = reopened.statsForHabit(2);
        EXPECT_TRUE(stats.has_value());
        if (stats.has_value()) {
            EXPECT_EQ(stats->totalDays, 3);
            EXPECT_EQ(stats->longestStreak, 2);
        }
        EXPECT_TRUE(!reopened.statsForHabit(999).has_value());
    }
}

void testSearchAndArchiveFiltering() {
    TempDir dir("search");
    DataManager manager(dir.dataFile());
    EXPECT_TRUE(manager.load().ok());

    const auto readHabit = manager.addHabit("Read C++ Primer", "book", "#222222");
    const auto archivedHabit = manager.addHabit("算法笔记", "note", "#333333");
    EXPECT_TRUE(readHabit.has_value() && archivedHabit.has_value());
    if (!readHabit.has_value() || !archivedHabit.has_value()) {
        return;
    }
    EXPECT_TRUE(manager.archiveHabit(archivedHabit->id));

    EXPECT_EQ(manager.listHabits().size(), std::size_t{4});
    EXPECT_EQ(manager.listHabits(true).size(), std::size_t{5});

    const auto english = manager.searchHabits("read c++");
    EXPECT_EQ(english.size(), std::size_t{1});
    if (english.size() == 1) {
        EXPECT_EQ(english[0].id, readHabit->id);
    }
    EXPECT_EQ(manager.searchHabits("算法").size(), std::size_t{1});       // 只匹配未归档的「刷算法题」
    EXPECT_EQ(manager.searchHabits("算法", true).size(), std::size_t{2}); // 加上已归档的「算法笔记」
    EXPECT_EQ(manager.searchHabits("   ").size(), std::size_t{4});
    EXPECT_EQ(manager.searchHabits("").size(), std::size_t{4});
    EXPECT_EQ(manager.searchHabits("not-there").size(), std::size_t{0});
}

void testSaveFailureRollsBackAndKeepsTempDirectory() {
    TempDir dir("rollback");
    const fs::path file = dir.dataFile();
    DataManager manager(file);
    EXPECT_TRUE(manager.load().ok());
    EXPECT_TRUE(manager.addCheckIn(1, "2024-01-01", "existing"));

    // 让临时文件路径被一个空目录占用，从而确定性触发“无法创建临时数据文件”。
    fs::path tempPath = file;
    tempPath += ".tmp";
    std::error_code ec;
    fs::create_directory(tempPath, ec);
    EXPECT_TRUE(!ec);
    EXPECT_TRUE(fs::is_directory(tempPath));

    const std::string diskBefore = readAll(file);
    const std::size_t habitCountBefore = manager.listHabits(true).size();
    const std::size_t checkInCountBefore = manager.listCheckIns(1).size();

    const auto failedHabit = manager.addHabit("无法落盘的习惯");
    EXPECT_TRUE(!failedHabit.has_value());
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_EQ(manager.listHabits(true).size(), habitCountBefore);
    EXPECT_TRUE(readAll(file) == diskBefore);
    EXPECT_TRUE(fs::is_directory(tempPath)); // 失败路径没有误删本来就存在的目录

    EXPECT_TRUE(!manager.addCheckIn(1, "2024-01-02", "also cannot save"));
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_EQ(manager.listCheckIns(1).size(), checkInCountBefore);
    EXPECT_TRUE(readAll(file) == diskBefore);

    EXPECT_TRUE(!manager.archiveHabit(1));
    const auto stillActive = manager.habitById(1);
    EXPECT_TRUE(stillActive.has_value() && !stillActive->archived);
    EXPECT_TRUE(!manager.save());
    EXPECT_TRUE(readAll(file) == diskBefore);

    // 移除占用路径后恢复正常，且失败的 addHabit 没有消耗 id=4。
    fs::remove(tempPath, ec);
    EXPECT_TRUE(!ec);
    const auto saved = manager.addHabit("现在可以保存");
    EXPECT_TRUE(saved.has_value());
    if (saved.has_value()) {
        EXPECT_EQ(saved->id, HabitId{4});
    }
    EXPECT_TRUE(!fs::exists(tempPath));

    {
        DataManager reopened(file);
        EXPECT_TRUE(reopened.load().status == LoadStatus::Loaded);
        EXPECT_EQ(reopened.listHabits(true).size(), std::size_t{4});
        EXPECT_TRUE(reopened.habitById(4).has_value());
        EXPECT_EQ(reopened.listCheckIns(1).size(), std::size_t{1});
    }
}

void testCorruptJsonIsBackedUpAndRecovered() {
    TempDir dir("corrupt");
    const fs::path file = dir.dataFile();
    const std::string garbage = "{ this is not valid JSON :( }\n\n";
    writeAll(file, garbage);

    DataManager manager(file);
    const studystreak::LoadResult result = manager.load();
    EXPECT_TRUE(result.ok());
    EXPECT_TRUE(result.status == LoadStatus::RecoveredFromCorrupt);
    EXPECT_TRUE(!result.backupPath.empty());
    EXPECT_TRUE(fs::exists(result.backupPath));
    EXPECT_TRUE(result.backupPath != file);
    EXPECT_TRUE(result.backupPath.filename().string().find(".corrupt-") != std::string::npos);
    EXPECT_TRUE(readAll(result.backupPath) == garbage);
    EXPECT_TRUE(readAll(file) != garbage);
    EXPECT_TRUE(result.message.find("备份") != std::string::npos);
    EXPECT_TRUE(manager.lastError().empty());
    EXPECT_EQ(manager.listHabits(true).size(), std::size_t{3});

    const nlohmann::json parsed = nlohmann::json::parse(readAll(file), nullptr, false);
    EXPECT_TRUE(!parsed.is_discarded());
    if (!parsed.is_discarded()) {
        EXPECT_EQ(parsed.at("schemaVersion").get<int>(), 1);
        EXPECT_EQ(parsed.at("habits").size(), std::size_t{3});
    }

    {
        DataManager reopened(file);
        const studystreak::LoadResult second = reopened.load();
        EXPECT_TRUE(second.status == LoadStatus::Loaded);
        EXPECT_TRUE(reopened.addHabit("恢复后的新习惯").has_value());
    }
    {
        DataManager reopenedAgain(file);
        EXPECT_TRUE(reopenedAgain.load().status == LoadStatus::Loaded);
        EXPECT_EQ(reopenedAgain.listHabits(true).size(), std::size_t{4});
    }
}

void testValidJsonWithBrokenReferenceIsRecovered() {
    TempDir dir("semantic-corrupt");
    const fs::path file = dir.dataFile();
    const std::string invalidReference = R"JSON({
  "schemaVersion": 1,
  "nextHabitId": 2,
  "habits": [
    { "id": 1, "name": "有效习惯", "createdAt": "2025-01-01T00:00:00Z" }
  ],
  "checkIns": [
    { "habitId": 99, "date": "2024-01-01", "note": "引用了不存在的习惯" }
  ]
})JSON";
    writeAll(file, invalidReference);

    DataManager manager(file);
    const studystreak::LoadResult result = manager.load();
    EXPECT_TRUE(result.status == LoadStatus::RecoveredFromCorrupt);
    EXPECT_TRUE(fs::exists(result.backupPath));
    EXPECT_TRUE(readAll(result.backupPath) == invalidReference);
    EXPECT_EQ(manager.listHabits(true).size(), std::size_t{3});
}

void testUnsupportedVersionIsNeverOverwritten() {
    TempDir dir("newer-version");
    const fs::path file = dir.dataFile();
    const std::string newerVersion = "{\n  \"schemaVersion\": 2,\n  \"futureField\": true\n}\n";
    writeAll(file, newerVersion);
    const std::size_t entriesBefore = countDirectoryEntries(dir.dir());

    DataManager manager(file);
    const studystreak::LoadResult result = manager.load();
    EXPECT_TRUE(result.status == LoadStatus::Failed);
    EXPECT_TRUE(!result.ok());
    EXPECT_TRUE(result.backupPath.empty());
    EXPECT_TRUE(result.message.find("版本") != std::string::npos);
    EXPECT_TRUE(result.message.find("2") != std::string::npos);
    EXPECT_TRUE(readAll(file) == newerVersion);

    // 加载失败后进入只读保护态：保存与所有修改都必须被拒绝，且不能新建备份或临时文件。
    EXPECT_TRUE(!manager.save());
    EXPECT_TRUE(manager.lastError().find("加载") != std::string::npos);
    EXPECT_TRUE(!manager.addHabit("不应写入").has_value());
    EXPECT_TRUE(!manager.archiveHabit(1));
    EXPECT_TRUE(!manager.addCheckIn(1, "2024-01-01"));
    EXPECT_EQ(countDirectoryEntries(dir.dir()), entriesBefore);
    EXPECT_TRUE(readAll(file) == newerVersion);
}

void testUnloadedManagerAndMissingEntitiesAreRejected() {
    TempDir dir("validation");
    const fs::path file = dir.dataFile();
    {
        DataManager unloaded(file);
        EXPECT_TRUE(!unloaded.addHabit("x").has_value());
        EXPECT_TRUE(unloaded.lastError().find("加载") != std::string::npos);
        EXPECT_TRUE(!unloaded.save());
        EXPECT_TRUE(!fs::exists(file));
    }

    DataManager manager(file);
    EXPECT_TRUE(manager.load().ok());
    const std::size_t before = manager.listHabits(true).size();

    EXPECT_TRUE(!manager.addHabit("   \t\n ").has_value());
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_EQ(manager.listHabits(true).size(), before);
    EXPECT_TRUE(!manager.updateHabit(999, "x", "", "").has_value());
    EXPECT_TRUE(!manager.archiveHabit(999));
    EXPECT_TRUE(!manager.restoreHabit(999));
    EXPECT_TRUE(!manager.deleteHabitPermanently(999));
    EXPECT_TRUE(!manager.addCheckIn(999, "2024-01-01"));
    EXPECT_TRUE(!manager.removeCheckIn(999, "2024-01-01"));
    EXPECT_TRUE(!manager.updateCheckIn(1, "2024-01-01", "2024-01-02", "missing"));
    EXPECT_TRUE(!manager.habitById(999).has_value());
    EXPECT_TRUE(!manager.statsForHabit(999).has_value());
    EXPECT_TRUE(manager.listCheckIns(999).empty());

    // 非法 UTF-8 备注会在 JSON 序列化时被严格检查拒绝；失败后内存和文件都不变。
    std::string invalidUtf8Note = "bad ";
    invalidUtf8Note.push_back(static_cast<char>(0xFF));
    invalidUtf8Note += " byte";
    const std::string diskBefore = readAll(file);
    EXPECT_TRUE(!manager.addCheckIn(1, "2024-01-01", invalidUtf8Note));
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_TRUE(manager.listCheckIns(1).empty());
    EXPECT_TRUE(readAll(file) == diskBefore);

    const auto valid = manager.addHabit("合法习惯");
    EXPECT_TRUE(valid.has_value());
    if (valid.has_value()) {
        EXPECT_EQ(valid->id, HabitId{4});
    }
}

void testDataFilePathThatIsDirectoryFailsCleanly() {
    TempDir dir("directory-path");
    const fs::path file = dir.dataFile();
    std::error_code ec;
    fs::create_directories(file, ec);
    EXPECT_TRUE(!ec);

    DataManager manager(file);
    const studystreak::LoadResult result = manager.load();
    EXPECT_TRUE(result.status == LoadStatus::Failed);
    EXPECT_TRUE(!result.ok());
    EXPECT_TRUE(!result.message.empty());
    EXPECT_TRUE(!manager.addHabit("x").has_value());
    EXPECT_TRUE(fs::is_directory(file)); // 原有目录没有被破坏
    EXPECT_EQ(countDirectoryEntries(dir.dir()), std::size_t{1});
}

void testDefaultDataFilePathUsesStudyStreakDirectory() {
    const fs::path path = DataManager::defaultDataFilePath();
    EXPECT_EQ(path.filename().string(), std::string("data.json"));
    EXPECT_EQ(path.parent_path().filename().string(), std::string("StudyStreak"));

#if defined(_WIN32)
    const char* appData = std::getenv("APPDATA");
    if (appData != nullptr && *appData != '\0') {
        const fs::path expected = fs::path(appData) / "StudyStreak" / "data.json";
        EXPECT_TRUE(path == expected);
    }
#endif
}

void testNameValidationAndRenameForeignKeys() {
    TempDir dir("name-integrity");
    const fs::path file = dir.dataFile();
    DataManager manager(file);
    EXPECT_TRUE(manager.load().ok());

    const auto original = manager.addHabit("  旧名字  ", "book", "#111111");
    EXPECT_TRUE(original.has_value());
    if (!original.has_value()) {
        return;
    }
    EXPECT_EQ(original->id, HabitId{4});
    EXPECT_EQ(original->name, std::string("旧名字"));
    EXPECT_TRUE(manager.addCheckIn(4, "2024-01-01", "first"));
    EXPECT_TRUE(manager.addCheckIn(4, "2024-01-02", "second"));

    // validator 规则由 DataManager 再次守门：重名（含首尾空白差异）与超长名称全部拒绝。
    const std::size_t countBeforeRejectedAdds = manager.listHabits(true).size();
    EXPECT_TRUE(!manager.addHabit("背单词").has_value());
    EXPECT_TRUE(!manager.lastError().empty());
    EXPECT_TRUE(!manager.addHabit("　旧名字\t").has_value());
    EXPECT_EQ(manager.listHabits(true).size(), countBeforeRejectedAdds);

    std::string tooLong;
    for (int index = 0; index < 21; ++index) {
        tooLong += "学";
    }
    EXPECT_TRUE(!manager.addHabit(tooLong).has_value());
    EXPECT_TRUE(manager.lastError().find("20") != std::string::npos);
    EXPECT_EQ(manager.listHabits(true).size(), countBeforeRejectedAdds);

    // 编辑别的习惯时也不能改成已存在的名称。
    const auto duplicateUpdate = manager.updateHabit(1, "旧名字", "", "");
    EXPECT_TRUE(!duplicateUpdate.has_value());
    EXPECT_TRUE(!manager.lastError().empty());
    const auto unchangedOne = manager.habitById(1);
    EXPECT_TRUE(unchangedOne.has_value() && unchangedOne->name == "背单词");

    // 已归档习惯的名称同样占用，避免恢复后与现有习惯重名。
    EXPECT_TRUE(manager.archiveHabit(1));
    EXPECT_TRUE(!manager.addHabit("背单词").has_value());
    EXPECT_TRUE(manager.restoreHabit(1));

    // 编辑自身时排除自己的旧名称；仅首尾空白不同视为同一名称，可正常保存其他字段。
    const auto selfUpdate = manager.updateHabit(4, "  旧名字  ", "notebook", "#222222");
    EXPECT_TRUE(selfUpdate.has_value());
    if (!selfUpdate.has_value()) {
        return;
    }
    EXPECT_EQ(selfUpdate->id, HabitId{4});
    EXPECT_EQ(selfUpdate->name, std::string("旧名字"));
    EXPECT_EQ(selfUpdate->icon, std::string("notebook"));
    EXPECT_EQ(selfUpdate->color, std::string("#222222"));
    EXPECT_EQ(selfUpdate->createdAt, original->createdAt);

    // 改成 21 个字符必须失败，旧名称保持不变。
    EXPECT_TRUE(!manager.updateHabit(4, tooLong, "notebook", "#222222").has_value());
    EXPECT_EQ(manager.habitById(4)->name, std::string("旧名字"));

    // 核心外键检查：改名只更新 Habit 自身字段，Habit.id 不变，CheckInRecord.habitId 全部保持。
    const auto renamed = manager.updateHabit(4, "新名字", "notebook", "#222222");
    EXPECT_TRUE(renamed.has_value());
    if (!renamed.has_value()) {
        return;
    }
    EXPECT_EQ(renamed->id, HabitId{4});
    EXPECT_EQ(renamed->name, std::string("新名字"));
    EXPECT_EQ(renamed->createdAt, original->createdAt);

    const std::vector<CheckInRecord> records = manager.listCheckIns(4);
    EXPECT_EQ(records.size(), std::size_t{2});
    for (const CheckInRecord& record : records) {
        EXPECT_EQ(record.habitId, HabitId{4});
    }
    const auto first = manager.findCheckIn(4, "2024-01-01");
    const auto second = manager.findCheckIn(4, "2024-01-02");
    EXPECT_TRUE(first.has_value() && first->habitId == 4 && first->note == "first");
    EXPECT_TRUE(second.has_value() && second->habitId == 4 && second->note == "second");
    const auto stats = manager.statsForHabit(4);
    EXPECT_TRUE(stats.has_value() && stats->totalDays == 2 && stats->longestStreak == 2);

    // 直接检查落盘 JSON 的引用完整性：checkIns 中的 habitId 都能在 habits 中找到，
    // 且改名后的 habit 仍保留两条记录；不存在悬空引用。
    const nlohmann::json parsed = nlohmann::json::parse(readAll(file), nullptr, false);
    EXPECT_TRUE(!parsed.is_discarded());
    if (!parsed.is_discarded()) {
        std::set<HabitId> persistedIds;
        for (const auto& item : parsed.at("habits")) {
            persistedIds.insert(item.at("id").get<HabitId>());
            if (item.at("id").get<HabitId>() == 4) {
                EXPECT_EQ(item.at("name").get<std::string>(), std::string("新名字"));
                EXPECT_EQ(item.at("icon").get<std::string>(), std::string("notebook"));
                EXPECT_EQ(item.at("color").get<std::string>(), std::string("#222222"));
            }
        }
        int recordsForFour = 0;
        for (const auto& item : parsed.at("checkIns")) {
            const HabitId referencedId = item.at("habitId").get<HabitId>();
            EXPECT_TRUE(persistedIds.count(referencedId) == 1); // 没有悬空外键
            if (referencedId == 4) {
                ++recordsForFour;
            }
        }
        EXPECT_EQ(recordsForFour, 2);
    }

    {
        DataManager reopened(file);
        EXPECT_TRUE(reopened.load().status == LoadStatus::Loaded);
        const auto reloaded = reopened.habitById(4);
        EXPECT_TRUE(reloaded.has_value() && reloaded->name == "新名字");
        EXPECT_EQ(reopened.listCheckIns(4).size(), std::size_t{2});
    }
}

} // namespace

int main() {
    struct TestCase {
        const char* name;
        void (*run)();
    };

    const TestCase tests[] = {
        {"firstLaunchCreatesSamplesAndReopens", &testFirstLaunchCreatesSamplesAndReopens},
        {"habitCrudArchiveAndIdNotReused", &testHabitCrudArchiveAndIdNotReused},
        {"checkInCrudAndValidation", &testCheckInCrudAndValidation},
        {"searchAndArchiveFiltering", &testSearchAndArchiveFiltering},
        {"saveFailureRollsBackAndKeepsTempDirectory", &testSaveFailureRollsBackAndKeepsTempDirectory},
        {"corruptJsonIsBackedUpAndRecovered", &testCorruptJsonIsBackedUpAndRecovered},
        {"validJsonWithBrokenReferenceIsRecovered", &testValidJsonWithBrokenReferenceIsRecovered},
        {"unsupportedVersionIsNeverOverwritten", &testUnsupportedVersionIsNeverOverwritten},
        {"unloadedManagerAndMissingEntitiesAreRejected", &testUnloadedManagerAndMissingEntitiesAreRejected},
        {"dataFilePathThatIsDirectoryFailsCleanly", &testDataFilePathThatIsDirectoryFailsCleanly},
        {"defaultDataFilePathUsesStudyStreakDirectory", &testDefaultDataFilePathUsesStudyStreakDirectory},
        {"nameValidationAndRenameForeignKeys", &testNameValidationAndRenameForeignKeys},
    };

    int failedCases = 0;
    for (const TestCase& test : tests) {
        const int failuresBefore = g_failures;
        try {
            test.run();
        } catch (const std::exception& exception) {
            ++g_failures;
            std::cerr << "  FAIL " << test.name << " threw an exception: " << exception.what() << "\n";
        }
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

#pragma once

#include "models.h"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace studystreak {

enum class LoadStatus {
    Loaded,               // 成功读取已有文件
    CreatedSampleData,    // 首次启动：文件不存在，已创建示例数据并写入磁盘
    RecoveredFromCorrupt, // 原文件损坏：已备份，并用新的示例数据恢复可用状态
    Failed                // 未修改原文件；message 中包含可展示给用户的中文原因
};

struct LoadResult {
    LoadStatus status = LoadStatus::Failed;
    std::string message;              // 可直接展示给用户的友好提示
    std::filesystem::path backupPath; // 仅 RecoveredFromCorrupt 时非空

    bool ok() const noexcept { return status != LoadStatus::Failed; }
};

// 本地 JSON 数据仓库：负责内存状态、CRUD、校验和原子持久化。
//
// 使用约定：
//   1. 创建对象后必须先调用 load()；load() 失败时所有写操作都会被拒绝，避免覆盖原文件。
//   2. 每个成功的写操作都会立即保存到磁盘。保存失败时：返回失败，lastError() 给出原因，
//      内存状态与磁盘文件都保持不变（要么整次修改成功，要么整次修改不生效）。
//   3. 归档是默认的“删除”方式：设置 archived=true，但保留习惯和全部打卡历史。
//      deleteHabitPermanently() 才会真正删除习惯及其打卡记录。
//   4. 已归档习惯只读：不能编辑、打卡或取消打卡，但可以查询和恢复。
//   5. 所有查询返回副本；不存在时返回 nullopt/空 vector/false，不抛出业务异常。
class DataManager {
public:
    // dataFilePath 为空时使用 defaultDataFilePath()；测试或绿色版可注入自定义路径。
    explicit DataManager(std::filesystem::path dataFilePath = {});

    // Windows: %APPDATA%/StudyStreak/data.json（通过 FOLDERID_RoamingAppData 获取）。
    // 其他平台: $XDG_DATA_HOME/StudyStreak/data.json 或 ~/.local/share/StudyStreak/data.json。
    static std::filesystem::path defaultDataFilePath();

    // 读取数据；处理首次创建、JSON 损坏备份恢复、版本不兼容等情况。
    LoadResult load();

    // 手动立即保存当前状态；通常不需要调用，因为写操作已经自动保存。
    bool save();

    // ---------- 习惯：增删改查 ----------
    // 名称规则由 validator.h 统一定义：去首尾空白后非空、1~20 个 Unicode 字符、
    // 不与已有习惯重名（包括已归档习惯）。新增成功返回带 id/createdAt 的完整 Habit。
    std::optional<Habit> addHabit(const std::string& name,
                                  const std::string& icon = std::string(),
                                  const std::string& color = std::string());

    // 修改 name/icon/color；id、createdAt、archived 不变，也不会触碰打卡记录。
    // 重名校验时排除该习惯自己的旧名称；不存在、已归档或验证失败时返回 nullopt。
    std::optional<Habit> updateHabit(HabitId id,
                                     const std::string& name,
                                     const std::string& icon,
                                     const std::string& color);

    bool archiveHabit(HabitId id);              // 软删除：保留历史，默认查询不再列出
    bool restoreHabit(HabitId id);              // 从归档恢复
    bool deleteHabitPermanently(HabitId id);    // 硬删除：同时删除该习惯的所有打卡记录

    std::optional<Habit> habitById(HabitId id) const; // 已归档的习惯也能查到
    std::vector<Habit> listHabits(bool includeArchived = false) const; // 按 id 升序
    // 名称子串搜索（ASCII 英文不区分大小写）；keyword 为空时等同 listHabits。
    std::vector<Habit> searchHabits(const std::string& keyword,
                                    bool includeArchived = false) const;

    // ---------- 打卡记录：增删改查 ----------
    // 日期规则由 validator.h 统一定义（合法日历日期且不晚于本机今天）；
    // 同一习惯同一天只能有一条记录。
    bool addCheckIn(HabitId habitId, const std::string& date,
                    const std::string& note = std::string());

    // 以 (habitId, oldDate) 定位原记录，可同时修改日期和备注；日期改动后也不能重复。
    bool updateCheckIn(HabitId habitId, const std::string& oldDate,
                       const std::string& newDate, const std::string& note);

    bool removeCheckIn(HabitId habitId, const std::string& date);

    std::vector<CheckInRecord> listCheckIns(HabitId habitId) const; // 按日期升序
    std::optional<CheckInRecord> findCheckIn(HabitId habitId, const std::string& date) const;
    std::vector<std::string> checkInDates(HabitId habitId) const;  // 升序、无重复
    std::optional<HabitStats> statsForHabit(HabitId habitId) const; // 习惯不存在返回 nullopt

    // ---------- 辅助查询 ----------
    const std::filesystem::path& dataFilePath() const noexcept { return filePath_; }
    const std::string& lastError() const noexcept { return lastError_; }

private:
    struct State {
        std::vector<Habit> habits;
        std::vector<CheckInRecord> checkIns;
        HabitId nextHabitId = 1;
    };

    static State makeSampleState();
    static bool parseState(const std::string& text, State& result, std::string& error,
                           bool& unsupportedVersion);
    static std::string serializeState(const State& state);
    bool persist(const State& state, std::string& error) const;
    bool commit(State next);

    std::filesystem::path filePath_;
    State state_;
    std::string lastError_;
    bool ready_ = false; // load() 成功后才允许写操作，防止加载失败时覆盖原文件
};

} // namespace studystreak

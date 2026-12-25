#pragma once

// 习惯列表的模型与代理：
//   HabitListModel       把 DataManager 的查询结果转换成带连续天数、完成率的行快照
//   HabitFilterProxyModel 负责名称子串过滤与按创建时间/连续天数/完成率排序

#include "data_manager.h"

#include <QAbstractListModel>
#include <QSortFilterProxyModel>
#include <QString>

#include <vector>

namespace studystreak::ui {

class HabitListModel final : public QAbstractListModel {
    Q_OBJECT

public:
    enum Role {
        HabitIdRole = Qt::UserRole + 1,
        NameRole,
        IconRole,
        ColorRole,
        CreatedAtRole,
        CurrentStreakRole,
        LongestStreakRole,
        TotalDaysRole,
        CompletionRateRole
    };

    explicit HabitListModel(studystreak::DataManager& dataManager, QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    // 重新查询 DataManager 并重置模型；只列出未归档习惯。
    void refresh();

    // 该行的习惯 id；越界返回 0。
    qint64 habitIdForRow(int row) const;

private:
    struct Row {
        qint64 id = 0;
        QString name;
        QString icon;
        QString color;
        QString createdAt; // 原始 UTC ISO 字符串，用于排序和详情展示
        int currentStreak = 0;
        int longestStreak = 0;
        int totalDays = 0;
        double completionRate = 0.0;
    };

    studystreak::DataManager& dataManager_;
    std::vector<Row> rows_;
};

// 列表很小（课程作业场景几十条以内），使用 QSortFilterProxyModel 而不是手工重建
// QListWidget：过滤、排序、保持视图/选择模型同步都由 Qt 处理，UI 代码不需要反复清空窗口。
class HabitFilterProxyModel final : public QSortFilterProxyModel {
    Q_OBJECT

public:
    enum class SortKey {
        CreatedAt = 0,
        CurrentStreak = 1,
        CompletionRate = 2
    };
    Q_ENUM(SortKey)

    explicit HabitFilterProxyModel(QObject* parent = nullptr);

    QString filterText() const { return filterText_; }
    void setFilterText(const QString& text);

    SortKey sortKey() const { return sortKey_; }
    // 切换主排序键并按降序排列（最新 / 最多 / 最高）。
    void sortByKey(SortKey key);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;
    bool lessThan(const QModelIndex& sourceLeft, const QModelIndex& sourceRight) const override;

private:
    QString filterText_;
    SortKey sortKey_ = SortKey::CreatedAt;
};

} // namespace studystreak::ui

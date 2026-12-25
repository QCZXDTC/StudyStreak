#include "habit_list_model.h"

#include "view_utils.h"

namespace studystreak::ui {

HabitListModel::HabitListModel(studystreak::DataManager& dataManager, QObject* parent)
    : QAbstractListModel(parent), dataManager_(dataManager) {}

int HabitListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant HabitListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 ||
        static_cast<std::size_t>(index.row()) >= rows_.size()) {
        return {};
    }

    const Row& row = rows_[static_cast<std::size_t>(index.row())];
    switch (role) {
    case Qt::DisplayRole:
        return row.name;
    case Qt::AccessibleTextRole:
        return QStringLiteral("%1，当前连续 %2 天，完成率 %3")
            .arg(row.name)
            .arg(row.currentStreak)
            .arg(percentText(row.completionRate));
    case HabitIdRole:
        return row.id;
    case NameRole:
        return row.name;
    case IconRole:
        return row.icon;
    case ColorRole:
        return row.color;
    case CreatedAtRole:
        return row.createdAt;
    case CurrentStreakRole:
        return row.currentStreak;
    case LongestStreakRole:
        return row.longestStreak;
    case TotalDaysRole:
        return row.totalDays;
    case CompletionRateRole:
        return row.completionRate;
    default:
        return {};
    }
}

void HabitListModel::refresh() {
    beginResetModel();
    rows_.clear();

    // 主列表只显示未归档习惯；已归档项由“已归档习惯”页面通过 DataManager 单独查询。
    const std::vector<studystreak::Habit> habits = dataManager_.listHabits(false);
    rows_.reserve(habits.size());
    for (const studystreak::Habit& habit : habits) {
        Row row;
        row.id = habit.id;
        row.name = qstr(habit.name);
        row.icon = qstr(habit.icon);
        row.color = qstr(habit.color);
        row.createdAt = qstr(habit.createdAt);
        const std::optional<studystreak::HabitStats> stats =
            dataManager_.statsForHabit(habit.id);
        if (stats.has_value()) {
            row.currentStreak = stats->currentStreak;
            row.longestStreak = stats->longestStreak;
            row.totalDays = stats->totalDays;
            row.completionRate = stats->completionRate;
        }
        rows_.push_back(std::move(row));
    }

    endResetModel();
}

qint64 HabitListModel::habitIdForRow(int row) const {
    if (row < 0 || static_cast<std::size_t>(row) >= rows_.size()) {
        return 0;
    }
    return rows_[static_cast<std::size_t>(row)].id;
}

HabitFilterProxyModel::HabitFilterProxyModel(QObject* parent)
    : QSortFilterProxyModel(parent) {
    setDynamicSortFilter(true);
    setSortCaseSensitivity(Qt::CaseInsensitive);
    sort(0, Qt::DescendingOrder);
}

void HabitFilterProxyModel::setFilterText(const QString& text) {
    const QString normalized = text.trimmed();
    if (filterText_ == normalized) {
        return;
    }
    filterText_ = normalized;
    invalidateFilter();
}

void HabitFilterProxyModel::sortByKey(SortKey key) {
    sortKey_ = key;
    invalidate();
    sort(0, Qt::DescendingOrder);
}

bool HabitFilterProxyModel::filterAcceptsRow(int sourceRow,
                                            const QModelIndex& sourceParent) const {
    if (filterText_.isEmpty()) {
        return true;
    }
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    const QString name = index.data(HabitListModel::NameRole).toString();
    // 子串 + 不区分大小写，对中文名称即“包含这些字”。
    return name.contains(filterText_, Qt::CaseInsensitive);
}

bool HabitFilterProxyModel::lessThan(const QModelIndex& sourceLeft,
                                     const QModelIndex& sourceRight) const {
    const qint64 leftId = sourceLeft.data(HabitListModel::HabitIdRole).toLongLong();
    const qint64 rightId = sourceRight.data(HabitListModel::HabitIdRole).toLongLong();
    const int leftStreak = sourceLeft.data(HabitListModel::CurrentStreakRole).toInt();
    const int rightStreak = sourceRight.data(HabitListModel::CurrentStreakRole).toInt();
    const double leftRate = sourceLeft.data(HabitListModel::CompletionRateRole).toDouble();
    const double rightRate = sourceRight.data(HabitListModel::CompletionRateRole).toDouble();

    // 所有比较都写“升序”语义；MainWindow 固定使用 DescendingOrder，
    // 因此实际展示顺序是：最新 / 连续最多 / 完成率最高。
    switch (sortKey_) {
    case SortKey::CreatedAt: {
        const QString leftCreated =
            sourceLeft.data(HabitListModel::CreatedAtRole).toString();
        const QString rightCreated =
            sourceRight.data(HabitListModel::CreatedAtRole).toString();
        if (leftCreated != rightCreated) {
            return leftCreated < rightCreated;
        }
        return leftId < rightId; // 同一秒创建时，后创建的 id 更大、排在前面
    }
    case SortKey::CurrentStreak:
        if (leftStreak != rightStreak) {
            return leftStreak < rightStreak;
        }
        if (leftRate != rightRate) {
            return leftRate < rightRate;
        }
        return leftId < rightId;
    case SortKey::CompletionRate:
        if (leftRate != rightRate) {
            return leftRate < rightRate;
        }
        if (leftStreak != rightStreak) {
            return leftStreak < rightStreak;
        }
        return leftId < rightId;
    }
    return leftId < rightId;
}

} // namespace studystreak::ui

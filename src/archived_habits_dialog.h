#pragma once

// “已归档习惯”页面（模态 QDialog）：
//   * 列出 archived=true 的习惯及各自打卡记录数量
//   * “恢复”请求由 MainWindow 调 DataManager::restoreHabit()
//   * “彻底删除”在页面内二次确认（明确展示将级联删除的打卡记录数）后再发请求
//
// 本对话框不直接访问 DataManager，只展示数据并通过信号请求操作。

#include "models.h"

#include <QDialog>

#include <vector>

class QLabel;
class QScrollArea;
class QVBoxLayout;
class QWidget;

namespace studystreak::ui {

struct ArchivedHabitView {
    studystreak::Habit habit;
    int checkInCount = 0;
};

class ArchivedHabitsDialog final : public QDialog {
    Q_OBJECT

public:
    explicit ArchivedHabitsDialog(QWidget* parent = nullptr);

    void setHabits(const std::vector<ArchivedHabitView>& habits);
    int archivedCount() const noexcept { return static_cast<int>(habits_.size()); }

signals:
    void restoreRequested(qint64 habitId);
    void deletePermanentlyRequested(qint64 habitId);

private:
    void rebuildRows();
    void clearRows();
    QWidget* createRow(const ArchivedHabitView& view);
    QWidget* createEmptyState();
    void requestPermanentDelete(qint64 habitId);

    std::vector<ArchivedHabitView> habits_;
    QLabel* countLabel_ = nullptr;
    QScrollArea* scrollArea_ = nullptr;
    QWidget* rowsWidget_ = nullptr;
    QVBoxLayout* rowsLayout_ = nullptr;
};

} // namespace studystreak::ui

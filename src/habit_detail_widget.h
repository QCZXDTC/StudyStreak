#pragma once

// 右侧习惯详情面板：名称/创建时间、三个统计卡片、可点击的近 30 天热力图、
// 今日打卡/取消打卡按钮，以及编辑/删除按钮。
// 本控件不直接修改 DataManager，只通过信号请求 MainWindow 执行写操作。

#include "models.h"

#include <QDate>
#include <QFrame>
#include <QSet>

class QLabel;
class QPushButton;
class QStackedWidget;

namespace studystreak::ui {

class CheckInHeatmap;
class StatCard;
class ElidedLabel;

// 取消某天打卡的二次确认框（今日按钮与热力图补打卡共用）。
// 仅当用户点击“确认取消”时返回 true；默认按钮/ESC 都是“再想想”。
bool confirmCheckInRemoval(QWidget* parent, const QDate& date);

class HabitDetailWidget final : public QFrame {
    Q_OBJECT

public:
    explicit HabitDetailWidget(QWidget* parent = nullptr);

    void setHabit(const studystreak::Habit& habit, const studystreak::HabitStats& stats,
                  const QSet<QDate>& checkedDates, const QDate& today, bool checkedToday);
    void showEmptyState(const QString& iconGlyph, const QString& title,
                        const QString& description);

    qint64 habitId() const { return habitId_; }
    bool isCheckedToday() const { return checkedToday_; }

signals:
    void checkInTodayRequested();
    void undoTodayRequested();
    // 点击热力图中今天或过去某一天时发出；未来日期由热力图自身忽略，不会发出。
    void backfillDateClicked(const QDate& date);
    void editRequested();
    void deleteRequested();

private slots:
    void onCheckInButtonClicked();

private:
    QWidget* buildContentPage();
    QWidget* buildEmptyPage();
    void refreshCheckInButton();

    QStackedWidget* stack_ = nullptr;

    ElidedLabel* nameLabel_ = nullptr;
    QLabel* createdAtLabel_ = nullptr;
    QLabel* iconLabel_ = nullptr;

    StatCard* currentStatCard_ = nullptr;
    StatCard* longestStatCard_ = nullptr;
    StatCard* totalStatCard_ = nullptr;

    CheckInHeatmap* heatmap_ = nullptr;
    QLabel* heatmapRangeLabel_ = nullptr;
    QLabel* completionRateLabel_ = nullptr;

    QPushButton* checkInButton_ = nullptr;
    QPushButton* editButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;

    QLabel* emptyIconLabel_ = nullptr;
    QLabel* emptyTitleLabel_ = nullptr;
    QLabel* emptyDescriptionLabel_ = nullptr;

    qint64 habitId_ = 0;
    QDate today_;
    bool hasHabit_ = false;
    bool checkedToday_ = false;
};

} // namespace studystreak::ui

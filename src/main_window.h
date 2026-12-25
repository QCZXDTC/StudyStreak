#pragma once

// StudyStreak 主窗口：
//   顶部工具栏（新建/搜索/排序） + 左侧习惯列表 + 右侧详情 + 底部状态栏。
// 本窗口只依赖注入的 DataManager，不创建全局单例。

#include <QMainWindow>

class QComboBox;
class QDate;
class QEvent;
class QLabel;
class QLineEdit;
class QListView;
class QPushButton;
class QStackedWidget;

namespace studystreak {
class DataManager;
}

namespace studystreak::ui {

class HabitDetailWidget;
class HabitFilterProxyModel;
class HabitListModel;

class MainWindow final : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(studystreak::DataManager& dataManager, QWidget* parent = nullptr);

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onNewHabitClicked();
    void onSearchTextChanged(const QString& text);
    void onSortChanged(int index);
    void onCurrentChanged(const QModelIndex& current, const QModelIndex& previous);
    void onCheckInTodayRequested();
    void onUndoTodayRequested();
    void onEditHabitRequested();
    void onDeleteHabitRequested();
    void onArchivedButtonClicked();
    void onHabitDoubleClicked(const QModelIndex& index);
    void onBackfillDateClicked(const QDate& date);

private:
    void setupUi();
    void setupModelsAndConnections();

    QWidget* buildTopBar();
    QWidget* buildSidebar();
    void buildStatusBar();

    // 重新读取 DataManager 的值，重建列表模型，并尽量保持 preferredHabitId 被选中。
    void refreshAll(qint64 preferredHabitId = 0);
    // 根据当前代理模型的可见行选择目标习惯；若不可见则选第一行，或显示空状态。
    void syncSelectionAndDetail(qint64 preferredHabitId);
    void refreshDetail(qint64 habitId);
    void refreshStatusBar();
    void updateStatusPathElision();
    void updateHabitCount();
    void updateArchivedButton();
    void editHabit(qint64 habitId);

    QModelIndex proxyIndexForHabit(qint64 habitId) const;
    qint64 currentHabitId() const;

    studystreak::DataManager& dataManager_;

    HabitListModel* listModel_ = nullptr;
    HabitFilterProxyModel* proxyModel_ = nullptr;
    QListView* listView_ = nullptr;
    QStackedWidget* sidebarStack_ = nullptr;
    QWidget* listEmptyPage_ = nullptr;
    QLabel* listEmptyIcon_ = nullptr;
    QLabel* listEmptyTitle_ = nullptr;
    QLabel* listEmptyDescription_ = nullptr;

    QPushButton* newHabitButton_ = nullptr;
    QLineEdit* searchEdit_ = nullptr;
    QComboBox* sortCombo_ = nullptr;
    QLabel* habitCountLabel_ = nullptr;
    HabitDetailWidget* detailWidget_ = nullptr;
    QPushButton* archivedButton_ = nullptr;

    QLabel* dataPathLabel_ = nullptr;
    QLabel* lastSavedLabel_ = nullptr;
    QString statusPathFullText_;

    qint64 selectedHabitId_ = 0;
};

} // namespace studystreak::ui

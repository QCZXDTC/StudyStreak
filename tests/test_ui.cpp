// Qt Widgets UI 交互测试（离屏运行，不读写真实用户数据目录）。
// 覆盖：搜索/排序/选择、新建习惯、今日打卡、列表与详情即时刷新、取消打卡二次确认。

#include "archived_habits_dialog.h"
#include "checkin_heatmap.h"
#include "data_manager.h"
#include "date_utils.h"
#include "habit_dialog.h"
#include "habit_list_model.h"
#include "main_window.h"
#include "stat_card.h"
#include "statistics.h"

#include <QtTest>

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPushButton>
#include <QStyle>
#include <QStyleFactory>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QWindow>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

using studystreak::CheckInRecord;
using studystreak::DataManager;
using studystreak::Habit;
using studystreak::HabitStats;
using studystreak::ui::CheckInHeatmap;
using studystreak::ui::ArchivedHabitsDialog;
using studystreak::ui::HabitDialog;
using studystreak::ui::HabitListModel;
using studystreak::ui::MainWindow;
using studystreak::ui::StatCard;

// 与数据层测试使用同一套 std::filesystem 临时目录（QTemporaryDir 在受限终端里
// 创建的文件系统权限会导致 std::ofstream 无法写入，因此不用它）。
class UiTempDir {
public:
    UiTempDir() {
        static int serial = 0;
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory_ = fs::temp_directory_path() /
                     ("studystreak_ui_tests_" + std::to_string(stamp) + "_" +
                      std::to_string(serial++));
        std::error_code ec;
        fs::create_directories(directory_, ec);
        valid_ = !ec && fs::is_directory(directory_);
    }

    ~UiTempDir() {
        std::error_code ignored;
        fs::remove_all(directory_, ignored);
    }

    UiTempDir(const UiTempDir&) = delete;
    UiTempDir& operator=(const UiTempDir&) = delete;

    bool valid() const { return valid_; }
    fs::path filePath() const { return directory_ / "data.json"; }

private:
    fs::path directory_;
    bool valid_ = false;
};

QDate localToday() {
    return QDate::fromString(QString::fromStdString(studystreak::date::todayLocalIso()),
                             Qt::ISODate);
}

std::string isoDate(const QDate& date) {
    return date.toString(QStringLiteral("yyyy-MM-dd")).toStdString();
}

// 示例习惯 id=1/2/3；额外添加 id=4（无打卡）。
// 统计结果：
//   id1 当前 7、最长 7、累计 7、完成率 7/30（今天已打卡）
//   id2 当前 3、最长 3、累计 3、完成率 3/30（今天未打卡）
//   id3 当前 0、最长 2、累计 2、完成率 2/30
//   id4 全 0
bool seedHistory(DataManager& manager, const QDate& today) {
    for (int offset = 6; offset >= 0; --offset) {
        if (!manager.addCheckIn(1, isoDate(today.addDays(-offset)))) {
            return false;
        }
    }
    for (int offset = 3; offset >= 1; --offset) {
        if (!manager.addCheckIn(2, isoDate(today.addDays(-offset)))) {
            return false;
        }
    }
    if (!manager.addCheckIn(3, isoDate(today.addDays(-20))) ||
        !manager.addCheckIn(3, isoDate(today.addDays(-19)))) {
        return false;
    }
    const auto added = manager.addHabit("Read C++ Primer", "📘", "#0EA5A4");
    return added.has_value() && added->id == 4;
}

qint64 habitIdAt(const QAbstractItemModel* model, int row) {
    return model->index(row, 0).data(HabitListModel::HabitIdRole).toLongLong();
}

int rowForHabit(const QAbstractItemModel* model, qint64 habitId) {
    for (int row = 0; row < model->rowCount(); ++row) {
        if (habitIdAt(model, row) == habitId) {
            return row;
        }
    }
    return -1;
}

std::vector<qint64> idsInOrder(const QAbstractItemModel* model) {
    std::vector<qint64> ids;
    for (int row = 0; row < model->rowCount(); ++row) {
        ids.push_back(habitIdAt(model, row));
    }
    return ids;
}

// 与 CheckInHeatmap::paintEvent 使用同一套几何，计算某个日期格的中心点（用于模拟真实点击）。
QPoint heatmapCellCenter(const CheckInHeatmap* heatmap, int index) {
    constexpr qreal gap = CheckInHeatmap::kCellGap;
    const qreal widthCell =
        (heatmap->width() - gap * (CheckInHeatmap::kColumns - 1)) / CheckInHeatmap::kColumns;
    const qreal heightCell =
        (heatmap->height() - gap * (CheckInHeatmap::kRows - 1)) / CheckInHeatmap::kRows;
    const qreal cell =
        qBound<qreal>(CheckInHeatmap::kMinCellSize,
                      std::min({CheckInHeatmap::kMaxCellSize, widthCell, heightCell}),
                      CheckInHeatmap::kMaxCellSize);
    const qreal gridWidth = cell * CheckInHeatmap::kColumns + gap * (CheckInHeatmap::kColumns - 1);
    const qreal gridHeight = cell * CheckInHeatmap::kRows + gap * (CheckInHeatmap::kRows - 1);
    const qreal left = (heatmap->width() - gridWidth) / 2.0;
    const qreal top = (heatmap->height() - gridHeight) / 2.0;
    const int row = index / CheckInHeatmap::kColumns;
    const int column = index % CheckInHeatmap::kColumns;
    return QPoint(qRound(left + column * (cell + gap) + cell / 2.0),
                  qRound(top + row * (cell + gap) + cell / 2.0));
}

// 在“模态对话框上再弹出模态 QMessageBox”时，activeModalWidget() 可能仍返回外层对话框；
// 通过可见顶层窗口查找确认框，测试更稳健。
QMessageBox* visibleMessageBox() {
    for (QWidget* widget : QApplication::topLevelWidgets()) {
        auto* box = qobject_cast<QMessageBox*>(widget);
        if (box != nullptr && box->isVisible()) {
            return box;
        }
    }
    return nullptr;
}

} // namespace

class StudyStreakUiTests final : public QObject {
    Q_OBJECT

private slots:
    void initTestCase();
    void windowFiltersSortsAndSelects();
    void checkInButtonRefreshesAndCancelNeedsConfirmation();
    void streakSortReordersAfterCheckInAndKeepsSelection();
    void layoutFitsAtMinimumWindowSize();
    void habitDialogValidatesAndCollectsInput();
    void newHabitButtonOpensDialogAndSelectsCreatedHabit();
    void editDialogValidationAndPrefill();
    void editHabitViaButtonAndDoubleClickKeepsCheckIns();
    void softDeleteArchivePageRestoresHabitWithHistory();
    void permanentDeleteRequiresConfirmationWithRecordCount();
    void heatmapBackfillCancelAndFutureDatesDisabled();
    void checklistPersistenceAcrossRestarts();
    void rapidCheckInClicksNeverDuplicate();
};

void StudyStreakUiTests::initTestCase() {
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFont appFont(QStringLiteral("Microsoft YaHei UI"));
    appFont.setPointSize(10);
    qApp->setFont(appFont);

    QFile styleFile(QStringLiteral(":/assets/styles.qss"));
    QVERIFY(styleFile.open(QIODevice::ReadOnly | QIODevice::Text));
    qApp->setStyleSheet(QString::fromUtf8(styleFile.readAll()));
}

void StudyStreakUiTests::windowFiltersSortsAndSelects() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    const studystreak::LoadResult loadResult = manager.load();
    QVERIFY2(loadResult.ok(), qPrintable(QString::fromStdString(loadResult.message)));
    const QDate today = localToday();
    QVERIFY(today.isValid());
    QVERIFY(seedHistory(manager, today));

    MainWindow window(manager);
    window.show();
    QTest::qWait(60);

    QCOMPARE(window.minimumWidth(), 900);
    QCOMPARE(window.minimumHeight(), 600);

    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* searchEdit = window.findChild<QLineEdit*>(QStringLiteral("searchEdit"));
    auto* sortCombo = window.findChild<QComboBox*>(QStringLiteral("sortCombo"));
    auto* nameLabel = window.findChild<QLabel*>(QStringLiteral("detailNameLabel"));
    auto* currentCard = window.findChild<StatCard*>(QStringLiteral("currentStatCard"));
    auto* longestCard = window.findChild<StatCard*>(QStringLiteral("longestStatCard"));
    auto* totalCard = window.findChild<StatCard*>(QStringLiteral("totalStatCard"));
    auto* heatmap = window.findChild<CheckInHeatmap*>(QStringLiteral("checkInHeatmap"));
    auto* editButton = window.findChild<QPushButton*>(QStringLiteral("editButton"));
    auto* deleteButton = window.findChild<QPushButton*>(QStringLiteral("deleteButton"));
    QVERIFY(listView != nullptr && searchEdit != nullptr && sortCombo != nullptr);
    QVERIFY(nameLabel != nullptr && currentCard != nullptr && longestCard != nullptr &&
            totalCard != nullptr && heatmap != nullptr);
    QVERIFY(editButton != nullptr && deleteButton != nullptr);

    // 编辑/删除入口已启用（上一轮它们只是禁用的占位按钮）。
    QVERIFY(editButton->isEnabled());
    QVERIFY(deleteButton->isEnabled());
    QVERIFY(editButton->toolTip().contains(QStringLiteral("编辑")));
    QVERIFY(deleteButton->toolTip().contains(QStringLiteral("归档")));

    QAbstractItemModel* proxy = listView->model();
    QVERIFY(proxy != nullptr);
    QVERIFY(qobject_cast<HabitListModel*>(
                qobject_cast<QSortFilterProxyModel*>(proxy)->sourceModel()) != nullptr);

    // 默认排序：创建时间最新优先。id4 是最后创建的；id1..3 同一秒创建时按 id 降序。
    QCOMPARE(proxy->rowCount(), 4);
    QCOMPARE(idsInOrder(proxy), (std::vector<qint64>{4, 3, 2, 1}));
    QCOMPARE(nameLabel->text(), QStringLiteral("Read C++ Primer"));
    QCOMPARE(currentCard->value(), 0);
    QCOMPARE(longestCard->value(), 0);
    QCOMPARE(totalCard->value(), 0);

    // 搜索：实时过滤 + 选中第一条可见习惯，列表与详情同步。
    searchEdit->setText(QStringLiteral("算法"));
    QCoreApplication::processEvents();
    QCOMPARE(proxy->rowCount(), 1);
    QCOMPARE(habitIdAt(proxy, 0), qint64{2});
    QCOMPARE(nameLabel->text(), QStringLiteral("刷算法题"));
    QCOMPARE(currentCard->value(), 3);
    QCOMPARE(longestCard->value(), 3);
    QCOMPARE(totalCard->value(), 3);
    QVERIFY(heatmap->today() == today);

    // 英文搜索不区分大小写。
    searchEdit->setText(QStringLiteral("read c++"));
    QCoreApplication::processEvents();
    QCOMPARE(proxy->rowCount(), 1);
    QCOMPARE(habitIdAt(proxy, 0), qint64{4});
    QCOMPARE(nameLabel->text(), QStringLiteral("Read C++ Primer"));

    // 没有匹配时展示空状态，而不是残留上一项详情。
    searchEdit->setText(QStringLiteral("不存在的关键词"));
    QCoreApplication::processEvents();
    QCOMPARE(proxy->rowCount(), 0);
    auto* emptyTitle = window.findChild<QLabel*>(QStringLiteral("detailEmptyTitle"));
    QVERIFY(emptyTitle != nullptr);
    QCOMPARE(emptyTitle->text(), QStringLiteral("没有找到匹配的习惯"));

    // 清空搜索恢复列表，并自动选中第一条可见习惯。
    searchEdit->clear();
    QCoreApplication::processEvents();
    QCOMPARE(proxy->rowCount(), 4);
    QVERIFY(listView->currentIndex().isValid());
    QCOMPARE(habitIdAt(proxy, 0), qint64{4});
    QCOMPARE(nameLabel->text(), QStringLiteral("Read C++ Primer"));

    // 点击/切换左侧选中项，右侧详情同步刷新。
    const int rowOne = rowForHabit(proxy, 1);
    QVERIFY(rowOne >= 0);
    const QRect rowOneRect = listView->visualRect(proxy->index(rowOne, 0));
    QVERIFY(rowOneRect.isValid());
    QTest::mouseClick(listView->viewport(), Qt::LeftButton, Qt::NoModifier,
                      rowOneRect.center());
    QCoreApplication::processEvents();
    QCOMPARE(nameLabel->text(), QStringLiteral("背单词"));
    QCOMPARE(currentCard->value(), 7);
    QCOMPARE(longestCard->value(), 7);
    QCOMPARE(totalCard->value(), 7);

    // 按当前连续天数降序：id1(7) > id2(3) > id3(0, 完成率更高) > id4(0)。
    sortCombo->setCurrentIndex(1);
    QCoreApplication::processEvents();
    QCOMPARE(idsInOrder(proxy), (std::vector<qint64>{1, 2, 3, 4}));
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});
    QCOMPARE(nameLabel->text(), QStringLiteral("背单词"));

    // 按完成率降序：id1 > id2 > id3 > id4，选中项保持 id1。
    sortCombo->setCurrentIndex(2);
    QCoreApplication::processEvents();
    QCOMPARE(idsInOrder(proxy), (std::vector<qint64>{1, 2, 3, 4}));
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});

    // 切回创建时间：顺序恢复，仍保持选中 id1。
    sortCombo->setCurrentIndex(0);
    QCoreApplication::processEvents();
    QCOMPARE(idsInOrder(proxy), (std::vector<qint64>{4, 3, 2, 1}));
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});
    QCOMPARE(nameLabel->text(), QStringLiteral("背单词"));
}

void StudyStreakUiTests::checkInButtonRefreshesAndCancelNeedsConfirmation() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    const studystreak::LoadResult loadResult = manager.load();
    QVERIFY2(loadResult.ok(), qPrintable(QString::fromStdString(loadResult.message)));

    MainWindow window(manager);
    window.show();
    QTest::qWait(60);

    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* checkInButton = window.findChild<QPushButton*>(QStringLiteral("checkInButton"));
    auto* currentCard = window.findChild<StatCard*>(QStringLiteral("currentStatCard"));
    auto* totalCard = window.findChild<StatCard*>(QStringLiteral("totalStatCard"));
    auto* savedLabel = window.findChild<QLabel*>(QStringLiteral("statusSavedLabel"));
    QVERIFY(listView != nullptr && checkInButton != nullptr && currentCard != nullptr &&
            totalCard != nullptr && savedLabel != nullptr);

    QAbstractItemModel* proxy = listView->model();
    const qint64 habitId =
        listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong();
    QVERIFY(habitId > 0);
    QVERIFY(!manager.findCheckIn(habitId, studystreak::date::todayLocalIso()).has_value());

    QCOMPARE(checkInButton->text(), QStringLiteral("今日打卡"));
    QCOMPARE(checkInButton->property("checkedToday").toBool(), false);
    QCOMPARE(currentCard->value(), 0);
    QCOMPARE(totalCard->value(), 0);
    int row = rowForHabit(proxy, habitId);
    QVERIFY(row >= 0);
    QCOMPARE(proxy->index(row, 0).data(HabitListModel::CurrentStreakRole).toInt(), 0);

    // 第一次点击：新增今日打卡；不手动刷新，列表徽章/详情统计/按钮文字全部自动更新。
    QTest::mouseClick(checkInButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(manager.findCheckIn(habitId, studystreak::date::todayLocalIso()).has_value());
    QCOMPARE(checkInButton->text(), QStringLiteral("取消打卡"));
    QCOMPARE(checkInButton->property("checkedToday").toBool(), true);
    QCOMPARE(currentCard->value(), 1);
    QCOMPARE(totalCard->value(), 1);
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(), habitId);
    row = rowForHabit(proxy, habitId);
    QVERIFY(row >= 0);
    QCOMPARE(proxy->index(row, 0).data(HabitListModel::CurrentStreakRole).toInt(), 1);
    QVERIFY(savedLabel->text().startsWith(QStringLiteral("最后保存：")));
    QVERIFY(!savedLabel->text().contains(QStringLiteral("尚未保存")));

    // 第二次点击必须弹确认框；自动点击“确认取消”后，才真正取消并刷新。
    bool confirmClicked = false;
    QTimer::singleShot(50, [&confirmClicked]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        for (QAbstractButton* button : box->buttons()) {
            if (button->text() == QStringLiteral("确认取消")) {
                confirmClicked = true;
                button->click();
                return;
            }
        }
    });
    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* modal = QApplication::activeModalWidget()) {
            modal->close();
        }
    });
    fallback.start(2000);
    QTest::mouseClick(checkInButton, Qt::LeftButton);
    fallback.stop();
    QVERIFY(confirmClicked);
    QCoreApplication::processEvents();

    QVERIFY(!manager.findCheckIn(habitId, studystreak::date::todayLocalIso()).has_value());
    QCOMPARE(checkInButton->text(), QStringLiteral("今日打卡"));
    QCOMPARE(checkInButton->property("checkedToday").toBool(), false);
    QCOMPARE(currentCard->value(), 0);
    QCOMPARE(totalCard->value(), 0);
    row = rowForHabit(proxy, habitId);
    QVERIFY(row >= 0);
    QCOMPARE(proxy->index(row, 0).data(HabitListModel::CurrentStreakRole).toInt(), 0);
}

void StudyStreakUiTests::layoutFitsAtMinimumWindowSize() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());
    const QDate today = localToday();
    QVERIFY(today.isValid());
    QVERIFY(seedHistory(manager, today));

    MainWindow window(manager);
    window.resize(900, 600);
    window.show();
    QTest::qWait(80);
    QCOMPARE(window.size(), QSize(900, 600));

    auto* topBar = window.findChild<QWidget*>(QStringLiteral("topBar"));
    auto* sidebar = window.findChild<QWidget*>(QStringLiteral("sidebarPanel"));
    auto* detail = window.findChild<QWidget*>(QStringLiteral("detailPanel"));
    auto* contentPage = window.findChild<QWidget*>(QStringLiteral("detailContentPage"));
    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* searchEdit = window.findChild<QLineEdit*>(QStringLiteral("searchEdit"));
    auto* sortCombo = window.findChild<QComboBox*>(QStringLiteral("sortCombo"));
    auto* newHabitButton = window.findChild<QPushButton*>(QStringLiteral("newHabitButton"));
    auto* checkInButton = window.findChild<QPushButton*>(QStringLiteral("checkInButton"));
    auto* editButton = window.findChild<QPushButton*>(QStringLiteral("editButton"));
    auto* deleteButton = window.findChild<QPushButton*>(QStringLiteral("deleteButton"));
    auto* heatmap = window.findChild<CheckInHeatmap*>(QStringLiteral("checkInHeatmap"));
    auto* pathLabel = window.findChild<QLabel*>(QStringLiteral("statusPathLabel"));
    auto* savedLabel = window.findChild<QLabel*>(QStringLiteral("statusSavedLabel"));
    QVERIFY(topBar != nullptr && sidebar != nullptr && detail != nullptr &&
            contentPage != nullptr && listView != nullptr && searchEdit != nullptr &&
            sortCombo != nullptr && newHabitButton != nullptr &&
            checkInButton != nullptr && editButton != nullptr && deleteButton != nullptr &&
            heatmap != nullptr && pathLabel != nullptr && savedLabel != nullptr);
    QVERIFY(pathLabel->text().startsWith(QStringLiteral("数据文件：")));
    QVERIFY(pathLabel->text().contains(QStringLiteral("data.json")));

    // 关键控件在 900×600 下必须真实可见，且完整落在主窗口内。
    const QList<QWidget*> widgets = {topBar, sidebar, detail, listView, searchEdit, sortCombo,
                                     newHabitButton, checkInButton, editButton, deleteButton,
                                     heatmap, savedLabel};
    for (QWidget* widget : widgets) {
        QVERIFY2(widget->isVisible(), qPrintable(widget->objectName()));
        const QRect inWindow(widget->mapTo(&window, QPoint(0, 0)), widget->size());
        QVERIFY2(window.rect().contains(inWindow),
                 qPrintable(widget->objectName() + QStringLiteral(" 超出窗口: ") +
                            QString::number(inWindow.x()) + QStringLiteral(",") +
                            QString::number(inWindow.y()) + QStringLiteral(" ") +
                            QString::number(inWindow.width()) + QStringLiteral("x") +
                            QString::number(inWindow.height())));
        QVERIFY2(widget->width() > 0 && widget->height() > 0,
                 qPrintable(widget->objectName()));
    }

    // 顶部工具栏三个控件不能互相重叠，且都应完整位于工具栏内。
    const QRect topBarRect(topBar->mapTo(&window, QPoint(0, 0)), topBar->size());
    const auto rectInWindow = [&window](QWidget* widget) {
        return QRect(widget->mapTo(&window, QPoint(0, 0)), widget->size());
    };
    QVERIFY(rectInWindow(newHabitButton).right() < rectInWindow(searchEdit).left());
    QVERIFY(rectInWindow(searchEdit).right() < rectInWindow(sortCombo).left());
    QVERIFY(topBarRect.contains(rectInWindow(newHabitButton)));
    QVERIFY(topBarRect.contains(rectInWindow(searchEdit)));
    QVERIFY(topBarRect.contains(rectInWindow(sortCombo)));

    // 详情页内容的最小高度必须能放进 600 高的窗口，否则底部按钮会被裁掉。
    QVERIFY2(contentPage->height() >= contentPage->minimumSizeHint().height(),
             qPrintable(QStringLiteral("content height=%1, minimum=%2")
                            .arg(contentPage->height())
                            .arg(contentPage->minimumSizeHint().height())));
    QVERIFY2(contentPage->width() >= contentPage->minimumSizeHint().width(),
             qPrintable(QStringLiteral("content width=%1, minimum=%2")
                            .arg(contentPage->width())
                            .arg(contentPage->minimumSizeHint().width())));

    // 按钮文字和下拉框文字不应因为宽度不足而被截断。
    QVERIFY(newHabitButton->width() >= newHabitButton->sizeHint().width());
    QVERIFY(checkInButton->width() >= checkInButton->sizeHint().width());
    QVERIFY(sortCombo->width() >= sortCombo->sizeHint().width());
    QVERIFY(editButton->width() >= editButton->sizeHint().width());
    QVERIFY(deleteButton->width() >= deleteButton->sizeHint().width());

    // 热力图 3 行（前两行 30 个统计日 + 最后一行未来日期）在最小宽度下应有可用的绘制区域。
    QVERIFY(heatmap->height() >= CheckInHeatmap::kPreferredHeight);
    QVERIFY(heatmap->width() >= 280);

    auto* archivedButton = window.findChild<QPushButton*>(QStringLiteral("archivedButton"));
    QVERIFY(archivedButton != nullptr);
    QVERIFY(archivedButton->isVisible());
    QVERIFY(window.rect().contains(QRect(archivedButton->mapTo(&window, QPoint(0, 0)),
                                        archivedButton->size())));
}

void StudyStreakUiTests::streakSortReordersAfterCheckInAndKeepsSelection() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());

    MainWindow window(manager);
    window.show();
    QTest::qWait(60);

    auto* sortCombo = window.findChild<QComboBox*>(QStringLiteral("sortCombo"));
    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* checkInButton = window.findChild<QPushButton*>(QStringLiteral("checkInButton"));
    QVERIFY(sortCombo != nullptr && listView != nullptr && checkInButton != nullptr);
    QAbstractItemModel* proxy = listView->model();

    // 三个示例习惯最初都没有打卡：按连续天数降序时以 id 降序作为稳定次级顺序。
    sortCombo->setCurrentIndex(1);
    QCoreApplication::processEvents();
    QCOMPARE(idsInOrder(proxy), (std::vector<qint64>{3, 2, 1}));

    // 选中最小的 id1（当前排最后），为它打卡后它应立即升到第一，选中项仍是 id1。
    const int rowOne = rowForHabit(proxy, 1);
    QVERIFY(rowOne == 2);
    listView->setCurrentIndex(proxy->index(rowOne, 0));
    QCoreApplication::processEvents();
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});

    QTest::mouseClick(checkInButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(manager.findCheckIn(1, studystreak::date::todayLocalIso()).has_value());
    QCOMPARE(idsInOrder(proxy), (std::vector<qint64>{1, 3, 2}));
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});
    QCOMPARE(listView->currentIndex().row(), 0);
    QCOMPARE(proxy->index(0, 0).data(HabitListModel::CurrentStreakRole).toInt(), 1);
}

void StudyStreakUiTests::habitDialogValidatesAndCollectsInput() {
    HabitDialog dialog;
    dialog.show();
    QTest::qWait(30);

    auto* nameEdit = dialog.findChild<QLineEdit*>(QStringLiteral("habitNameEdit"));
    auto* iconCombo = dialog.findChild<QComboBox*>(QStringLiteral("iconCombo"));
    auto* createButton = dialog.findChild<QPushButton*>(QStringLiteral("dialogCreateButton"));
    auto* errorLabel = dialog.findChild<QLabel*>(QStringLiteral("dialogErrorLabel"));
    QVERIFY(nameEdit != nullptr && iconCombo != nullptr && createButton != nullptr &&
            errorLabel != nullptr);

    // 空名称：不关闭对话框，显示行内错误，输入框标记 invalid。
    QTest::mouseClick(createButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(dialog.result() != QDialog::Accepted);
    QVERIFY(errorLabel->isVisible());
    QVERIFY(nameEdit->property("invalid").toBool());
    QVERIFY(!errorLabel->text().isEmpty());

    // 输入后错误提示立即消失；首尾空格会被裁剪。
    nameEdit->setText(QStringLiteral("  每天背单词  "));
    QCoreApplication::processEvents();
    QVERIFY(!errorLabel->isVisible());
    QVERIFY(!nameEdit->property("invalid").toBool());

    iconCombo->setCurrentIndex(1); // 💻 编程
    const QList<QToolButton*> swatches =
        dialog.findChildren<QToolButton*>(QStringLiteral("colorSwatch"));
    QCOMPARE(swatches.size(), 6);
    bool pickedOrange = false;
    for (QToolButton* swatch : swatches) {
        if (swatch->property("colorHex").toString() == QStringLiteral("#F97316")) {
            QTest::mouseClick(swatch, Qt::LeftButton);
            pickedOrange = true;
            break;
        }
    }
    QVERIFY(pickedOrange);
    QCoreApplication::processEvents();

    QTest::mouseClick(createButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(dialog.habitName(), QStringLiteral("每天背单词"));
    QCOMPARE(dialog.habitIcon(), QStringLiteral("💻"));
    QCOMPARE(dialog.habitColor(), QStringLiteral("#F97316"));
}

void StudyStreakUiTests::newHabitButtonOpensDialogAndSelectsCreatedHabit() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    const studystreak::LoadResult loadResult = manager.load();
    QVERIFY2(loadResult.ok(), qPrintable(QString::fromStdString(loadResult.message)));

    MainWindow window(manager);
    window.show();
    QTest::qWait(60);

    auto* newHabitButton = window.findChild<QPushButton*>(QStringLiteral("newHabitButton"));
    auto* searchEdit = window.findChild<QLineEdit*>(QStringLiteral("searchEdit"));
    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* nameLabel = window.findChild<QLabel*>(QStringLiteral("detailNameLabel"));
    QVERIFY(newHabitButton != nullptr && searchEdit != nullptr && listView != nullptr &&
            nameLabel != nullptr);

    // 先让列表进入“搜索无结果”状态：创建成功后应自动清空搜索并选中新习惯。
    searchEdit->setText(QStringLiteral("没有这种习惯"));
    QCoreApplication::processEvents();
    QAbstractItemModel* proxy = listView->model();
    QCOMPARE(proxy->rowCount(), 0);

    bool dialogHandled = false;
    QTimer dialogTimer;
    dialogTimer.setInterval(20);
    QObject::connect(&dialogTimer, &QTimer::timeout, [&]() {
        auto* dialog = qobject_cast<HabitDialog*>(QApplication::activeModalWidget());
        if (dialog == nullptr) {
            return;
        }
        auto* nameEdit = dialog->findChild<QLineEdit*>(QStringLiteral("habitNameEdit"));
        auto* iconCombo = dialog->findChild<QComboBox*>(QStringLiteral("iconCombo"));
        auto* createButton =
            dialog->findChild<QPushButton*>(QStringLiteral("dialogCreateButton"));
        if (nameEdit == nullptr || iconCombo == nullptr || createButton == nullptr) {
            return;
        }
        nameEdit->setText(QStringLiteral("晨间跑步"));
        iconCombo->setCurrentIndex(2); // 🏃 运动
        for (QToolButton* swatch :
             dialog->findChildren<QToolButton*>(QStringLiteral("colorSwatch"))) {
            if (swatch->property("colorHex").toString() == QStringLiteral("#F97316")) {
                QTest::mouseClick(swatch, Qt::LeftButton);
                break;
            }
        }
        dialogHandled = true;
        dialogTimer.stop();
        createButton->click();
    });
    dialogTimer.start();

    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* modal = QApplication::activeModalWidget()) {
            modal->close();
        }
    });
    fallback.start(2000);
    QTest::mouseClick(newHabitButton, Qt::LeftButton);
    fallback.stop();
    dialogTimer.stop();
    QVERIFY(dialogHandled);
    QCoreApplication::processEvents();

    QCOMPARE(searchEdit->text(), QString());
    QCOMPARE(proxy->rowCount(), 4);
    const std::vector<Habit> habits = manager.listHabits(false);
    QCOMPARE(habits.size(), std::size_t{4});
    const Habit created = habits.back();
    QCOMPARE(created.id, qint64{4});
    QCOMPARE(created.name, std::string("晨间跑步"));
    QCOMPARE(created.icon, std::string("🏃"));
    QCOMPARE(created.color, std::string("#F97316"));
    QVERIFY(!created.archived);

    // 新习惯立即可见、被选中，右侧详情自动切换；它没有打卡，统计为 0。
    QVERIFY(listView->currentIndex().isValid());
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             created.id);
    QCOMPARE(nameLabel->text(), QStringLiteral("晨间跑步"));
    auto* currentCard = window.findChild<StatCard*>(QStringLiteral("currentStatCard"));
    QVERIFY(currentCard != nullptr);
    QCOMPARE(currentCard->value(), 0);

    // 新建已经持久化：换一个 DataManager 重新读取，应看到第四个习惯。
    DataManager reopened(directory.filePath());
    QVERIFY(reopened.load().status == studystreak::LoadStatus::Loaded);
    QCOMPARE(reopened.listHabits(false).size(), std::size_t{4});
    const auto reloaded = reopened.habitById(created.id);
    QVERIFY(reloaded.has_value());
    if (reloaded.has_value()) {
        QCOMPARE(reloaded->name, std::string("晨间跑步"));
        QCOMPARE(reloaded->icon, std::string("🏃"));
        QCOMPARE(reloaded->color, std::string("#F97316"));
    }
}

void StudyStreakUiTests::editDialogValidationAndPrefill() {
    Habit original;
    original.id = 1;
    original.name = "背单词";
    original.icon = "📚";
    original.color = "#3B82F6"; // 不在新建默认色板中：编辑模式应追加“当前颜色”并选中
    original.createdAt = "2026-01-01T00:00:00Z";

    HabitDialog dialog;
    dialog.setExistingNames({QStringLiteral("刷算法题"), QStringLiteral(" 每日阅读 ")});
    dialog.setHabitToEdit(original);
    dialog.show();
    QTest::qWait(30);

    QVERIFY(dialog.isEditMode());
    QCOMPARE(dialog.windowTitle(), QStringLiteral("编辑习惯"));
    auto* titleLabel = dialog.findChild<QLabel*>(QStringLiteral("dialogTitle"));
    auto* nameEdit = dialog.findChild<QLineEdit*>(QStringLiteral("habitNameEdit"));
    auto* iconCombo = dialog.findChild<QComboBox*>(QStringLiteral("iconCombo"));
    auto* submitButton = dialog.findChild<QPushButton*>(QStringLiteral("dialogCreateButton"));
    auto* errorLabel = dialog.findChild<QLabel*>(QStringLiteral("dialogErrorLabel"));
    QVERIFY(titleLabel != nullptr && nameEdit != nullptr && iconCombo != nullptr &&
            submitButton != nullptr && errorLabel != nullptr);
    QCOMPARE(titleLabel->text(), QStringLiteral("编辑习惯"));
    QCOMPARE(submitButton->text(), QStringLiteral("保存修改"));

    // 编辑模式回填名称、图标、颜色；色板外的原始颜色必须保留并可被选中。
    QCOMPARE(nameEdit->text(), QStringLiteral("背单词"));
    QCOMPARE(iconCombo->currentData().toString(), QStringLiteral("📚"));
    QCOMPARE(dialog.habitColor(), QStringLiteral("#3B82F6"));
    const QList<QToolButton*> swatches =
        dialog.findChildren<QToolButton*>(QStringLiteral("colorSwatch"));
    QCOMPARE(swatches.size(), 7);
    QToolButton* currentColor = nullptr;
    for (QToolButton* swatch : swatches) {
        if (swatch->property("colorHex").toString() == QStringLiteral("#3B82F6")) {
            currentColor = swatch;
        }
    }
    QVERIFY(currentColor != nullptr);
    QVERIFY(currentColor->isChecked());

    // 空/纯空白：红字错误显示在输入框下方，对话框不关闭。
    nameEdit->setText(QStringLiteral("  \t "));
    QTest::mouseClick(submitButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(dialog.result() != QDialog::Accepted);
    QVERIFY(errorLabel->isVisible());
    QVERIFY(errorLabel->text().contains(QStringLiteral("不能为空")));
    const QPoint errorPos = errorLabel->mapTo(&dialog, QPoint(0, 0));
    const QPoint editPos = nameEdit->mapTo(&dialog, QPoint(0, 0));
    QVERIFY(errorPos.y() >= editPos.y() + nameEdit->height());

    // 已有名称带首尾空白仍视为重名；输入变化时错误提示先消失，提交后重新出现。
    nameEdit->setText(QStringLiteral("　每日阅读  "));
    QCoreApplication::processEvents();
    QVERIFY(!errorLabel->isVisible());
    QTest::mouseClick(submitButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(dialog.result() != QDialog::Accepted);
    QVERIFY(errorLabel->isVisible());
    QVERIFY(errorLabel->text().contains(QStringLiteral("同名")));

    // 21 个 Unicode 字符（中文）应被拒绝，而不能依赖 QLineEdit 悄悄截断。
    QString twentyOne;
    for (int index = 0; index < 21; ++index) {
        twentyOne += QStringLiteral("学");
    }
    nameEdit->setText(twentyOne);
    QCoreApplication::processEvents();
    QTest::mouseClick(submitButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(dialog.result() != QDialog::Accepted);
    QVERIFY(errorLabel->isVisible());
    QVERIFY(errorLabel->text().contains(QStringLiteral("20")));

    // 20 个字符 + 首尾空白可通过；修改图标/颜色后成功 accept。
    const QString twenty = twentyOne.left(20);
    nameEdit->setText(QStringLiteral("  ") + twenty + QStringLiteral("　"));
    QCoreApplication::processEvents();
    QVERIFY(!errorLabel->isVisible());
    iconCombo->setCurrentIndex(1); // 💻 编程
    for (QToolButton* swatch : swatches) {
        if (swatch->property("colorHex").toString() == QStringLiteral("#F97316")) {
            QTest::mouseClick(swatch, Qt::LeftButton);
            break;
        }
    }
    QCoreApplication::processEvents();
    QTest::mouseClick(submitButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(dialog.habitName(), twenty);
    QCOMPARE(dialog.habitIcon(), QStringLiteral("💻"));
    QCOMPARE(dialog.habitColor(), QStringLiteral("#F97316"));
}

void StudyStreakUiTests::editHabitViaButtonAndDoubleClickKeepsCheckIns() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());
    const QDate today = localToday();
    QVERIFY(today.isValid());
    QVERIFY(seedHistory(manager, today));

    const auto beforeOne = manager.habitById(1);
    const auto beforeTwo = manager.habitById(2);
    const auto statsBeforeOne = manager.statsForHabit(1);
    const auto statsBeforeTwo = manager.statsForHabit(2);
    QVERIFY(beforeOne.has_value() && beforeTwo.has_value());
    QVERIFY(statsBeforeOne.has_value() && statsBeforeTwo.has_value());

    MainWindow window(manager);
    window.show();
    QTest::qWait(80);

    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* proxy = listView != nullptr ? listView->model() : nullptr;
    auto* searchEdit = window.findChild<QLineEdit*>(QStringLiteral("searchEdit"));
    auto* editButton = window.findChild<QPushButton*>(QStringLiteral("editButton"));
    auto* nameLabel = window.findChild<QLabel*>(QStringLiteral("detailNameLabel"));
    QVERIFY(listView != nullptr && proxy != nullptr && searchEdit != nullptr &&
            editButton != nullptr && nameLabel != nullptr);

    // 自动化：等待编辑模式 HabitDialog 出现，填写字段并点击“保存修改”。
    bool dialogHandled = false;
    QString pendingName;
    int pendingIconIndex = 0;
    QString pendingColor;
    QTimer dialogTimer;
    dialogTimer.setInterval(20);
    QObject::connect(&dialogTimer, &QTimer::timeout, [&]() {
        auto* dialog = qobject_cast<HabitDialog*>(QApplication::activeModalWidget());
        if (dialog == nullptr || !dialog->isEditMode()) {
            return;
        }
        auto* nameEdit = dialog->findChild<QLineEdit*>(QStringLiteral("habitNameEdit"));
        auto* iconCombo = dialog->findChild<QComboBox*>(QStringLiteral("iconCombo"));
        auto* submitButton = dialog->findChild<QPushButton*>(QStringLiteral("dialogCreateButton"));
        if (nameEdit == nullptr || iconCombo == nullptr || submitButton == nullptr) {
            return;
        }
        nameEdit->setText(pendingName);
        iconCombo->setCurrentIndex(pendingIconIndex);
        for (QToolButton* swatch :
             dialog->findChildren<QToolButton*>(QStringLiteral("colorSwatch"))) {
            if (swatch->property("colorHex").toString() == pendingColor) {
                QTest::mouseClick(swatch, Qt::LeftButton);
                break;
            }
        }
        dialogHandled = true;
        dialogTimer.stop();
        submitButton->click();
    });

    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* modal = QApplication::activeModalWidget()) {
            modal->close();
        }
    });

    // 路径 A：选中 id1 后点击详情页「编辑」按钮，改名/图标/颜色。
    const int rowOne = rowForHabit(proxy, 1);
    QVERIFY(rowOne >= 0);
    QTest::mouseClick(listView->viewport(), Qt::LeftButton, Qt::NoModifier,
                      listView->visualRect(proxy->index(rowOne, 0)).center());
    QCoreApplication::processEvents();
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});

    pendingName = QStringLiteral("英语单词");
    pendingIconIndex = 1; // 💻
    pendingColor = QStringLiteral("#F97316");
    dialogHandled = false;
    dialogTimer.start();
    fallback.start(2000);
    QTest::mouseClick(editButton, Qt::LeftButton);
    fallback.stop();
    dialogTimer.stop();
    QVERIFY(dialogHandled);
    QCoreApplication::processEvents();

    const auto renamedOne = manager.habitById(1);
    QVERIFY(renamedOne.has_value());
    if (renamedOne.has_value()) {
        QCOMPARE(renamedOne->id, qint64{1}); // 主键 / 外键目标不变
        QCOMPARE(renamedOne->name, std::string("英语单词"));
        QCOMPARE(renamedOne->icon, std::string("💻"));
        QCOMPARE(renamedOne->color, std::string("#F97316"));
        QCOMPARE(renamedOne->createdAt, beforeOne->createdAt);
        QVERIFY(!renamedOne->archived);
    }
    QCOMPARE(manager.listCheckIns(1).size(), std::size_t{7});
    for (const CheckInRecord& record : manager.listCheckIns(1)) {
        QCOMPARE(record.habitId, qint64{1}); // 改名后记录仍指向同一习惯
    }
    const auto statsAfterOne = manager.statsForHabit(1);
    QVERIFY(statsAfterOne.has_value());
    if (statsAfterOne.has_value() && statsBeforeOne.has_value()) {
        QCOMPARE(statsAfterOne->currentStreak, statsBeforeOne->currentStreak);
        QCOMPARE(statsAfterOne->longestStreak, statsBeforeOne->longestStreak);
        QCOMPARE(statsAfterOne->totalDays, statsBeforeOne->totalDays);
        QVERIFY(qAbs(statsAfterOne->completionRate - statsBeforeOne->completionRate) < 1e-12);
    }
    QCOMPARE(nameLabel->text(), QStringLiteral("英语单词"));
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{1});
    const int renamedRow = rowForHabit(proxy, 1);
    QVERIFY(renamedRow >= 0);
    QCOMPARE(proxy->index(renamedRow, 0).data(HabitListModel::NameRole).toString(),
             QStringLiteral("英语单词"));

    // 路径 B：只显示 id2 的搜索结果中双击该行；改成不匹配搜索的新名字后应自动清空搜索。
    searchEdit->setText(QStringLiteral("算法"));
    QCoreApplication::processEvents();
    QCOMPARE(proxy->rowCount(), 1);
    QCOMPARE(proxy->index(0, 0).data(HabitListModel::HabitIdRole).toLongLong(), qint64{2});
    pendingName = QStringLiteral("每日练习");
    pendingIconIndex = 3; // 🧘
    pendingColor = QStringLiteral("#0EA5A4");
    dialogHandled = false;
    dialogTimer.start();
    fallback.start(2000);
    const QRect secondRowRect = listView->visualRect(proxy->index(0, 0));
    QVERIFY(secondRowRect.isValid());
    // QWidget 重载只发送一条 DblClick 事件，不足以模拟真实双击的完整按下/释放序列；
    // 用顶层 QWindow 重载并给出 10ms 真实间隔，让平台事件队列生成完整双击。
    QWindow* topLevelWindow = listView->window()->windowHandle();
    QVERIFY(topLevelWindow != nullptr);
    const QPoint doubleClickPos =
        listView->viewport()->mapTo(listView->window(), secondRowRect.center());
    QTest::mouseDClick(topLevelWindow, Qt::LeftButton, Qt::NoModifier, doubleClickPos, 10);
    fallback.stop();
    dialogTimer.stop();
    QVERIFY(dialogHandled);
    QCoreApplication::processEvents();

    QCOMPARE(searchEdit->text(), QString()); // 新名称不再匹配旧搜索词，自动清空保证可见
    QCOMPARE(proxy->rowCount(), 4);
    QVERIFY(rowForHabit(proxy, 2) >= 0);
    const auto renamedTwo = manager.habitById(2);
    QVERIFY(renamedTwo.has_value());
    if (renamedTwo.has_value()) {
        QCOMPARE(renamedTwo->id, qint64{2});
        QCOMPARE(renamedTwo->name, std::string("每日练习"));
        QCOMPARE(renamedTwo->icon, std::string("🧘"));
        QCOMPARE(renamedTwo->color, std::string("#0EA5A4"));
        QCOMPARE(renamedTwo->createdAt, beforeTwo->createdAt);
    }
    QCOMPARE(manager.listCheckIns(2).size(), std::size_t{3});
    for (const CheckInRecord& record : manager.listCheckIns(2)) {
        QCOMPARE(record.habitId, qint64{2});
    }
    const auto statsAfterTwo = manager.statsForHabit(2);
    QVERIFY(statsAfterTwo.has_value());
    if (statsAfterTwo.has_value() && statsBeforeTwo.has_value()) {
        QCOMPARE(statsAfterTwo->currentStreak, statsBeforeTwo->currentStreak);
        QCOMPARE(statsAfterTwo->longestStreak, statsBeforeTwo->longestStreak);
        QCOMPARE(statsAfterTwo->totalDays, statsBeforeTwo->totalDays);
    }
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{2});
    QCOMPARE(nameLabel->text(), QStringLiteral("每日练习"));

    // 重新打开数据文件：名称/图标/颜色已保存，两个习惯的打卡记录仍按原 id 关联。
    DataManager reopened(directory.filePath());
    QVERIFY(reopened.load().ok());
    QCOMPARE(reopened.listHabits(false).size(), std::size_t{4});
    const auto reopenedOne = reopened.habitById(1);
    const auto reopenedTwo = reopened.habitById(2);
    QVERIFY(reopenedOne.has_value() && reopenedTwo.has_value());
    if (reopenedOne.has_value() && reopenedTwo.has_value()) {
        QCOMPARE(reopenedOne->name, std::string("英语单词"));
        QCOMPARE(reopenedTwo->name, std::string("每日练习"));
    }
    QCOMPARE(reopened.listCheckIns(1).size(), std::size_t{7});
    QCOMPARE(reopened.listCheckIns(2).size(), std::size_t{3});
    QCOMPARE(reopened.statsForHabit(1)->totalDays, 7);
    QCOMPARE(reopened.statsForHabit(2)->totalDays, 3);
}

void StudyStreakUiTests::softDeleteArchivePageRestoresHabitWithHistory() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());
    const QDate today = localToday();
    QVERIFY(today.isValid());
    QVERIFY(seedHistory(manager, today));

    MainWindow window(manager);
    window.show();
    QTest::qWait(80);

    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* proxy = listView != nullptr ? listView->model() : nullptr;
    auto* deleteButton = window.findChild<QPushButton*>(QStringLiteral("deleteButton"));
    auto* archivedButton = window.findChild<QPushButton*>(QStringLiteral("archivedButton"));
    auto* nameLabel = window.findChild<QLabel*>(QStringLiteral("detailNameLabel"));
    QVERIFY(listView != nullptr && proxy != nullptr && deleteButton != nullptr &&
            archivedButton != nullptr && nameLabel != nullptr);

    const int rowTwo = rowForHabit(proxy, 2);
    QVERIFY(rowTwo >= 0);
    QTest::mouseClick(listView->viewport(), Qt::LeftButton, Qt::NoModifier,
                      listView->visualRect(proxy->index(rowTwo, 0)).center());
    QCoreApplication::processEvents();
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{2});

    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* modal = QApplication::activeModalWidget()) {
            modal->close();
        }
    });

    // 删除确认框点“取消”：不应改变任何状态。
    bool cancelClicked = false;
    QTimer::singleShot(50, [&cancelClicked]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        for (QAbstractButton* button : box->buttons()) {
            if (button->text() == QStringLiteral("取消")) {
                cancelClicked = true;
                button->click();
                return;
            }
        }
    });
    fallback.start(2000);
    QTest::mouseClick(deleteButton, Qt::LeftButton);
    fallback.stop();
    QVERIFY(cancelClicked);
    QCoreApplication::processEvents();
    QVERIFY(!manager.habitById(2)->archived);
    QCOMPARE(proxy->rowCount(), 4);

    // 再次删除并点确认：软删除（archived=true），主列表移除，但打卡历史保留。
    bool deleteConfirmed = false;
    QTimer::singleShot(50, [&deleteConfirmed]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        for (QAbstractButton* button : box->buttons()) {
            if (button->text() == QStringLiteral("删除")) {
                deleteConfirmed = true;
                button->click();
                return;
            }
        }
    });
    fallback.start(2000);
    QTest::mouseClick(deleteButton, Qt::LeftButton);
    fallback.stop();
    QVERIFY(deleteConfirmed);
    QCoreApplication::processEvents();

    const auto archivedTwo = manager.habitById(2);
    QVERIFY(archivedTwo.has_value() && archivedTwo->archived);
    QCOMPARE(manager.listCheckIns(2).size(), std::size_t{3});
    QCOMPARE(proxy->rowCount(), 3);
    QVERIFY(rowForHabit(proxy, 2) < 0);
    QCOMPARE(archivedButton->text(), QStringLiteral("已归档习惯（1）"));

    // 打开归档页面并点“恢复”；页面重建为空状态后点“关闭”。
    bool archiveDialogSeen = false;
    bool archiveCountOkay = false;
    bool restoreClicked = false;
    bool archiveEmptySeen = false;
    bool closeClicked = false;
    int state = 0;
    QTimer automation;
    automation.setInterval(20);
    QObject::connect(&automation, &QTimer::timeout, [&]() {
        auto* dialog = qobject_cast<ArchivedHabitsDialog*>(QApplication::activeModalWidget());
        if (dialog == nullptr) {
            return;
        }
        archiveDialogSeen = true;
        if (state == 0) {
            archiveCountOkay = dialog->archivedCount() == 1;
            QPushButton* restore = nullptr;
            for (QPushButton* button :
                 dialog->findChildren<QPushButton*>(QStringLiteral("archiveRestoreButton"))) {
                if (button->property("habitId").toLongLong() == 2) {
                    restore = button;
                    break;
                }
            }
            if (restore == nullptr) {
                return;
            }
            state = 1;
            restoreClicked = true;
            QTest::mouseClick(restore, Qt::LeftButton);
        } else if (state == 1) {
            state = 2;
            archiveEmptySeen =
                dialog->archivedCount() == 0 &&
                dialog->findChild<QWidget*>(QStringLiteral("archiveEmptyPage")) != nullptr;
            auto* closeButton =
                dialog->findChild<QPushButton*>(QStringLiteral("archiveCloseButton"));
            if (closeButton != nullptr) {
                closeClicked = true;
                closeButton->click();
            }
        }
    });
    automation.start();
    fallback.start(3000);
    QTest::mouseClick(archivedButton, Qt::LeftButton);
    fallback.stop();
    automation.stop();
    QVERIFY(archiveDialogSeen);
    QVERIFY(archiveCountOkay);
    QVERIFY(restoreClicked);
    QVERIFY(archiveEmptySeen);
    QVERIFY(closeClicked);
    QCoreApplication::processEvents();

    const auto restoredTwo = manager.habitById(2);
    QVERIFY(restoredTwo.has_value() && !restoredTwo->archived);
    QCOMPARE(manager.listCheckIns(2).size(), std::size_t{3});
    QCOMPARE(proxy->rowCount(), 4);
    QVERIFY(rowForHabit(proxy, 2) >= 0);
    QCOMPARE(listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong(),
             qint64{2});
    QCOMPARE(nameLabel->text(), QStringLiteral("刷算法题"));
    QCOMPARE(archivedButton->text(), QStringLiteral("已归档习惯（0）"));
}

void StudyStreakUiTests::permanentDeleteRequiresConfirmationWithRecordCount() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());
    const QDate today = localToday();
    QVERIFY(today.isValid());
    QVERIFY(seedHistory(manager, today));
    QVERIFY(manager.archiveHabit(2));
    QCOMPARE(manager.listCheckIns(2).size(), std::size_t{3});

    MainWindow window(manager);
    window.show();
    QTest::qWait(80);
    auto* archivedButton = window.findChild<QPushButton*>(QStringLiteral("archivedButton"));
    QVERIFY(archivedButton != nullptr);
    QCOMPARE(archivedButton->text(), QStringLiteral("已归档习惯（1）"));

    bool archiveDialogSeen = false;
    bool stillThereBeforeConfirm = false;
    bool confirmTextOkay = false;
    bool confirmClicked = false;
    bool archiveEmptySeen = false;
    bool closeClicked = false;
    int state = 0;
    QTimer confirmAutomation;
    confirmAutomation.setInterval(20);
    QTimer automation;
    automation.setInterval(20);
    // 归档页里的“彻底删除”会打开第二层模态 QMessageBox。不能继续使用正在执行
    // QTest::mouseClick 的那个 QTimer（它要等本轮回调返回才会再次触发），
    // 因此用独立的确认计时器在嵌套事件循环中操作确认框，确认后再恢复归档页计时器。
    QObject::connect(&confirmAutomation, &QTimer::timeout, [&]() {
        auto* box = visibleMessageBox();
        if (box == nullptr) {
            return;
        }
        // 确认框出现时习惯和 3 条记录都还在；确认文案必须明确写出级联删除数量。
        stillThereBeforeConfirm = manager.habitById(2).has_value();
        confirmTextOkay = box->informativeText().contains(
            QStringLiteral("该习惯的 3 条打卡记录将一并删除且无法恢复"));
        QAbstractButton* confirmButton = nullptr;
        for (QAbstractButton* button : box->buttons()) {
            if (button->text() == QStringLiteral("彻底删除")) {
                confirmButton = button;
                break;
            }
        }
        if (confirmButton == nullptr) {
            return;
        }
        confirmClicked = true;
        confirmAutomation.stop();
        confirmButton->click(); // 关闭确认框 -> 彻底删除 -> 归档页重建为空状态
        automation.start();     // 恢复归档页的后续操作
    });
    QObject::connect(&automation, &QTimer::timeout, [&]() {
        QWidget* modal = QApplication::activeModalWidget();
        if (state == 0) {
            auto* dialog = qobject_cast<ArchivedHabitsDialog*>(modal);
            if (dialog == nullptr) {
                return;
            }
            archiveDialogSeen = true;
            QPushButton* deleteButton = nullptr;
            for (QPushButton* button :
                 dialog->findChildren<QPushButton*>(QStringLiteral("archiveDeleteButton"))) {
                if (button->property("habitId").toLongLong() == 2) {
                    deleteButton = button;
                    break;
                }
            }
            if (deleteButton == nullptr) {
                return;
            }
            state = 2;
            automation.stop();
            confirmAutomation.start();
            QTest::mouseClick(deleteButton, Qt::LeftButton); // 进入确认框的嵌套事件循环
            return;
        }
        if (state == 2) {
            auto* dialog = qobject_cast<ArchivedHabitsDialog*>(modal);
            if (dialog == nullptr) {
                return;
            }
            archiveEmptySeen =
                dialog->archivedCount() == 0 &&
                dialog->findChild<QWidget*>(QStringLiteral("archiveEmptyPage")) != nullptr;
            state = 3;
            auto* closeButton =
                dialog->findChild<QPushButton*>(QStringLiteral("archiveCloseButton"));
            if (closeButton != nullptr) {
                closeClicked = true;
                closeButton->click();
            }
        }
    });
    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* box = visibleMessageBox()) {
            box->close();
            return;
        }
        if (auto* modal = QApplication::activeModalWidget()) {
            modal->close();
        }
    });
    automation.start();
    fallback.start(3000);
    QTest::mouseClick(archivedButton, Qt::LeftButton);
    fallback.stop();
    automation.stop();

    QVERIFY(archiveDialogSeen);
    QVERIFY(stillThereBeforeConfirm);
    QVERIFY(confirmTextOkay);
    QVERIFY(confirmClicked);
    QVERIFY(archiveEmptySeen);
    QVERIFY(closeClicked);
    QCoreApplication::processEvents();

    QVERIFY(!manager.habitById(2).has_value());
    QVERIFY(manager.listCheckIns(2).empty());
    QCOMPARE(manager.listHabits(true).size(), std::size_t{3}); // 剩余 id1/id3/id4
    QCOMPARE(manager.listCheckIns(1).size(), std::size_t{7});
    QCOMPARE(manager.listCheckIns(3).size(), std::size_t{2});
    QVERIFY(manager.findCheckIn(1, isoDate(today.addDays(-6))).has_value());
    QCOMPARE(archivedButton->text(), QStringLiteral("已归档习惯（0）"));
}

void StudyStreakUiTests::heatmapBackfillCancelAndFutureDatesDisabled() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());

    MainWindow window(manager);
    window.show();
    QTest::qWait(80);

    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* heatmap = window.findChild<CheckInHeatmap*>(QStringLiteral("checkInHeatmap"));
    auto* currentCard = window.findChild<StatCard*>(QStringLiteral("currentStatCard"));
    auto* longestCard = window.findChild<StatCard*>(QStringLiteral("longestStatCard"));
    auto* totalCard = window.findChild<StatCard*>(QStringLiteral("totalStatCard"));
    auto* completionLabel = window.findChild<QLabel*>(QStringLiteral("completionRateLabel"));
    auto* checkInButton = window.findChild<QPushButton*>(QStringLiteral("checkInButton"));
    QVERIFY(listView != nullptr && heatmap != nullptr && currentCard != nullptr &&
            longestCard != nullptr && totalCard != nullptr && completionLabel != nullptr &&
            checkInButton != nullptr);
    QAbstractItemModel* proxy = listView->model();
    const qint64 habitId =
        listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong();
    QVERIFY(habitId > 0);
    QVERIFY(proxy != nullptr);

    const QDate today = heatmap->today();
    QVERIFY(today.isValid());
    const QDate yesterday = today.addDays(-1);
    const QDate tomorrow = today.addDays(1);
    QCOMPARE(CheckInHeatmap::kDays, 45);
    QCOMPARE(CheckInHeatmap::kWindowDays, 30);
    QCOMPARE(CheckInHeatmap::kFutureDays, 15);
    QCOMPARE(heatmap->dateForIndex(28), yesterday);
    QCOMPARE(heatmap->dateForIndex(29), today);
    QCOMPARE(heatmap->dateForIndex(30), tomorrow);
    QVERIFY(heatmapCellCenter(heatmap, 28).x() > 0);

    QCOMPARE(currentCard->value(), 0);
    QCOMPARE(longestCard->value(), 0);
    QCOMPARE(totalCard->value(), 0);
    QCOMPARE(completionLabel->text(), QStringLiteral("近 30 天完成率 0%"));

    // 点击昨天（未打卡）→ 补打卡；今天仍未打，连续天数按“今天未打不断签”规则为 1。
    const QPoint yesterdayPoint = heatmapCellCenter(heatmap, 28);
    QTest::mouseClick(heatmap, Qt::LeftButton, Qt::NoModifier, yesterdayPoint);
    QCoreApplication::processEvents();
    QVERIFY(manager.findCheckIn(habitId, isoDate(yesterday)).has_value());
    QCOMPARE(manager.checkInDates(habitId).size(), std::size_t{1});
    const auto statsAfterBackfill = manager.statsForHabit(habitId);
    QVERIFY(statsAfterBackfill.has_value());
    if (statsAfterBackfill.has_value()) {
        QCOMPARE(statsAfterBackfill->currentStreak, 1);
        QCOMPARE(statsAfterBackfill->longestStreak, 1);
        QCOMPARE(statsAfterBackfill->totalDays, 1);
        QVERIFY(qAbs(statsAfterBackfill->completionRate - 1.0 / 30.0) < 1e-12);
    }
    QCOMPARE(currentCard->value(), 1);
    QCOMPARE(longestCard->value(), 1);
    QCOMPARE(totalCard->value(), 1);
    QCOMPARE(completionLabel->text(), QStringLiteral("近 30 天完成率 3%"));
    QCOMPARE(checkInButton->text(), QStringLiteral("今日打卡")); // 补的是昨天，今天仍未打卡
    int row = rowForHabit(proxy, habitId);
    QVERIFY(row >= 0);
    QCOMPARE(proxy->index(row, 0).data(HabitListModel::CurrentStreakRole).toInt(), 1);

    // 再点同一天（已打卡）→ 必须二次确认；确认前记录还在，确认后全部统计重新计算为 0。
    bool confirmClicked = false;
    bool stillCheckedBeforeConfirm = false;
    QTimer::singleShot(50, [&confirmClicked, &stillCheckedBeforeConfirm, &manager, habitId,
                             yesterday]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box == nullptr) {
            return;
        }
        stillCheckedBeforeConfirm =
            manager.findCheckIn(habitId, isoDate(yesterday)).has_value();
        for (QAbstractButton* button : box->buttons()) {
            if (button->text() == QStringLiteral("确认取消")) {
                confirmClicked = true;
                button->click();
                return;
            }
        }
    });
    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* modal = QApplication::activeModalWidget()) {
            modal->close();
        }
    });
    fallback.start(2000);
    QTest::mouseClick(heatmap, Qt::LeftButton, Qt::NoModifier,
                      heatmapCellCenter(heatmap, 28));
    fallback.stop();
    QVERIFY(confirmClicked);
    QVERIFY(stillCheckedBeforeConfirm);
    QCoreApplication::processEvents();
    QVERIFY(!manager.findCheckIn(habitId, isoDate(yesterday)).has_value());
    QVERIFY(manager.checkInDates(habitId).empty());
    QCOMPARE(currentCard->value(), 0);
    QCOMPARE(longestCard->value(), 0);
    QCOMPARE(totalCard->value(), 0);
    QCOMPARE(completionLabel->text(), QStringLiteral("近 30 天完成率 0%"));
    row = rowForHabit(proxy, habitId);
    QVERIFY(row >= 0);
    QCOMPARE(proxy->index(row, 0).data(HabitListModel::CurrentStreakRole).toInt(), 0);

    // 未来日期格：悬停有明确的“未来日期不可打卡”提示，点击无响应、不产生记录。
    const QPoint futurePoint = heatmapCellCenter(heatmap, 30);
    QTest::mouseMove(heatmap, futurePoint);
    QCoreApplication::processEvents();
    const QString futureTip = QToolTip::text();
    QVERIFY2(futureTip.contains(QStringLiteral("未来")) &&
                 futureTip.contains(QStringLiteral("不可打卡")),
             qPrintable(futureTip));
    QTest::mouseClick(heatmap, Qt::LeftButton, Qt::NoModifier, futurePoint);
    QCoreApplication::processEvents();
    QVERIFY(!manager.findCheckIn(habitId, isoDate(tomorrow)).has_value());
    QVERIFY(manager.checkInDates(habitId).empty());
    QCOMPARE(currentCard->value(), 0);
    QCOMPARE(totalCard->value(), 0);
    QCOMPARE(completionLabel->text(), QStringLiteral("近 30 天完成率 0%"));
}

void StudyStreakUiTests::checklistPersistenceAcrossRestarts() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    const QDate today = localToday();
    QVERIFY(today.isValid());

    // 1) 首次启动：自动建库、写入示例数据，主窗口立即显示 3 个示例习惯。
    {
        DataManager manager(directory.filePath());
        const studystreak::LoadResult firstLoad = manager.load();
        QVERIFY(firstLoad.ok());
        QVERIFY(firstLoad.status == studystreak::LoadStatus::CreatedSampleData);
        QVERIFY(std::filesystem::exists(directory.filePath()));

        MainWindow window(manager);
        window.show();
        QTest::qWait(60);
        auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
        auto* nameLabel = window.findChild<QLabel*>(QStringLiteral("detailNameLabel"));
        QVERIFY(listView != nullptr && listView->model() != nullptr && nameLabel != nullptr);
        QCOMPARE(listView->model()->rowCount(), 3);
        QCOMPARE(nameLabel->text(), QStringLiteral("每日阅读")); // 默认创建时间排序选中 id3

        // 2) 新增习惯：本块结束后模拟程序关闭。
        const auto added = manager.addHabit("晨跑", "🏃", "#F97316");
        QVERIFY(added.has_value());
        QCOMPARE(added->id, qint64{4});
    }

    // 2) 重启：已新增的习惯仍在，主窗口列表和持久化数据一致。
    {
        DataManager manager(directory.filePath());
        QVERIFY(manager.load().status == studystreak::LoadStatus::Loaded);
        const auto savedHabit = manager.habitById(4);
        QVERIFY(savedHabit.has_value());
        if (savedHabit.has_value()) {
            QCOMPARE(savedHabit->name, std::string("晨跑"));
            QCOMPARE(savedHabit->icon, std::string("🏃"));
            QCOMPARE(savedHabit->color, std::string("#F97316"));
        }

        MainWindow window(manager);
        window.show();
        QTest::qWait(60);
        auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
        QVERIFY(listView != nullptr && listView->model() != nullptr);
        QAbstractItemModel* proxy = listView->model();
        QCOMPARE(proxy->rowCount(), 4);
        QVERIFY(rowForHabit(proxy, 4) >= 0);

        // 3) 打卡后重启：今天未打但昨天、前日均已打卡 → 当前连续应为 2（今天未打不算断签）。
        QVERIFY(manager.addCheckIn(1, isoDate(today.addDays(-2))));
        QVERIFY(manager.addCheckIn(1, isoDate(today.addDays(-1))));
    }

    // 3) 重启后验证“保留中的连续天数”；随后补今天打卡，并构造断签与跨月历史。
    {
        DataManager manager(directory.filePath());
        QVERIFY(manager.load().ok());
        const auto twoDayStreak = manager.statsForHabit(1);
        QVERIFY(twoDayStreak.has_value());
        QCOMPARE(twoDayStreak->currentStreak, 2);
        QCOMPARE(twoDayStreak->longestStreak, 2);
        QCOMPARE(twoDayStreak->totalDays, 2);

        QVERIFY(manager.addCheckIn(1, isoDate(today)));
        // 4) 断签一天：昨天（今天-1）缺失，之前连续打了今天-4、-3、-2，今天重新打卡；
        //    当前连续必须从 1 重新开始，历史最长仍是 3。
        QVERIFY(manager.addCheckIn(2, isoDate(today.addDays(-4))));
        QVERIFY(manager.addCheckIn(2, isoDate(today.addDays(-3))));
        QVERIFY(manager.addCheckIn(2, isoDate(today.addDays(-2))));
        QVERIFY(manager.addCheckIn(2, isoDate(today)));
        // 5) 跨月连续：1 月 31 日 + 2 月 1 日，历史最长连续应为 2。
        QVERIFY(manager.addCheckIn(3, "2000-01-31"));
        QVERIFY(manager.addCheckIn(3, "2000-02-01"));
    }

    // 3/4/5) 再一次重启，验证以上打卡都已落盘且重新计算的统计仍正确。
    {
        DataManager manager(directory.filePath());
        QVERIFY(manager.load().ok());
        const auto continued = manager.statsForHabit(1);
        QVERIFY(continued.has_value());
        QCOMPARE(continued->currentStreak, 3);
        QCOMPARE(continued->longestStreak, 3);
        QCOMPARE(continued->totalDays, 3);

        const auto restarted = manager.statsForHabit(2);
        QVERIFY(restarted.has_value());
        QCOMPARE(restarted->currentStreak, 1);
        QCOMPARE(restarted->longestStreak, 3);
        QCOMPARE(restarted->totalDays, 4);

        const auto crossMonth = manager.statsForHabit(3);
        QVERIFY(crossMonth.has_value());
        QCOMPARE(crossMonth->longestStreak, 2);
        QCOMPARE(crossMonth->totalDays, 2);
        const std::vector<std::string> crossMonthDates = {"2000-01-31", "2000-02-01"};
        QCOMPARE(studystreak::calcCurrentStreak(crossMonthDates, "2000-02-01"), 2);

        // 6) 软删除后重启：主列表不再显示该习惯，但历史打卡仍保留。
        QVERIFY(manager.archiveHabit(2));
    }

    // 6) 重启后主窗口不再出现已删除（归档）的习惯；归档入口计数正确，历史仍在。
    {
        DataManager manager(directory.filePath());
        QVERIFY(manager.load().ok());
        QCOMPARE(manager.listHabits(false).size(), std::size_t{3}); // id1、id3、id4
        QVERIFY(manager.habitById(2).has_value() && manager.habitById(2)->archived);
        QCOMPARE(manager.listCheckIns(2).size(), std::size_t{4});

        MainWindow window(manager);
        window.show();
        QTest::qWait(60);
        auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
        auto* archivedButton = window.findChild<QPushButton*>(QStringLiteral("archivedButton"));
        QVERIFY(listView != nullptr && listView->model() != nullptr && archivedButton != nullptr);
        QAbstractItemModel* proxy = listView->model();
        QCOMPARE(proxy->rowCount(), 3);
        QVERIFY(rowForHabit(proxy, 2) < 0);
        QVERIFY(rowForHabit(proxy, 1) >= 0 && rowForHabit(proxy, 4) >= 0);
        QCOMPARE(archivedButton->text(), QStringLiteral("已归档习惯（1）"));
    }
}

void StudyStreakUiTests::rapidCheckInClicksNeverDuplicate() {
    UiTempDir directory;
    QVERIFY(directory.valid());
    DataManager manager(directory.filePath());
    QVERIFY(manager.load().ok());

    MainWindow window(manager);
    window.show();
    QTest::qWait(80);

    auto* listView = window.findChild<QListView*>(QStringLiteral("habitListView"));
    auto* checkInButton = window.findChild<QPushButton*>(QStringLiteral("checkInButton"));
    auto* currentCard = window.findChild<StatCard*>(QStringLiteral("currentStatCard"));
    auto* totalCard = window.findChild<StatCard*>(QStringLiteral("totalStatCard"));
    QVERIFY(listView != nullptr && listView->model() != nullptr && checkInButton != nullptr &&
            currentCard != nullptr && totalCard != nullptr);

    QAbstractItemModel* proxy = listView->model();
    const qint64 habitId =
        listView->currentIndex().data(HabitListModel::HabitIdRole).toLongLong();
    QVERIFY(habitId > 0);
    const std::string todayIso = studystreak::date::todayLocalIso();
    QVERIFY(!manager.findCheckIn(habitId, todayIso).has_value());

    // 第一次点击完成打卡；之后按钮已变为“取消打卡”，后续快速点击会弹取消确认。
    // 测试自动点“再想想”，10 次点击全部执行完后应仍只有一条今天的打卡记录。
    int cancelConfirmations = 0;
    QTimer responder;
    responder.setInterval(20);
    QObject::connect(&responder, &QTimer::timeout, [&cancelConfirmations]() {
        auto* box = visibleMessageBox();
        if (box == nullptr) {
            return;
        }
        for (QAbstractButton* button : box->buttons()) {
            if (button->text() == QStringLiteral("再想想")) {
                ++cancelConfirmations;
                button->click();
                return;
            }
        }
        box->close(); // 防止出现意外弹窗时卡死测试
    });

    QTimer fallback;
    fallback.setSingleShot(true);
    QObject::connect(&fallback, &QTimer::timeout, []() {
        if (auto* box = visibleMessageBox()) {
            box->close();
        }
    });
    responder.start();
    fallback.start(5000);
    for (int click = 0; click < 10; ++click) {
        QTest::mouseClick(checkInButton, Qt::LeftButton);
        QCoreApplication::processEvents();
    }
    fallback.stop();
    responder.stop();

    QVERIFY(cancelConfirmations >= 1);
    QVERIFY(manager.findCheckIn(habitId, todayIso).has_value());
    QCOMPARE(manager.listCheckIns(habitId).size(), std::size_t{1});
    QCOMPARE(manager.checkInDates(habitId).size(), std::size_t{1});
    QCOMPARE(checkInButton->text(), QStringLiteral("取消打卡"));
    QCOMPARE(currentCard->value(), 1);
    QCOMPARE(totalCard->value(), 1);
    const int row = rowForHabit(proxy, habitId);
    QVERIFY(row >= 0);
    QCOMPARE(proxy->index(row, 0).data(HabitListModel::CurrentStreakRole).toInt(), 1);

    // 重启后也仍然只有一条，说明去重不是内存中的临时状态。
    DataManager reopened(directory.filePath());
    QVERIFY(reopened.load().ok());
    QCOMPARE(reopened.listCheckIns(habitId).size(), std::size_t{1});
    QVERIFY(reopened.findCheckIn(habitId, todayIso).has_value());
}

QTEST_MAIN(StudyStreakUiTests)
#include "test_ui.moc"

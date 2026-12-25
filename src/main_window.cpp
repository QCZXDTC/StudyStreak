#include "main_window.h"

#include "archived_habits_dialog.h"
#include "data_manager.h"
#include "date_utils.h"
#include "habit_detail_widget.h"
#include "habit_dialog.h"
#include "habit_item_delegate.h"
#include "habit_list_model.h"
#include "validator.h"
#include "view_utils.h"

#include <QAbstractItemView>
#include <QComboBox>
#include <QDate>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStringList>
#include <QStyle>
#include <QVBoxLayout>

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace studystreak::ui {
namespace {

QString nativePathString(const std::filesystem::path& path) {
#if defined(_WIN32)
    return QDir::toNativeSeparators(QString::fromStdWString(path.wstring()));
#else
    return QDir::toNativeSeparators(QString::fromStdString(path.string()));
#endif
}

QStringList existingHabitNames(const studystreak::DataManager& manager,
                               qint64 excludeHabitId = 0) {
    QStringList names;
    // 含已归档习惯：同一用户范围内不允许重名，避免恢复后与现有习惯冲突。
    for (const studystreak::Habit& habit : manager.listHabits(true)) {
        if (habit.id != excludeHabitId) {
            names.append(qstr(habit.name));
        }
    }
    return names;
}

} // namespace

MainWindow::MainWindow(studystreak::DataManager& dataManager, QWidget* parent)
    : QMainWindow(parent), dataManager_(dataManager) {
    setupUi();
    setupModelsAndConnections();
    refreshAll();
}

void MainWindow::setupUi() {
    setWindowTitle(QStringLiteral("StudyStreak · 学习打卡"));
    setMinimumSize(900, 600);
    resize(1180, 760);

    auto* rootWidget = new QWidget(this);
    rootWidget->setObjectName(QStringLiteral("appRoot"));
    rootWidget->setAttribute(Qt::WA_StyledBackground, true);
    setCentralWidget(rootWidget);

    auto* rootLayout = new QVBoxLayout(rootWidget);
    rootLayout->setContentsMargins(22, 16, 22, 8);
    rootLayout->setSpacing(12);
    rootLayout->addWidget(buildTopBar());

    auto* bodyLayout = new QHBoxLayout;
    bodyLayout->setSpacing(16);
    bodyLayout->addWidget(buildSidebar(), 0);

    detailWidget_ = new HabitDetailWidget;
    bodyLayout->addWidget(detailWidget_, 1);
    rootLayout->addLayout(bodyLayout, 1);

    buildStatusBar();
    refreshStatusBar();
}

QWidget* MainWindow::buildTopBar() {
    auto* topBar = new QFrame;
    topBar->setObjectName(QStringLiteral("topBar"));
    topBar->setFixedHeight(66);
    topBar->setAttribute(Qt::WA_StyledBackground, true);

    auto* layout = new QHBoxLayout(topBar);
    layout->setContentsMargins(22, 0, 18, 0);
    layout->setSpacing(10);

    auto* titleBlock = new QWidget(topBar);
    titleBlock->setObjectName(QStringLiteral("titleBlock"));
    titleBlock->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    auto* titleColumn = new QVBoxLayout(titleBlock);
    titleColumn->setContentsMargins(0, 0, 0, 0);
    titleColumn->setSpacing(0);

    auto* appTitle = new QLabel(QStringLiteral("StudyStreak"));
    appTitle->setObjectName(QStringLiteral("appTitle"));
    titleColumn->addWidget(appTitle);

    auto* appSubtitle = new QLabel(QStringLiteral("学习打卡 · 习惯追踪"));
    appSubtitle->setObjectName(QStringLiteral("appSubtitle"));
    titleColumn->addWidget(appSubtitle);

    layout->addWidget(titleBlock, 0, Qt::AlignVCenter);
    layout->addStretch(1);

    newHabitButton_ = new QPushButton(QStringLiteral("+ 新建习惯"));
    newHabitButton_->setObjectName(QStringLiteral("newHabitButton"));
    newHabitButton_->setCursor(Qt::PointingHandCursor);
    newHabitButton_->setFixedHeight(38);
    newHabitButton_->setMinimumWidth(126);
    newHabitButton_->setAccessibleName(QStringLiteral("新建习惯"));
    newHabitButton_->setToolTip(QStringLiteral("创建一个新的习惯"));
    layout->addWidget(newHabitButton_);

    searchEdit_ = new QLineEdit;
    searchEdit_->setObjectName(QStringLiteral("searchEdit"));
    searchEdit_->setPlaceholderText(QStringLiteral("搜索习惯名称…"));
    searchEdit_->setClearButtonEnabled(true);
    searchEdit_->setFixedWidth(220);
    searchEdit_->setFixedHeight(38);
    searchEdit_->setMaxLength(50);
    searchEdit_->setAccessibleName(QStringLiteral("搜索习惯"));
    searchEdit_->setToolTip(QStringLiteral("按名称实时过滤习惯"));
    layout->addWidget(searchEdit_);

    sortCombo_ = new QComboBox;
    sortCombo_->setObjectName(QStringLiteral("sortCombo"));
    sortCombo_->setFixedWidth(158);
    sortCombo_->setFixedHeight(38);
    sortCombo_->setCursor(Qt::PointingHandCursor);
    sortCombo_->setAccessibleName(QStringLiteral("排序方式"));
    sortCombo_->setToolTip(QStringLiteral("切换列表排序依据"));
    sortCombo_->addItem(QStringLiteral("创建时间 · 最新"),
                        static_cast<int>(HabitFilterProxyModel::SortKey::CreatedAt));
    sortCombo_->addItem(QStringLiteral("连续天数 · 最多"),
                        static_cast<int>(HabitFilterProxyModel::SortKey::CurrentStreak));
    sortCombo_->addItem(QStringLiteral("完成率 · 最高"),
                        static_cast<int>(HabitFilterProxyModel::SortKey::CompletionRate));
    layout->addWidget(sortCombo_);

    setTabOrder(newHabitButton_, searchEdit_);
    setTabOrder(searchEdit_, sortCombo_);
    return topBar;
}

QWidget* MainWindow::buildSidebar() {
    auto* panel = new QFrame;
    panel->setObjectName(QStringLiteral("sidebarPanel"));
    panel->setAttribute(Qt::WA_StyledBackground, true);
    panel->setMinimumWidth(294);
    panel->setMaximumWidth(340);
    panel->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(16, 16, 16, 12);
    layout->setSpacing(10);

    auto* headerLayout = new QHBoxLayout;
    headerLayout->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("我的习惯"));
    title->setObjectName(QStringLiteral("sidebarTitle"));
    headerLayout->addWidget(title);
    headerLayout->addStretch(1);
    habitCountLabel_ = new QLabel(QStringLiteral("0 个"));
    habitCountLabel_->setObjectName(QStringLiteral("habitCountLabel"));
    headerLayout->addWidget(habitCountLabel_);
    layout->addLayout(headerLayout);

    listView_ = new QListView;
    listView_->setObjectName(QStringLiteral("habitListView"));
    listView_->setAccessibleName(QStringLiteral("习惯列表"));
    listView_->setSelectionMode(QAbstractItemView::SingleSelection);
    listView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    listView_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    listView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    listView_->setSpacing(4);
    listView_->setUniformItemSizes(true);
    listView_->setMouseTracking(true);
    listView_->viewport()->setAttribute(Qt::WA_Hover, true);
    listView_->setFrameShape(QFrame::NoFrame);
    listView_->setItemDelegate(new HabitItemDelegate(this));
    listView_->setMinimumHeight(0);

    listEmptyPage_ = new QWidget;
    listEmptyPage_->setObjectName(QStringLiteral("listEmptyPage"));
    auto* emptyLayout = new QVBoxLayout(listEmptyPage_);
    emptyLayout->setContentsMargins(12, 12, 12, 12);
    emptyLayout->setSpacing(6);
    emptyLayout->addStretch(1);

    listEmptyIcon_ = new QLabel;
    listEmptyIcon_->setObjectName(QStringLiteral("listEmptyIcon"));
    listEmptyIcon_->setAlignment(Qt::AlignCenter);
    QFont listEmojiFont(QStringLiteral("Segoe UI Emoji"));
    listEmojiFont.setPixelSize(34);
    listEmptyIcon_->setFont(listEmojiFont);
    emptyLayout->addWidget(listEmptyIcon_);

    listEmptyTitle_ = new QLabel;
    listEmptyTitle_->setObjectName(QStringLiteral("listEmptyTitle"));
    listEmptyTitle_->setAlignment(Qt::AlignCenter);
    listEmptyTitle_->setWordWrap(true);
    emptyLayout->addWidget(listEmptyTitle_);

    listEmptyDescription_ = new QLabel;
    listEmptyDescription_->setObjectName(QStringLiteral("listEmptyDesc"));
    listEmptyDescription_->setAlignment(Qt::AlignCenter);
    listEmptyDescription_->setWordWrap(true);
    emptyLayout->addWidget(listEmptyDescription_);
    emptyLayout->addStretch(1);

    sidebarStack_ = new QStackedWidget;
    sidebarStack_->setObjectName(QStringLiteral("sidebarStack"));
    sidebarStack_->addWidget(listView_);
    sidebarStack_->addWidget(listEmptyPage_);
    layout->addWidget(sidebarStack_, 1);

    archivedButton_ = new QPushButton(QStringLiteral("已归档习惯（0）"));
    archivedButton_->setObjectName(QStringLiteral("archivedButton"));
    archivedButton_->setCursor(Qt::PointingHandCursor);
    archivedButton_->setFixedHeight(34);
    archivedButton_->setAccessibleName(QStringLiteral("查看已归档习惯"));
    archivedButton_->setToolTip(QStringLiteral("查看、恢复或彻底删除已归档的习惯"));
    layout->addWidget(archivedButton_);

    return panel;
}

void MainWindow::buildStatusBar() {
    auto* bar = new QStatusBar(this);
    bar->setObjectName(QStringLiteral("appStatusBar"));
    bar->setSizeGripEnabled(false);
    bar->setFixedHeight(30);
    setStatusBar(bar);

    auto* content = new QWidget(bar);
    content->setObjectName(QStringLiteral("statusContent"));
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(14, 0, 14, 0);
    layout->setSpacing(12);

    dataPathLabel_ = new QLabel;
    dataPathLabel_->setObjectName(QStringLiteral("statusPathLabel"));
    dataPathLabel_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    dataPathLabel_->setMinimumWidth(0);
    dataPathLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    dataPathLabel_->installEventFilter(this);
    layout->addWidget(dataPathLabel_, 1);

    lastSavedLabel_ = new QLabel;
    lastSavedLabel_->setObjectName(QStringLiteral("statusSavedLabel"));
    lastSavedLabel_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    layout->addWidget(lastSavedLabel_, 0);

    bar->addWidget(content, 1);
}

void MainWindow::setupModelsAndConnections() {
    listModel_ = new HabitListModel(dataManager_, this);
    proxyModel_ = new HabitFilterProxyModel(this);
    proxyModel_->setSourceModel(listModel_);
    listView_->setModel(proxyModel_);

    connect(newHabitButton_, &QPushButton::clicked, this, &MainWindow::onNewHabitClicked);
    connect(searchEdit_, &QLineEdit::textChanged, this, &MainWindow::onSearchTextChanged);
    connect(sortCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            &MainWindow::onSortChanged);
    connect(listView_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            &MainWindow::onCurrentChanged);
    connect(detailWidget_, &HabitDetailWidget::checkInTodayRequested, this,
            &MainWindow::onCheckInTodayRequested);
    connect(detailWidget_, &HabitDetailWidget::undoTodayRequested, this,
            &MainWindow::onUndoTodayRequested);
    connect(detailWidget_, &HabitDetailWidget::editRequested, this,
            &MainWindow::onEditHabitRequested);
    connect(detailWidget_, &HabitDetailWidget::deleteRequested, this,
            &MainWindow::onDeleteHabitRequested);
    connect(detailWidget_, &HabitDetailWidget::backfillDateClicked, this,
            &MainWindow::onBackfillDateClicked);
    connect(listView_, &QAbstractItemView::doubleClicked, this,
            &MainWindow::onHabitDoubleClicked);
    connect(archivedButton_, &QPushButton::clicked, this,
            &MainWindow::onArchivedButtonClicked);

    setTabOrder(sortCombo_, listView_);
    proxyModel_->sortByKey(HabitFilterProxyModel::SortKey::CreatedAt);
}

qint64 MainWindow::currentHabitId() const {
    if (listView_ == nullptr || listView_->selectionModel() == nullptr) {
        return 0;
    }
    const QModelIndex current = listView_->selectionModel()->currentIndex();
    return current.isValid() ? current.data(HabitListModel::HabitIdRole).toLongLong() : 0;
}

QModelIndex MainWindow::proxyIndexForHabit(qint64 habitId) const {
    if (habitId <= 0) {
        return {};
    }
    for (int row = 0; row < proxyModel_->rowCount(); ++row) {
        const QModelIndex index = proxyModel_->index(row, 0);
        if (index.data(HabitListModel::HabitIdRole).toLongLong() == habitId) {
            return index;
        }
    }
    return {};
}

void MainWindow::refreshAll(qint64 preferredHabitId) {
    const qint64 wanted =
        preferredHabitId > 0 ? preferredHabitId
                             : (selectedHabitId_ > 0 ? selectedHabitId_ : currentHabitId());

    {
        const QSignalBlocker blocker(listView_->selectionModel());
        listModel_->refresh();
    }

    syncSelectionAndDetail(wanted);
    refreshStatusBar();
    updateArchivedButton();
}

void MainWindow::syncSelectionAndDetail(qint64 preferredHabitId) {
    const bool searching = !searchEdit_->text().trimmed().isEmpty();

    if (proxyModel_->rowCount() == 0) {
        selectedHabitId_ = 0;

        QString iconGlyph;
        QString title;
        QString description;
        if (searching) {
            iconGlyph = QStringLiteral("🔍");
            title = QStringLiteral("没有找到匹配的习惯");
            description = QStringLiteral("换个关键词试试，或清空搜索查看全部习惯。");
        } else {
            iconGlyph = QStringLiteral("🌱");
            title = QStringLiteral("还没有习惯");
            description = QStringLiteral("点击右上角的「+ 新建习惯」，开始你的第一个打卡计划。");
        }

        listEmptyIcon_->setText(iconGlyph);
        listEmptyTitle_->setText(title);
        listEmptyDescription_->setText(description);
        sidebarStack_->setCurrentWidget(listEmptyPage_);
        detailWidget_->showEmptyState(iconGlyph, title, description);
        updateHabitCount();
        return;
    }

    sidebarStack_->setCurrentWidget(listView_);
    QModelIndex target = proxyIndexForHabit(preferredHabitId);
    if (!target.isValid()) {
        target = proxyModel_->index(0, 0); // 选中项被过滤掉时，选第一条可见习惯
    }

    {
        const QSignalBlocker blocker(listView_->selectionModel());
        listView_->selectionModel()->setCurrentIndex(target,
                                                     QItemSelectionModel::ClearAndSelect);
    }
    listView_->scrollTo(target, QAbstractItemView::EnsureVisible);

    selectedHabitId_ = target.data(HabitListModel::HabitIdRole).toLongLong();
    refreshDetail(selectedHabitId_);
    updateHabitCount();
}

void MainWindow::refreshDetail(qint64 habitId) {
    const std::optional<studystreak::Habit> habit = dataManager_.habitById(habitId);
    if (!habit.has_value()) {
        return;
    }

    const studystreak::HabitStats stats =
        dataManager_.statsForHabit(habitId).value_or(studystreak::HabitStats{});

    const std::string todayIso = studystreak::date::todayLocalIso();
    const QDate today = QDate::fromString(qstr(todayIso), Qt::ISODate);
    const bool checkedToday =
        !todayIso.empty() && dataManager_.findCheckIn(habitId, todayIso).has_value();

    QSet<QDate> checkedDates;
    const std::vector<studystreak::CheckInRecord> records =
        dataManager_.listCheckIns(habitId);
    for (const studystreak::CheckInRecord& record : records) {
        const QDate date = QDate::fromString(qstr(record.date), Qt::ISODate);
        if (date.isValid()) {
            checkedDates.insert(date);
        }
    }

    detailWidget_->setHabit(*habit, stats, checkedDates, today, checkedToday);
}

void MainWindow::updateHabitCount() {
    const int total = listModel_->rowCount();
    const int shown = proxyModel_->rowCount();
    if (total == 0) {
        habitCountLabel_->setText(QStringLiteral("0 个"));
    } else if (shown != total) {
        habitCountLabel_->setText(
            QStringLiteral("显示 %1 / %2 个").arg(shown).arg(total));
    } else {
        habitCountLabel_->setText(QStringLiteral("%1 个进行中").arg(total));
    }
}

void MainWindow::refreshStatusBar() {
    const QString nativePath = nativePathString(dataManager_.dataFilePath());
    statusPathFullText_ = QStringLiteral("数据文件：") + nativePath;
    dataPathLabel_->setToolTip(nativePath);
    dataPathLabel_->setAccessibleName(statusPathFullText_);
    updateStatusPathElision();

    const QFileInfo fileInfo(nativePath);
    if (fileInfo.exists()) {
        lastSavedLabel_->setText(
            QStringLiteral("最后保存：") +
            fileInfo.lastModified().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    } else {
        lastSavedLabel_->setText(QStringLiteral("最后保存：尚未保存"));
    }
}

void MainWindow::updateStatusPathElision() {
    if (dataPathLabel_ == nullptr || statusPathFullText_.isEmpty()) {
        return;
    }
    const int availableWidth = dataPathLabel_->width();
    if (availableWidth <= 0) {
        dataPathLabel_->setText(statusPathFullText_);
        return;
    }
    dataPathLabel_->setText(dataPathLabel_->fontMetrics().elidedText(
        statusPathFullText_, Qt::ElideMiddle, availableWidth));
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    updateStatusPathElision();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    if (watched == dataPathLabel_ && event->type() == QEvent::Resize) {
        // 状态栏在初次布局时宽度会多次变化；每次标签宽度变化后重新按实际宽度省略中间路径。
        updateStatusPathElision();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::onCurrentChanged(const QModelIndex& current, const QModelIndex& /*previous*/) {
    if (!current.isValid()) {
        return;
    }
    selectedHabitId_ = current.data(HabitListModel::HabitIdRole).toLongLong();
    refreshDetail(selectedHabitId_);
}

void MainWindow::onSearchTextChanged(const QString& text) {
    const qint64 wanted = selectedHabitId_ > 0 ? selectedHabitId_ : currentHabitId();
    {
        const QSignalBlocker blocker(listView_->selectionModel());
        proxyModel_->setFilterText(text);
    }
    syncSelectionAndDetail(wanted);
}

void MainWindow::onSortChanged(int /*index*/) {
    const qint64 wanted = selectedHabitId_;
    {
        const QSignalBlocker blocker(listView_->selectionModel());
        proxyModel_->sortByKey(
            static_cast<HabitFilterProxyModel::SortKey>(sortCombo_->currentData().toInt()));
    }
    syncSelectionAndDetail(wanted);
}

void MainWindow::onNewHabitClicked() {
    HabitDialog dialog(this);
    dialog.setExistingNames(existingHabitNames(dataManager_));
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const std::optional<studystreak::Habit> created = dataManager_.addHabit(
        utf8(dialog.habitName()), utf8(dialog.habitIcon()), utf8(dialog.habitColor()));
    if (!created.has_value()) {
        QMessageBox::warning(this, QStringLiteral("新建失败"),
                             qstr(dataManager_.lastError()));
        return;
    }

    // 新习惯的名称未必匹配当前搜索词；清空搜索，确保刚创建的习惯立即可见并被选中。
    if (!searchEdit_->text().isEmpty()) {
        searchEdit_->clear();
    }
    refreshAll(created->id);
}

void MainWindow::onCheckInTodayRequested() {
    const qint64 habitId = selectedHabitId_;
    if (habitId <= 0) {
        return;
    }

    const std::string today = studystreak::date::todayLocalIso();
    const bool success = dataManager_.addCheckIn(habitId, today);
    if (!success) {
        QMessageBox::warning(this, QStringLiteral("打卡失败"),
                             qstr(dataManager_.lastError()));
    }
    // 无论成功还是失败都重新读取：成功时立即刷新徽章/卡片/按钮，失败时校正界面。
    refreshAll(habitId);
}

void MainWindow::onUndoTodayRequested() {
    const qint64 habitId = selectedHabitId_;
    if (habitId <= 0) {
        return;
    }

    const std::string today = studystreak::date::todayLocalIso();
    const bool success = dataManager_.removeCheckIn(habitId, today);
    if (!success) {
        QMessageBox::warning(this, QStringLiteral("取消打卡失败"),
                             qstr(dataManager_.lastError()));
    }
    refreshAll(habitId);
}

void MainWindow::onEditHabitRequested() {
    editHabit(selectedHabitId_);
}

void MainWindow::onHabitDoubleClicked(const QModelIndex& index) {
    if (!index.isValid()) {
        return;
    }
    editHabit(index.data(HabitListModel::HabitIdRole).toLongLong());
}

void MainWindow::editHabit(qint64 habitId) {
    if (habitId <= 0) {
        return;
    }
    const std::optional<studystreak::Habit> habit = dataManager_.habitById(habitId);
    if (!habit.has_value() || habit->archived) {
        return;
    }

    HabitDialog dialog(this);
    // 校验重名时排除自身；已归档习惯的名称同样占用，避免恢复后重名。
    dialog.setExistingNames(existingHabitNames(dataManager_, habitId));
    dialog.setHabitToEdit(*habit);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const std::optional<studystreak::Habit> updated = dataManager_.updateHabit(
        habitId, utf8(dialog.habitName()), utf8(dialog.habitIcon()),
        utf8(dialog.habitColor()));
    if (!updated.has_value()) {
        QMessageBox::warning(this, QStringLiteral("保存失败"),
                             qstr(dataManager_.lastError()));
        return;
    }

    // 若改名后的名称不再匹配当前搜索词，清空搜索以保持刚编辑的习惯可见。
    const QString searchTerm = searchEdit_->text().trimmed();
    if (!searchTerm.isEmpty() &&
        !qstr(updated->name).contains(searchTerm, Qt::CaseInsensitive)) {
        searchEdit_->clear();
    }
    // 改名/换图标/换颜色只更新习惯自身字段，id 不变，打卡记录的外键关联自然保持完整。
    refreshAll(habitId);
}

void MainWindow::onDeleteHabitRequested() {
    const qint64 habitId = selectedHabitId_;
    if (habitId <= 0) {
        return;
    }
    const std::optional<studystreak::Habit> habit = dataManager_.habitById(habitId);
    if (!habit.has_value() || habit->archived) {
        return;
    }

    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("删除习惯"));
    box.setIcon(QMessageBox::Question);
    box.setText(QStringLiteral("要删除「%1」吗？").arg(qstr(habit->name)));
    box.setInformativeText(
        QStringLiteral("习惯会从主列表移到「已归档习惯」，打卡记录和历史统计都会保留，可随时恢复。"));
    QPushButton* cancelButton =
        box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    QPushButton* deleteButton =
        box.addButton(QStringLiteral("删除"), QMessageBox::DestructiveRole);
    box.setDefaultButton(cancelButton);
    box.setEscapeButton(cancelButton);
    box.exec();
    if (box.clickedButton() != deleteButton) {
        return;
    }

    if (!dataManager_.archiveHabit(habitId)) {
        QMessageBox::warning(this, QStringLiteral("删除失败"),
                             qstr(dataManager_.lastError()));
        return;
    }
    refreshAll(); // 归档项从主列表移除，选中项自动落到下一条可见习惯或空状态
}

void MainWindow::onArchivedButtonClicked() {
    ArchivedHabitsDialog dialog(this);

    const auto fillDialog = [this, &dialog]() {
        std::vector<ArchivedHabitView> views;
        for (const studystreak::Habit& habit : dataManager_.listHabits(true)) {
            if (!habit.archived) {
                continue;
            }
            ArchivedHabitView view;
            view.habit = habit;
            view.checkInCount = static_cast<int>(dataManager_.listCheckIns(habit.id).size());
            views.push_back(std::move(view));
        }
        dialog.setHabits(views);
    };
    fillDialog();

    connect(&dialog, &ArchivedHabitsDialog::restoreRequested, this,
            [this, &dialog, &fillDialog](qint64 habitId) {
                if (dataManager_.restoreHabit(habitId)) {
                    if (!searchEdit_->text().isEmpty()) {
                        searchEdit_->clear();
                    }
                    refreshAll(habitId);
                } else {
                    QMessageBox::warning(&dialog, QStringLiteral("恢复失败"),
                                         qstr(dataManager_.lastError()));
                    refreshAll();
                }
                fillDialog();
            });

    connect(&dialog, &ArchivedHabitsDialog::deletePermanentlyRequested, this,
            [this, &dialog, &fillDialog](qint64 habitId) {
                if (!dataManager_.deleteHabitPermanently(habitId)) {
                    QMessageBox::warning(&dialog, QStringLiteral("彻底删除失败"),
                                         qstr(dataManager_.lastError()));
                }
                refreshAll();
                fillDialog();
            });

    dialog.exec();
    refreshAll();
}

void MainWindow::onBackfillDateClicked(const QDate& date) {
    const qint64 habitId = selectedHabitId_;
    if (habitId <= 0 || !date.isValid()) {
        return;
    }

    const std::string today = studystreak::date::todayLocalIso();
    const std::string dateIso = date.toString(QStringLiteral("yyyy-MM-dd")).toStdString();
    // 防御性校验：热力图已对未来日期置灰并忽略点击，这里仍复用 validator 再次守门。
    if (!studystreak::validation::validateCheckInDate(dateIso, today).ok) {
        return;
    }

    if (dataManager_.findCheckIn(habitId, dateIso).has_value()) {
        if (!confirmCheckInRemoval(this, date)) {
            return;
        }
        if (!dataManager_.removeCheckIn(habitId, dateIso)) {
            QMessageBox::warning(this, QStringLiteral("取消打卡失败"),
                                 qstr(dataManager_.lastError()));
        }
    } else {
        if (!dataManager_.addCheckIn(habitId, dateIso)) {
            QMessageBox::warning(this, QStringLiteral("补打卡失败"),
                                 qstr(dataManager_.lastError()));
        }
    }
    refreshAll(habitId); // 连续天数、最长连续、累计天数、完成率、徽章全部重算
}

void MainWindow::updateArchivedButton() {
    if (archivedButton_ == nullptr) {
        return;
    }
    int archivedCount = 0;
    for (const studystreak::Habit& habit : dataManager_.listHabits(true)) {
        if (habit.archived) {
            ++archivedCount;
        }
    }
    archivedButton_->setText(QStringLiteral("已归档习惯（%1）").arg(archivedCount));
    archivedButton_->setAccessibleName(
        QStringLiteral("查看已归档习惯，共 %1 个").arg(archivedCount));
}

} // namespace studystreak::ui

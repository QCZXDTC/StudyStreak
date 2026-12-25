#include "habit_detail_widget.h"

#include "checkin_heatmap.h"
#include "elided_label.h"
#include "stat_card.h"
#include "view_utils.h"

#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

namespace studystreak::ui {
namespace {

QLabel* makeLegendSwatch(const QString& colorHex, const QString& objectName) {
    auto* swatch = new QLabel;
    swatch->setObjectName(objectName);
    swatch->setFixedSize(10, 10);
    swatch->setStyleSheet(
        QStringLiteral("QLabel#%1 { background-color: %2; border-radius: 3px; }")
            .arg(objectName, colorHex));
    return swatch;
}

} // namespace

bool confirmCheckInRemoval(QWidget* parent, const QDate& date) {
    QMessageBox box(parent);
    box.setWindowTitle(QStringLiteral("取消打卡"));
    box.setIcon(QMessageBox::Question);
    box.setText(QStringLiteral("要取消 %1 的打卡吗？")
                    .arg(date.toString(QStringLiteral("yyyy年M月d日"))));
    box.setInformativeText(
        QStringLiteral("取消后，当前连续天数、热力图和统计卡片会立即更新。"));
    QPushButton* keepButton =
        box.addButton(QStringLiteral("再想想"), QMessageBox::RejectRole);
    QPushButton* confirmButton =
        box.addButton(QStringLiteral("确认取消"), QMessageBox::DestructiveRole);
    box.setDefaultButton(keepButton);
    box.setEscapeButton(keepButton);
    box.exec();
    return box.clickedButton() == confirmButton;
}

HabitDetailWidget::HabitDetailWidget(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("detailPanel"));
    setFrameShape(QFrame::NoFrame);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    setMinimumWidth(420);
    setAttribute(Qt::WA_StyledBackground, true);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    stack_ = new QStackedWidget(this);
    stack_->setObjectName(QStringLiteral("detailStack"));
    stack_->addWidget(buildContentPage());
    stack_->addWidget(buildEmptyPage());
    rootLayout->addWidget(stack_);

    showEmptyState(QStringLiteral("🌱"), QStringLiteral("还没有习惯"),
                   QStringLiteral("点击右上角的「+ 新建习惯」，开始你的第一个打卡计划。"));
}

QWidget* HabitDetailWidget::buildContentPage() {
    auto* page = new QWidget;
    page->setObjectName(QStringLiteral("detailContentPage"));

    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(24, 14, 24, 10);
    layout->setSpacing(10);

    // ---------- 标题区：图标 + 名称 + 创建时间 ----------
    auto* headerLayout = new QHBoxLayout;
    headerLayout->setSpacing(14);

    iconLabel_ = new QLabel;
    iconLabel_->setObjectName(QStringLiteral("detailIconLabel"));
    iconLabel_->setFixedSize(54, 54);
    iconLabel_->setAlignment(Qt::AlignCenter);
    QFont iconFont(QStringLiteral("Segoe UI Emoji"));
    iconFont.setPixelSize(27);
    iconLabel_->setFont(iconFont);
    headerLayout->addWidget(iconLabel_);

    auto* nameColumn = new QVBoxLayout;
    nameColumn->setSpacing(1);

    nameLabel_ = new ElidedLabel;
    nameLabel_->setObjectName(QStringLiteral("detailNameLabel"));
    nameColumn->addWidget(nameLabel_);

    createdAtLabel_ = new QLabel;
    createdAtLabel_->setObjectName(QStringLiteral("detailCreatedLabel"));
    nameColumn->addWidget(createdAtLabel_);

    headerLayout->addLayout(nameColumn, 1);
    layout->addLayout(headerLayout);

    // ---------- 三张统计卡片 ----------
    auto* statsLayout = new QHBoxLayout;
    statsLayout->setSpacing(10);

    currentStatCard_ = new StatCard(QStringLiteral("当前连续"),
                                    QStringLiteral("今天未打卡不中断"),
                                    QColor(QStringLiteral("#F97316")));
    currentStatCard_->setObjectName(QStringLiteral("currentStatCard"));
    statsLayout->addWidget(currentStatCard_);

    longestStatCard_ = new StatCard(QStringLiteral("最长连续"),
                                    QStringLiteral("历史最佳纪录"),
                                    QColor(QStringLiteral("#7C6CF2")));
    longestStatCard_->setObjectName(QStringLiteral("longestStatCard"));
    statsLayout->addWidget(longestStatCard_);

    totalStatCard_ = new StatCard(QStringLiteral("累计打卡"),
                                  QStringLiteral("去重后的打卡日期"),
                                  QColor(QStringLiteral("#23A574")));
    totalStatCard_->setObjectName(QStringLiteral("totalStatCard"));
    statsLayout->addWidget(totalStatCard_);

    layout->addLayout(statsLayout);

    // ---------- 近 30 天热力图 ----------
    auto* heatmapCard = new QFrame;
    heatmapCard->setObjectName(QStringLiteral("heatmapCard"));
    auto* heatmapLayout = new QVBoxLayout(heatmapCard);
    heatmapLayout->setContentsMargins(16, 12, 16, 11);
    heatmapLayout->setSpacing(7);

    auto* heatmapHeader = new QHBoxLayout;
    heatmapHeader->setSpacing(8);

    auto* heatmapTitle =
        new QLabel(QStringLiteral("近 %1 天打卡").arg(CheckInHeatmap::kWindowDays));
    heatmapTitle->setObjectName(QStringLiteral("heatmapTitle"));
    heatmapHeader->addWidget(heatmapTitle);

    heatmapRangeLabel_ = new QLabel;
    heatmapRangeLabel_->setObjectName(QStringLiteral("heatmapRangeLabel"));
    heatmapHeader->addWidget(heatmapRangeLabel_);
    heatmapHeader->addStretch(1);

    completionRateLabel_ = new QLabel;
    completionRateLabel_->setObjectName(QStringLiteral("completionRateLabel"));
    heatmapHeader->addWidget(completionRateLabel_);

    heatmapLayout->addLayout(heatmapHeader);

    heatmap_ = new CheckInHeatmap;
    heatmap_->setObjectName(QStringLiteral("checkInHeatmap"));
    connect(heatmap_, &CheckInHeatmap::dateClicked, this,
            &HabitDetailWidget::backfillDateClicked);
    heatmapLayout->addWidget(heatmap_);

    auto* legendLayout = new QHBoxLayout;
    legendLayout->setSpacing(6);
    legendLayout->addWidget(makeLegendSwatch(QStringLiteral("#E9EDF4"),
                                             QStringLiteral("legendUncheckedSwatch")));
    auto* uncheckedLabel = new QLabel(QStringLiteral("未打卡"));
    uncheckedLabel->setObjectName(QStringLiteral("legendLabel"));
    legendLayout->addWidget(uncheckedLabel);
    legendLayout->addSpacing(4);
    legendLayout->addWidget(makeLegendSwatch(QStringLiteral("#2FA978"),
                                             QStringLiteral("legendCheckedSwatch")));
    auto* checkedLabel = new QLabel(QStringLiteral("已打卡"));
    checkedLabel->setObjectName(QStringLiteral("legendLabel"));
    legendLayout->addWidget(checkedLabel);
    legendLayout->addStretch(1);
    auto* heatmapNote = new QLabel(
        QStringLiteral("后 %1 格为未来日期，不可补打").arg(CheckInHeatmap::kFutureDays));
    heatmapNote->setObjectName(QStringLiteral("heatmapNoteLabel"));
    legendLayout->addWidget(heatmapNote);
    heatmapLayout->addLayout(legendLayout);

    layout->addWidget(heatmapCard);

    // 把操作区推到面板底部；窗口增高时只是留白变多，不会拉伸卡片。
    layout->addStretch(1);

    // ---------- 今日打卡主按钮 ----------
    checkInButton_ = new QPushButton(QStringLiteral("今日打卡"));
    checkInButton_->setObjectName(QStringLiteral("checkInButton"));
    checkInButton_->setCursor(Qt::PointingHandCursor);
    checkInButton_->setFixedHeight(48);
    checkInButton_->setAccessibleName(QStringLiteral("今日打卡"));
    connect(checkInButton_, &QPushButton::clicked, this,
            &HabitDetailWidget::onCheckInButtonClicked);
    layout->addWidget(checkInButton_);

    // ---------- 编辑 / 删除入口 ----------
    auto* actionRow = new QHBoxLayout;
    actionRow->setSpacing(8);

    auto* editHint = new QLabel(QStringLiteral("双击左侧习惯也可编辑"));
    editHint->setObjectName(QStringLiteral("editHintLabel"));
    actionRow->addWidget(editHint);
    actionRow->addStretch(1);

    editButton_ = new QPushButton(QStringLiteral("编辑"));
    editButton_->setObjectName(QStringLiteral("editButton"));
    editButton_->setCursor(Qt::PointingHandCursor);
    editButton_->setToolTip(QStringLiteral("编辑名称、图标和颜色"));
    editButton_->setAccessibleName(QStringLiteral("编辑习惯"));
    editButton_->setMinimumWidth(62);
    connect(editButton_, &QPushButton::clicked, this, &HabitDetailWidget::editRequested);
    actionRow->addWidget(editButton_);

    deleteButton_ = new QPushButton(QStringLiteral("删除"));
    deleteButton_->setObjectName(QStringLiteral("deleteButton"));
    deleteButton_->setCursor(Qt::PointingHandCursor);
    deleteButton_->setToolTip(QStringLiteral("删除并归档这个习惯，可在「已归档习惯」中恢复"));
    deleteButton_->setAccessibleName(QStringLiteral("删除习惯"));
    deleteButton_->setMinimumWidth(62);
    connect(deleteButton_, &QPushButton::clicked, this, &HabitDetailWidget::deleteRequested);
    actionRow->addWidget(deleteButton_);

    layout->addLayout(actionRow);
    return page;
}

QWidget* HabitDetailWidget::buildEmptyPage() {
    auto* page = new QWidget;
    page->setObjectName(QStringLiteral("detailEmptyPage"));

    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(36, 28, 36, 28);
    layout->setSpacing(8);
    layout->addStretch(1);

    emptyIconLabel_ = new QLabel;
    emptyIconLabel_->setObjectName(QStringLiteral("detailEmptyIcon"));
    emptyIconLabel_->setAlignment(Qt::AlignCenter);
    QFont emojiFont(QStringLiteral("Segoe UI Emoji"));
    emojiFont.setPixelSize(46);
    emptyIconLabel_->setFont(emojiFont);
    layout->addWidget(emptyIconLabel_);

    layout->addSpacing(4);

    emptyTitleLabel_ = new QLabel;
    emptyTitleLabel_->setObjectName(QStringLiteral("detailEmptyTitle"));
    emptyTitleLabel_->setAlignment(Qt::AlignCenter);
    layout->addWidget(emptyTitleLabel_);

    emptyDescriptionLabel_ = new QLabel;
    emptyDescriptionLabel_->setObjectName(QStringLiteral("detailEmptyDesc"));
    emptyDescriptionLabel_->setAlignment(Qt::AlignCenter);
    emptyDescriptionLabel_->setWordWrap(true);
    emptyDescriptionLabel_->setMaximumWidth(360);
    layout->addWidget(emptyDescriptionLabel_, 0, Qt::AlignHCenter);

    layout->addStretch(1);
    return page;
}

void HabitDetailWidget::setHabit(const studystreak::Habit& habit,
                                 const studystreak::HabitStats& stats,
                                 const QSet<QDate>& checkedDates, const QDate& today,
                                 bool checkedToday) {
    habitId_ = habit.id;
    today_ = today;
    hasHabit_ = true;
    checkedToday_ = checkedToday;

    nameLabel_->setFullText(qstr(habit.name));
    createdAtLabel_->setText(QStringLiteral("创建于 ") +
                             formatCreatedAt(qstr(habit.createdAt)));

    const QColor accent = accentColor(qstr(habit.color));
    const QString icon = habit.icon.empty() ? QStringLiteral("✦") : qstr(habit.icon);
    iconLabel_->setText(icon);
    iconLabel_->setStyleSheet(
        QStringLiteral("QLabel#detailIconLabel { background-color: %1; color: #27304A; "
                       "border: 1px solid %2; border-radius: 17px; }")
            .arg(blendColors(accent, Qt::white, 0.14).name(),
                 blendColors(accent, Qt::white, 0.32).name()));

    currentStatCard_->setValue(stats.currentStreak);
    longestStatCard_->setValue(stats.longestStreak);
    totalStatCard_->setValue(stats.totalDays);

    heatmap_->setData(checkedDates, today);
    if (today.isValid()) {
        heatmapRangeLabel_->setText(
            formatDayRange(today.addDays(-(CheckInHeatmap::kWindowDays - 1)), today));
    } else {
        heatmapRangeLabel_->setText(QStringLiteral("—"));
    }
    completionRateLabel_->setText(
        QStringLiteral("近 %1 天完成率 ").arg(CheckInHeatmap::kWindowDays) +
        percentText(stats.completionRate));

    refreshCheckInButton();
    stack_->setCurrentIndex(0);
}

void HabitDetailWidget::showEmptyState(const QString& iconGlyph, const QString& title,
                                       const QString& description) {
    habitId_ = 0;
    today_ = QDate();
    hasHabit_ = false;
    checkedToday_ = false;
    emptyIconLabel_->setText(iconGlyph);
    emptyTitleLabel_->setText(title);
    emptyDescriptionLabel_->setText(description);
    stack_->setCurrentIndex(1);
}

void HabitDetailWidget::refreshCheckInButton() {
    checkInButton_->setText(checkedToday_ ? QStringLiteral("取消打卡")
                                          : QStringLiteral("今日打卡"));
    checkInButton_->setAccessibleName(checkedToday_ ? QStringLiteral("取消今日打卡")
                                                    : QStringLiteral("今日打卡"));
    checkInButton_->setToolTip(checkedToday_
                                   ? QStringLiteral("今日已打卡，点击后需二次确认才会取消")
                                   : QStringLiteral("为今天记录一次打卡"));
    checkInButton_->setProperty("checkedToday", checkedToday_);

    // 动态属性变化后需要重新 polish，QSS 才会应用对应的两种按钮样式。
    checkInButton_->style()->unpolish(checkInButton_);
    checkInButton_->style()->polish(checkInButton_);
    checkInButton_->update();
}

void HabitDetailWidget::onCheckInButtonClicked() {
    if (!hasHabit_) {
        return;
    }
    if (!checkedToday_) {
        emit checkInTodayRequested();
        return;
    }

    // 取消打卡属于破坏性操作：必须用户明确确认，默认按钮是“再想想”。
    if (confirmCheckInRemoval(this, today_)) {
        emit undoTodayRequested();
    }
}

} // namespace studystreak::ui

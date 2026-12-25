#include "archived_habits_dialog.h"

#include "elided_label.h"
#include "view_utils.h"

#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QVBoxLayout>

#include <algorithm>
#include <cstddef>

namespace studystreak::ui {

ArchivedHabitsDialog::ArchivedHabitsDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("archivedHabitsDialog"));
    setWindowTitle(QStringLiteral("已归档习惯"));
    setModal(true);
    setMinimumSize(640, 420);
    resize(680, 500);
    setSizeGripEnabled(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(26, 22, 26, 20);
    root->setSpacing(12);

    auto* eyebrow = new QLabel(QStringLiteral("ARCHIVE"));
    eyebrow->setObjectName(QStringLiteral("dialogEyebrow"));
    root->addWidget(eyebrow);

    auto* title = new QLabel(QStringLiteral("已归档习惯"));
    title->setObjectName(QStringLiteral("dialogTitle"));
    root->addWidget(title);

    auto* subtitle = new QLabel(
        QStringLiteral("归档只是暂时收起，打卡记录和历史统计都会保留，可随时恢复。"));
    subtitle->setObjectName(QStringLiteral("dialogSubtitle"));
    subtitle->setWordWrap(true);
    root->addWidget(subtitle);

    scrollArea_ = new QScrollArea;
    scrollArea_->setObjectName(QStringLiteral("archiveScrollArea"));
    scrollArea_->setWidgetResizable(true);
    scrollArea_->setFrameShape(QFrame::NoFrame);
    scrollArea_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scrollArea_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    scrollArea_->setMinimumHeight(180);
    scrollArea_->viewport()->setAutoFillBackground(false);

    rowsWidget_ = new QWidget;
    rowsWidget_->setObjectName(QStringLiteral("archiveRows"));
    rowsLayout_ = new QVBoxLayout(rowsWidget_);
    rowsLayout_->setContentsMargins(0, 0, 6, 0);
    rowsLayout_->setSpacing(10);
    scrollArea_->setWidget(rowsWidget_);
    root->addWidget(scrollArea_, 1);

    auto* footer = new QHBoxLayout;
    footer->setSpacing(10);

    countLabel_ = new QLabel(QStringLiteral("共 0 个已归档习惯"));
    countLabel_->setObjectName(QStringLiteral("archiveCountLabel"));
    footer->addWidget(countLabel_);
    footer->addStretch(1);

    auto* closeButton = new QPushButton(QStringLiteral("关闭"));
    closeButton->setObjectName(QStringLiteral("archiveCloseButton"));
    closeButton->setCursor(Qt::PointingHandCursor);
    closeButton->setMinimumWidth(86);
    closeButton->setDefault(true);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(closeButton);

    root->addLayout(footer);
}

void ArchivedHabitsDialog::setHabits(const std::vector<ArchivedHabitView>& habits) {
    habits_ = habits;
    countLabel_->setText(QStringLiteral("共 %1 个已归档习惯").arg(archivedCount()));
    rebuildRows();
}

void ArchivedHabitsDialog::clearRows() {
    while (QLayoutItem* item = rowsLayout_->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            // 恢复/删除按钮的点击信号正在执行时，其所在行会被重建；用 deleteLater
            // 延后销毁发送者，避免在它自己的信号栈里 delete 它。
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }
}

QWidget* ArchivedHabitsDialog::createRow(const ArchivedHabitView& view) {
    auto* row = new QFrame;
    row->setObjectName(QStringLiteral("archiveRow"));
    row->setAttribute(Qt::WA_StyledBackground, true);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(12);

    const QColor accent = accentColor(qstr(view.habit.color));

    auto* icon = new QLabel;
    icon->setObjectName(QStringLiteral("archiveIcon"));
    icon->setFixedSize(44, 44);
    icon->setAlignment(Qt::AlignCenter);
    QFont iconFont(QStringLiteral("Segoe UI Emoji"));
    iconFont.setPixelSize(21);
    icon->setFont(iconFont);
    icon->setText(view.habit.icon.empty() ? QStringLiteral("✦") : qstr(view.habit.icon));
    icon->setStyleSheet(
        QStringLiteral("QLabel#archiveIcon { background-color: %1; color: #27304A; "
                       "border: 1px solid %2; border-radius: 13px; }")
            .arg(blendColors(accent, Qt::white, 0.14).name(),
                 blendColors(accent, Qt::white, 0.32).name()));
    layout->addWidget(icon);

    auto* textColumn = new QVBoxLayout;
    textColumn->setSpacing(3);
    textColumn->setContentsMargins(0, 0, 0, 0);

    auto* nameLabel = new ElidedLabel;
    nameLabel->setObjectName(QStringLiteral("archiveNameLabel"));
    nameLabel->setFullText(qstr(view.habit.name));
    textColumn->addWidget(nameLabel);

    auto* metaLabel = new QLabel(
        QStringLiteral("创建于 %1  ·  %2 条打卡记录")
            .arg(formatCreatedAt(qstr(view.habit.createdAt)))
            .arg(view.checkInCount));
    metaLabel->setObjectName(QStringLiteral("archiveMetaLabel"));
    textColumn->addWidget(metaLabel);
    layout->addLayout(textColumn, 1);

    auto* restoreButton = new QPushButton(QStringLiteral("恢复"));
    restoreButton->setObjectName(QStringLiteral("archiveRestoreButton"));
    restoreButton->setProperty("habitId", view.habit.id);
    restoreButton->setCursor(Qt::PointingHandCursor);
    restoreButton->setMinimumWidth(64);
    restoreButton->setAccessibleName(
        QStringLiteral("恢复习惯：%1").arg(qstr(view.habit.name)));
    restoreButton->setToolTip(QStringLiteral("恢复到主列表，继续打卡"));
    connect(restoreButton, &QPushButton::clicked, this, [this, id = view.habit.id]() {
        emit restoreRequested(id);
    });
    layout->addWidget(restoreButton);

    auto* deleteButton = new QPushButton(QStringLiteral("彻底删除"));
    deleteButton->setObjectName(QStringLiteral("archiveDeleteButton"));
    deleteButton->setProperty("habitId", view.habit.id);
    deleteButton->setCursor(Qt::PointingHandCursor);
    deleteButton->setMinimumWidth(88);
    deleteButton->setAccessibleName(
        QStringLiteral("彻底删除习惯：%1").arg(qstr(view.habit.name)));
    deleteButton->setToolTip(QStringLiteral("永久删除习惯及其全部打卡记录"));
    connect(deleteButton, &QPushButton::clicked, this, [this, id = view.habit.id]() {
        requestPermanentDelete(id);
    });
    layout->addWidget(deleteButton);

    return row;
}

QWidget* ArchivedHabitsDialog::createEmptyState() {
    auto* empty = new QWidget;
    empty->setObjectName(QStringLiteral("archiveEmptyPage"));
    auto* layout = new QVBoxLayout(empty);
    layout->setContentsMargins(20, 24, 20, 24);
    layout->setSpacing(8);
    layout->addStretch(1);

    auto* icon = new QLabel(QStringLiteral("🗂️"));
    icon->setObjectName(QStringLiteral("archiveEmptyIcon"));
    icon->setAlignment(Qt::AlignCenter);
    QFont emojiFont(QStringLiteral("Segoe UI Emoji"));
    emojiFont.setPixelSize(44);
    icon->setFont(emojiFont);
    layout->addWidget(icon);
    layout->addSpacing(2);

    auto* title = new QLabel(QStringLiteral("暂无已归档习惯"));
    title->setObjectName(QStringLiteral("archiveEmptyTitle"));
    title->setAlignment(Qt::AlignCenter);
    layout->addWidget(title);

    auto* description = new QLabel(
        QStringLiteral("删除习惯后，它会先来到这里；打卡记录仍会保留，可随时恢复。"));
    description->setObjectName(QStringLiteral("archiveEmptyDesc"));
    description->setAlignment(Qt::AlignCenter);
    description->setWordWrap(true);
    layout->addWidget(description);

    layout->addStretch(1);
    return empty;
}

void ArchivedHabitsDialog::rebuildRows() {
    clearRows();

    if (habits_.empty()) {
        rowsLayout_->addWidget(createEmptyState(), 1);
        return;
    }

    for (const ArchivedHabitView& view : habits_) {
        rowsLayout_->addWidget(createRow(view));
    }
    rowsLayout_->addStretch(1);
}

void ArchivedHabitsDialog::requestPermanentDelete(qint64 habitId) {
    const auto found = std::find_if(habits_.begin(), habits_.end(),
                                    [habitId](const ArchivedHabitView& view) {
                                        return view.habit.id == habitId;
                                    });
    if (found == habits_.end()) {
        return;
    }

    QMessageBox box(this);
    box.setWindowTitle(QStringLiteral("彻底删除习惯"));
    box.setIcon(QMessageBox::Warning);
    box.setText(QStringLiteral("要彻底删除「%1」吗？").arg(qstr(found->habit.name)));
    box.setInformativeText(
        QStringLiteral("该习惯的 %1 条打卡记录将一并删除且无法恢复。")
            .arg(found->checkInCount));

    QPushButton* cancelButton =
        box.addButton(QStringLiteral("取消"), QMessageBox::RejectRole);
    QPushButton* confirmButton =
        box.addButton(QStringLiteral("彻底删除"), QMessageBox::DestructiveRole);
    box.setDefaultButton(cancelButton);
    box.setEscapeButton(cancelButton);
    box.exec();

    if (box.clickedButton() == confirmButton) {
        emit deletePermanentlyRequested(habitId);
    }
}

} // namespace studystreak::ui

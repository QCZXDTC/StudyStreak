#pragma once

// 左侧习惯列表的自定义行绘制：
// 图标色块 + 名称 + 完成率副标题 + 右侧“🔥 N 天”连续天数徽章。

#include <QStyledItemDelegate>

namespace studystreak::ui {

class HabitItemDelegate final : public QStyledItemDelegate {
public:
    explicit HabitItemDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;
};

} // namespace studystreak::ui

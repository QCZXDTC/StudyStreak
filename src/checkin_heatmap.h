#pragma once

// 自定义近 30 天打卡热力图：
//   * 3 行 × 15 列：前 30 格是 [today-29, today] 的统计窗口
//   * 最后 15 格是今天之后的未来日期，置灰、不响应点击，仅显示 tooltip 说明
//   * 点击有效日期格发出 dateClicked(date)，由 MainWindow 决定补打卡/取消打卡
//   * 鼠标悬停显示日期与打卡状态；今天用描边圈出

#include <QDate>
#include <QSet>
#include <QWidget>

#include "statistics.h"

namespace studystreak::ui {

class CheckInHeatmap final : public QWidget {
    Q_OBJECT

public:
    static constexpr int kWindowDays = studystreak::kCompletionWindowDays;
    static constexpr int kColumns = 15;
    static constexpr int kRows = 3;
    static constexpr int kDays = kColumns * kRows;
    static constexpr int kFutureDays = 15;
    static constexpr qreal kCellGap = 5.0;
    static constexpr qreal kMinCellSize = 8.0;
    static constexpr qreal kMaxCellSize = 27.0;
    static constexpr int kPreferredHeight = 90;

    explicit CheckInHeatmap(QWidget* parent = nullptr);

    void setData(const QSet<QDate>& checkedDates, const QDate& today);
    QDate startDate() const { return startDate_; }
    QDate today() const { return today_; }
    QDate dateForIndex(int index) const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void dateClicked(const QDate& date);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    int cellIndexAt(const QPointF& position) const;
    QString tooltipForIndex(int index) const;

    QSet<QDate> checkedDates_;
    QDate today_;
    QDate startDate_;
    int hoveredIndex_ = -1;

    qreal cellSize_ = 0.0;
    qreal gridLeft_ = 0.0;
    qreal gridTop_ = 0.0;
};

} // namespace studystreak::ui

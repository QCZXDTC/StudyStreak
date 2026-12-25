#include "checkin_heatmap.h"

#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QSizePolicy>
#include <QToolTip>

#include <algorithm>

namespace studystreak::ui {
namespace {

const QColor kCheckedColor(QStringLiteral("#2FA978"));
const QColor kUncheckedColor(QStringLiteral("#E9EDF4"));
const QColor kCheckedHoverColor(QStringLiteral("#248F65"));
const QColor kUncheckedHoverColor(QStringLiteral("#D8DFEA"));
const QColor kFutureColor(QStringLiteral("#F3F5F9"));
const QColor kFutureDotColor(QStringLiteral("#D5DAE5"));

} // namespace

CheckInHeatmap::CheckInHeatmap(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(kPreferredHeight);
    setAccessibleName(QStringLiteral("近 %1 天打卡热力图").arg(kWindowDays));
    setToolTip(QString());
}

QDate CheckInHeatmap::dateForIndex(int index) const {
    if (!today_.isValid() || index < 0 || index >= kDays) {
        return {};
    }
    return startDate_.addDays(index);
}

void CheckInHeatmap::setData(const QSet<QDate>& checkedDates, const QDate& today) {
    checkedDates_ = checkedDates;
    today_ = today;
    startDate_ = today_.isValid() ? today_.addDays(-(kWindowDays - 1)) : QDate();
    hoveredIndex_ = -1;

    int checkedInWindow = 0;
    for (const QDate& date : checkedDates_) {
        if (today_.isValid() && date >= startDate_ && date <= today_) {
            ++checkedInWindow;
        }
    }
    setAccessibleDescription(
        QStringLiteral("近 %1 天中已打卡 %2 天；最后一行为未来日期，不可补打")
            .arg(kWindowDays)
            .arg(checkedInWindow));
    update();
}

QSize CheckInHeatmap::sizeHint() const {
    return QSize(440, kPreferredHeight);
}

QSize CheckInHeatmap::minimumSizeHint() const {
    return QSize(280, kPreferredHeight);
}

int CheckInHeatmap::cellIndexAt(const QPointF& position) const {
    if (cellSize_ <= 0.0) {
        return -1;
    }
    for (int candidate = 0; candidate < kDays; ++candidate) {
        const int row = candidate / kColumns;
        const int column = candidate % kColumns;
        const QRectF cell(gridLeft_ + column * (cellSize_ + kCellGap),
                          gridTop_ + row * (cellSize_ + kCellGap), cellSize_, cellSize_);
        if (cell.contains(position)) {
            return candidate;
        }
    }
    return -1;
}

QString CheckInHeatmap::tooltipForIndex(int index) const {
    if (index < 0 || index >= kDays || !today_.isValid()) {
        return {};
    }
    const QDate date = startDate_.addDays(index);
    const QString dateText = date.toString(QStringLiteral("yyyy年M月d日"));
    if (date > today_) {
        return dateText + QStringLiteral(" · 未来日期不可打卡，明天再来吧");
    }
    if (checkedDates_.contains(date)) {
        return dateText + QStringLiteral(" · 已打卡（点击可取消，需二次确认）");
    }
    return dateText + QStringLiteral(" · 未打卡（点击可补打卡）");
}

void CheckInHeatmap::paintEvent(QPaintEvent* /*event*/) {
    if (!today_.isValid()) {
        return;
    }

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    // 同时受宽高约束：窗口变宽时格子不会无限放大，最小窗口下仍保持 3 行全部可见。
    const qreal widthCell =
        (static_cast<qreal>(width()) - kCellGap * (kColumns - 1)) / kColumns;
    const qreal heightCell =
        (static_cast<qreal>(height()) - kCellGap * (kRows - 1)) / kRows;
    cellSize_ = std::min({kMaxCellSize, widthCell, heightCell});
    cellSize_ = qBound<qreal>(kMinCellSize, cellSize_, kMaxCellSize);

    const qreal gridWidth = cellSize_ * kColumns + kCellGap * (kColumns - 1);
    const qreal gridHeight = cellSize_ * kRows + kCellGap * (kRows - 1);
    gridLeft_ = (static_cast<qreal>(width()) - gridWidth) / 2.0;
    gridTop_ = (static_cast<qreal>(height()) - gridHeight) / 2.0;
    const qreal radius = cellSize_ * 0.27;

    for (int index = 0; index < kDays; ++index) {
        const int row = index / kColumns;
        const int column = index % kColumns;
        const QDate date = startDate_.addDays(index);
        const bool isFuture = date > today_;
        const bool checked = checkedDates_.contains(date);

        QColor fill;
        if (isFuture) {
            fill = kFutureColor; // 未来日期置灰，不参与 hover 高亮
        } else {
            fill = checked ? kCheckedColor : kUncheckedColor;
            if (index == hoveredIndex_) {
                fill = checked ? kCheckedHoverColor : kUncheckedHoverColor;
            }
        }

        const QRectF cell(gridLeft_ + column * (cellSize_ + kCellGap),
                          gridTop_ + row * (cellSize_ + kCellGap), cellSize_, cellSize_);
        painter.setPen(Qt::NoPen);
        painter.setBrush(fill);
        painter.drawRoundedRect(cell, radius, radius);

        if (isFuture) {
            // 一个很浅的小圆点，进一步表明 future 格是占位/不可操作的日期。
            painter.setPen(Qt::NoPen);
            painter.setBrush(kFutureDotColor);
            const qreal dotRadius = qMax<qreal>(1.0, cellSize_ * 0.07);
            painter.drawEllipse(cell.center(), dotRadius, dotRadius);
            continue;
        }

        if (date == today_) {
            const QColor ring = checked ? QColor(QStringLiteral("#176A50"))
                                        : QColor(QStringLiteral("#5B5CE2"));
            painter.setPen(QPen(ring, 1.8));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(cell.adjusted(0.9, 0.9, -0.9, -0.9), radius, radius);

            if (!checked) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(QStringLiteral("#8C8DF5")));
                const qreal dotRadius = qMax<qreal>(1.3, cellSize_ * 0.10);
                painter.drawEllipse(cell.center(), dotRadius, dotRadius);
            }
        }
    }
}

void CheckInHeatmap::mouseMoveEvent(QMouseEvent* event) {
    if (!today_.isValid() || cellSize_ <= 0.0) {
        QWidget::mouseMoveEvent(event);
        return;
    }

    const int index = cellIndexAt(event->position());
    if (index != hoveredIndex_) {
        hoveredIndex_ = index;
        update();
    }

    if (index >= 0) {
        const QDate date = startDate_.addDays(index);
        if (date > today_) {
            setCursor(Qt::ArrowCursor);
        } else {
            setCursor(Qt::PointingHandCursor);
        }
        QToolTip::showText(event->globalPosition().toPoint(), tooltipForIndex(index), this);
    } else {
        unsetCursor();
        QToolTip::hideText();
    }
}

void CheckInHeatmap::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton && today_.isValid()) {
        const int index = cellIndexAt(event->position());
        if (index >= 0) {
            const QDate date = startDate_.addDays(index);
            if (date <= today_) {
                emit dateClicked(date);
            } else {
                // 未来日期：不发出 dateClicked、不修改任何状态，仅再次给出说明。
                QToolTip::showText(event->globalPosition().toPoint(),
                                   tooltipForIndex(index), this);
            }
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void CheckInHeatmap::leaveEvent(QEvent* event) {
    hoveredIndex_ = -1;
    unsetCursor();
    QToolTip::hideText();
    update();
    QWidget::leaveEvent(event);
}

} // namespace studystreak::ui

#include "habit_item_delegate.h"

#include "habit_list_model.h"
#include "view_utils.h"

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QStyle>
#include <QStyleOptionViewItem>

namespace studystreak::ui {

HabitItemDelegate::HabitItemDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize HabitItemDelegate::sizeHint(const QStyleOptionViewItem& /*option*/,
                                  const QModelIndex& /*index*/) const {
    return QSize(270, 78);
}

void HabitItemDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                              const QModelIndex& index) const {
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;

    const QRectF card = QRectF(option.rect).adjusted(2.0, 3.0, -2.0, -3.0);
    QColor background(QStringLiteral("#F8F9FC"));
    QColor border(QStringLiteral("#EFF1F6"));
    if (hovered) {
        background = QColor(QStringLiteral("#F4F6FF"));
        border = QColor(QStringLiteral("#E1E5FB"));
    }
    if (selected) {
        background = QColor(QStringLiteral("#ECEEFF"));
        border = QColor(QStringLiteral("#D5D9FF"));
    }

    QPainterPath cardPath;
    cardPath.addRoundedRect(card, 15.0, 15.0);
    painter->setPen(QPen(border, 1.0));
    painter->setBrush(background);
    painter->drawPath(cardPath);

    if (selected) {
        painter->save();
        painter->setClipPath(cardPath);
        painter->fillRect(QRectF(card.left(), card.top(), 4.0, card.height()),
                          QColor(QStringLiteral("#5B5CE2")));
        painter->restore();
    }

    const QString name = index.data(HabitListModel::NameRole).toString();
    const QString icon = index.data(HabitListModel::IconRole).toString();
    const QColor accent = accentColor(index.data(HabitListModel::ColorRole).toString());
    const int streak = index.data(HabitListModel::CurrentStreakRole).toInt();
    const double completionRate = index.data(HabitListModel::CompletionRateRole).toDouble();

    const qreal tileSize = 42.0;
    const QRectF tileRect(card.left() + 13.0, card.center().y() - tileSize / 2.0,
                          tileSize, tileSize);
    painter->setPen(QPen(blendColors(accent, Qt::white, 0.32), 1.0));
    painter->setBrush(blendColors(accent, Qt::white, 0.14));
    painter->drawRoundedRect(tileRect, 13.0, 13.0);

    QFont iconFont(QStringLiteral("Segoe UI Emoji"));
    iconFont.setPixelSize(20);
    painter->setFont(iconFont);
    painter->setPen(QColor(QStringLiteral("#27304A")));
    painter->drawText(tileRect, Qt::AlignCenter,
                      icon.isEmpty() ? QStringLiteral("✦") : icon);

    // 连续天数徽章。
    const QString badgeText = QStringLiteral("🔥 %1 天").arg(streak);
    QFont badgeFont = option.font;
    badgeFont.setPixelSize(11);
    badgeFont.setWeight(QFont::DemiBold);
    const QFontMetricsF badgeMetrics(badgeFont);
    const qreal badgeWidth = badgeMetrics.horizontalAdvance(badgeText) + 18.0;
    const qreal badgeHeight = 25.0;
    const QRectF badgeRect(card.right() - 12.0 - badgeWidth,
                           card.center().y() - badgeHeight / 2.0, badgeWidth, badgeHeight);
    const bool hasStreak = streak > 0;
    painter->setPen(Qt::NoPen);
    painter->setBrush(hasStreak ? QColor(QStringLiteral("#FFF0E3"))
                                : QColor(QStringLiteral("#EEF1F6")));
    painter->drawRoundedRect(badgeRect, badgeHeight / 2.0, badgeHeight / 2.0);
    painter->setFont(badgeFont);
    painter->setPen(hasStreak ? QColor(QStringLiteral("#CF641D"))
                              : QColor(QStringLiteral("#7A8398")));
    painter->drawText(badgeRect, Qt::AlignCenter, badgeText);

    const qreal textLeft = tileRect.right() + 12.0;
    const qreal textRight = badgeRect.left() - 8.0;
    const qreal textWidth = qMax<qreal>(20.0, textRight - textLeft);

    QFont nameFont = option.font;
    nameFont.setPixelSize(14);
    nameFont.setWeight(QFont::DemiBold);
    painter->setFont(nameFont);
    painter->setPen(selected ? QColor(QStringLiteral("#20265F"))
                             : QColor(QStringLiteral("#1C2030")));
    const QString visibleName =
        QFontMetricsF(nameFont).elidedText(name, Qt::ElideRight, textWidth);
    painter->drawText(QRectF(textLeft, card.top() + 14.0, textWidth, 22.0),
                      Qt::AlignLeft | Qt::AlignVCenter, visibleName);

    QFont subtitleFont = option.font;
    subtitleFont.setPixelSize(10);
    painter->setFont(subtitleFont);
    painter->setPen(selected ? QColor(QStringLiteral("#666BB0"))
                             : QColor(QStringLiteral("#8A93A7")));
    const QString subtitle = QStringLiteral("完成率 ") + percentText(completionRate);
    painter->drawText(QRectF(textLeft, card.top() + 38.0, textWidth, 18.0),
                      Qt::AlignLeft | Qt::AlignVCenter, subtitle);

    painter->restore();
}

} // namespace studystreak::ui

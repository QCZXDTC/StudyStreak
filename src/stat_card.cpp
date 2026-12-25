#include "stat_card.h"

#include "view_utils.h"

#include <QFontMetrics>
#include <QPaintEvent>
#include <QPainter>
#include <QSizePolicy>

namespace studystreak::ui {

StatCard::StatCard(const QString& title, const QString& hint, const QColor& accent,
                   QWidget* parent)
    : QWidget(parent), title_(title), hint_(hint), accent_(accent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setFixedHeight(94);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAccessibleDescription(hint_);
    setAccessibleName(QStringLiteral("%1：%2").arg(title_, valueText()));
}

void StatCard::setValue(int value) {
    if (value_ == value) {
        return;
    }
    value_ = value;
    setAccessibleName(QStringLiteral("%1：%2").arg(title_, valueText()));
    update();
}

QString StatCard::valueText() const {
    return QString::number(value_) + QStringLiteral(" 天");
}

QSize StatCard::sizeHint() const {
    return QSize(164, 94);
}

QSize StatCard::minimumSizeHint() const {
    return QSize(120, 94);
}

void StatCard::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card(0.5, 0.5, width() - 1.0, height() - 1.0);
    const QColor background = blendColors(accent_, Qt::white, 0.085);
    const QColor border = blendColors(accent_, Qt::white, 0.22);
    painter.setPen(QPen(border, 1.0));
    painter.setBrush(background);
    painter.drawRoundedRect(card, 16.0, 16.0);

    const QRectF content = card.adjusted(14.0, 10.0, -14.0, -9.0);

    QFont titleFont = font();
    titleFont.setPixelSize(12);
    titleFont.setWeight(QFont::DemiBold);
    painter.setFont(titleFont);
    painter.setPen(QColor(QStringLiteral("#5E687E")));
    const QString visibleTitle =
        QFontMetrics(titleFont).elidedText(title_, Qt::ElideRight, qRound(content.width()));
    painter.drawText(QRectF(content.left(), content.top(), content.width(), 17.0),
                     Qt::AlignLeft | Qt::AlignVCenter, visibleTitle);

    QFont valueFont = font();
    valueFont.setPixelSize(29);
    valueFont.setWeight(QFont::Bold);
    painter.setFont(valueFont);
    painter.setPen(accent_.darker(112));
    const QString number = QString::number(value_);
    const QRectF valueRect(content.left() - 1.0, content.top() + 18.0,
                           content.width(), 34.0);
    painter.drawText(valueRect, Qt::AlignLeft | Qt::AlignVCenter, number);

    const qreal numberWidth = QFontMetricsF(valueFont).horizontalAdvance(number);
    QFont unitFont = font();
    unitFont.setPixelSize(12);
    painter.setFont(unitFont);
    painter.setPen(QColor(QStringLiteral("#7B859B")));
    painter.drawText(QRectF(valueRect.left() + numberWidth + 5.0, valueRect.top() + 10.0,
                            32.0, 22.0),
                     Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("天"));

    QFont hintFont = font();
    hintFont.setPixelSize(10);
    painter.setFont(hintFont);
    painter.setPen(QColor(QStringLiteral("#8B95AA")));
    const QString visibleHint =
        QFontMetrics(hintFont).elidedText(hint_, Qt::ElideRight, qRound(content.width()));
    painter.drawText(QRectF(content.left(), content.bottom() - 12.0, content.width(), 14.0),
                     Qt::AlignLeft | Qt::AlignVCenter, visibleHint);
}

} // namespace studystreak::ui

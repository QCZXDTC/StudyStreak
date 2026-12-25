#pragma once

// 视图层共用的轻量转换与颜色/日期格式化工具。

#include <QColor>
#include <QDate>
#include <QDateTime>
#include <QString>
#include <QtGlobal>

#include <string>

namespace studystreak::ui {

inline QString qstr(const std::string& value) {
    return QString::fromStdString(value); // Qt 6: UTF-8
}

inline std::string utf8(const QString& value) {
    return value.toStdString(); // Qt 6: UTF-8
}

inline QColor accentColor(const QString& hex) {
    const QColor color(hex.trimmed());
    return color.isValid() ? color : QColor(QStringLiteral("#5B5CE2"));
}

// 把 foreground 按 opacity 的比例混合到 background 上，得到不透明的颜色，
// 用于自定义绘制时模拟浅色底纹（不依赖 QSS 的半透明叠色）。
inline QColor blendColors(const QColor& foreground, const QColor& background,
                          qreal foregroundOpacity) {
    const qreal alpha = qBound<qreal>(0.0, foregroundOpacity, 1.0);
    const qreal inverse = 1.0 - alpha;
    return QColor(qRound(foreground.red() * alpha + background.red() * inverse),
                  qRound(foreground.green() * alpha + background.green() * inverse),
                  qRound(foreground.blue() * alpha + background.blue() * inverse));
}

inline QString rgbaCss(const QColor& color, int alpha) {
    return QStringLiteral("rgba(%1, %2, %3, %4)")
        .arg(color.red())
        .arg(color.green())
        .arg(color.blue())
        .arg(qBound(0, alpha, 255));
}

// createdAt 在数据层是 UTC 的 ISO-8601 字符串；展示时转换为本机时间。
inline QString formatCreatedAt(const QString& isoUtc) {
    const QDateTime dateTime = QDateTime::fromString(isoUtc, Qt::ISODate);
    if (!dateTime.isValid()) {
        return isoUtc;
    }
    return dateTime.toLocalTime().toString(QStringLiteral("yyyy年M月d日 HH:mm"));
}

inline QString formatDayRange(const QDate& start, const QDate& end) {
    if (!start.isValid() || !end.isValid()) {
        return {};
    }
    if (start.year() == end.year()) {
        return QStringLiteral("%1月%2日 — %3月%4日")
            .arg(start.month())
            .arg(start.day())
            .arg(end.month())
            .arg(end.day());
    }
    return QStringLiteral("%1年%2月%3日 — %4年%5月%6日")
        .arg(start.year())
        .arg(start.month())
        .arg(start.day())
        .arg(end.year())
        .arg(end.month())
        .arg(end.day());
}

inline QString percentText(double rate, int decimals = 0) {
    return QString::number(qBound(0.0, rate, 1.0) * 100.0, 'f', decimals) +
           QStringLiteral("%");
}

} // namespace studystreak::ui

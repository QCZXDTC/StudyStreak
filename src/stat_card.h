#pragma once

// 自定义统计卡片：圆角底纹 + 标题 + 大数字 + 单位 + 说明。
// 使用 QPainter 绘制，详情面板只负责设置数值。

#include <QColor>
#include <QString>
#include <QWidget>

namespace studystreak::ui {

class StatCard final : public QWidget {
    Q_OBJECT

public:
    StatCard(const QString& title, const QString& hint, const QColor& accent,
             QWidget* parent = nullptr);

    void setValue(int value);
    int value() const { return value_; }
    QString valueText() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString title_;
    QString hint_;
    QColor accent_;
    int value_ = 0;
};

} // namespace studystreak::ui

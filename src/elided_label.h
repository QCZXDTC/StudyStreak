#pragma once

// 单行 QLabel：按当前可用宽度在右侧省略长文本，
// 避免很长的习惯名称把主窗口/详情面板撑宽。

#include <QLabel>

namespace studystreak::ui {

class ElidedLabel final : public QLabel {
public:
    explicit ElidedLabel(QWidget* parent = nullptr);

    void setFullText(const QString& text);
    QString fullText() const { return fullText_; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void updateElidedText();

    QString fullText_;
};

} // namespace studystreak::ui

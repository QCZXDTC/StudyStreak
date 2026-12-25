#include "elided_label.h"

#include <QEvent>
#include <QFontMetrics>
#include <QResizeEvent>
#include <QSizePolicy>

namespace studystreak::ui {

ElidedLabel::ElidedLabel(QWidget* parent) : QLabel(parent) {
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    setTextFormat(Qt::PlainText);
}

void ElidedLabel::setFullText(const QString& text) {
    fullText_ = text;
    updateElidedText();
}

QSize ElidedLabel::sizeHint() const {
    return QSize(200, QLabel::sizeHint().height());
}

QSize ElidedLabel::minimumSizeHint() const {
    return QSize(0, QLabel::minimumSizeHint().height());
}

void ElidedLabel::resizeEvent(QResizeEvent* event) {
    QLabel::resizeEvent(event);
    updateElidedText();
}

void ElidedLabel::changeEvent(QEvent* event) {
    QLabel::changeEvent(event);
    if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange) {
        updateElidedText();
    }
}

void ElidedLabel::updateElidedText() {
    const QString visible =
        fontMetrics().elidedText(fullText_, Qt::ElideRight, qMax(0, width()));
    if (text() != visible) {
        setText(visible);
    }
    setToolTip(visible != fullText_ ? fullText_ : QString());
}

} // namespace studystreak::ui

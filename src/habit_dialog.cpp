#include "habit_dialog.h"

#include "validator.h"
#include "view_utils.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include <string>
#include <vector>

namespace studystreak::ui {
namespace {

// 只是输入框的物理长度保护（防止粘贴极大文本），真正的 1~20 字符规则在 validator 中。
constexpr int kNameInputHardLimit = 200;

void repolish(QWidget* widget) {
    widget->style()->unpolish(widget);
    widget->style()->polish(widget);
    widget->update();
}

} // namespace

HabitDialog::HabitDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("habitDialog"));
    setWindowTitle(QStringLiteral("新建习惯"));
    setModal(true);
    setFixedWidth(480);
    setSizeGripEnabled(false);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 22);
    root->setSpacing(14);

    eyebrowLabel_ = new QLabel(QStringLiteral("NEW HABIT"));
    eyebrowLabel_->setObjectName(QStringLiteral("dialogEyebrow"));
    root->addWidget(eyebrowLabel_);

    titleLabel_ = new QLabel(QStringLiteral("新建习惯"));
    titleLabel_->setObjectName(QStringLiteral("dialogTitle"));
    root->addWidget(titleLabel_);

    subtitleLabel_ = new QLabel(QStringLiteral("从一个小目标开始，坚持会留下痕迹。"));
    subtitleLabel_->setObjectName(QStringLiteral("dialogSubtitle"));
    root->addWidget(subtitleLabel_);

    auto* nameBlock = new QVBoxLayout;
    nameBlock->setSpacing(6);
    auto* nameLabel = new QLabel(QStringLiteral("习惯名称"));
    nameLabel->setObjectName(QStringLiteral("fieldLabel"));
    nameBlock->addWidget(nameLabel);

    nameEdit_ = new QLineEdit;
    nameEdit_->setObjectName(QStringLiteral("habitNameEdit"));
    nameEdit_->setPlaceholderText(QStringLiteral("例如：每天背 20 个单词"));
    // 不在这里截断为 20：超长输入需要由 validator 校验并在输入框下方给出红字错误。
    nameEdit_->setMaxLength(kNameInputHardLimit);
    nameEdit_->setClearButtonEnabled(true);
    nameEdit_->setAccessibleName(QStringLiteral("习惯名称"));
    connect(nameEdit_, &QLineEdit::textChanged, this, &HabitDialog::onNameChanged);
    nameBlock->addWidget(nameEdit_);

    errorLabel_ = new QLabel;
    errorLabel_->setObjectName(QStringLiteral("dialogErrorLabel"));
    errorLabel_->setWordWrap(true);
    errorLabel_->setVisible(false);
    nameBlock->addWidget(errorLabel_);
    root->addLayout(nameBlock);

    auto* selectorsRow = new QHBoxLayout;
    selectorsRow->setSpacing(16);

    // ---------- 图标 ----------
    auto* iconBlock = new QVBoxLayout;
    iconBlock->setSpacing(6);
    auto* iconLabel = new QLabel(QStringLiteral("图标"));
    iconLabel->setObjectName(QStringLiteral("fieldLabel"));
    iconBlock->addWidget(iconLabel);

    iconCombo_ = new QComboBox;
    iconCombo_->setObjectName(QStringLiteral("iconCombo"));
    iconCombo_->setAccessibleName(QStringLiteral("习惯图标"));
    iconCombo_->setMaxVisibleItems(10);
    iconCombo_->setMinimumHeight(40);
    iconCombo_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    iconCombo_->addItem(QStringLiteral("📚  阅读"), QStringLiteral("📚"));
    iconCombo_->addItem(QStringLiteral("💻  编程"), QStringLiteral("💻"));
    iconCombo_->addItem(QStringLiteral("🏃  运动"), QStringLiteral("🏃"));
    iconCombo_->addItem(QStringLiteral("🧘  冥想"), QStringLiteral("🧘"));
    iconCombo_->addItem(QStringLiteral("✍️  写作"), QStringLiteral("✍️"));
    iconCombo_->addItem(QStringLiteral("🎧  听力"), QStringLiteral("🎧"));
    iconCombo_->addItem(QStringLiteral("💧  喝水"), QStringLiteral("💧"));
    iconCombo_->addItem(QStringLiteral("🌙  早睡"), QStringLiteral("🌙"));
    iconBlock->addWidget(iconCombo_);
    iconBlock->addStretch(1);
    selectorsRow->addLayout(iconBlock, 1);

    // ---------- 颜色 ----------
    auto* colorBlock = new QVBoxLayout;
    colorBlock->setSpacing(6);
    auto* colorLabel = new QLabel(QStringLiteral("颜色"));
    colorLabel->setObjectName(QStringLiteral("fieldLabel"));
    colorBlock->addWidget(colorLabel);

    swatchLayout_ = new QHBoxLayout;
    swatchLayout_->setSpacing(8);
    swatchLayout_->setContentsMargins(0, 0, 0, 0);

    const QStringList baseColors = {QStringLiteral("#5B5CE2"), QStringLiteral("#0EA5A4"),
                                    QStringLiteral("#F97316"), QStringLiteral("#E44D7A"),
                                    QStringLiteral("#22A06B"), QStringLiteral("#8B5CF6")};
    const QStringList colorNames = {QStringLiteral("靛蓝"), QStringLiteral("青绿"),
                                    QStringLiteral("暖橙"), QStringLiteral("玫红"),
                                    QStringLiteral("翠绿"), QStringLiteral("紫罗兰")};

    colorGroup_ = new QButtonGroup(this);
    colorGroup_->setExclusive(true);
    for (int index = 0; index < baseColors.size(); ++index) {
        appendColorSwatch(baseColors.at(index), colorNames.at(index));
    }
    connect(colorGroup_, &QButtonGroup::idClicked, this, [this](int id) {
        if (id >= 0 && id < colors_.size()) {
            selectedColor_ = colors_.at(id);
        }
    });
    swatchLayout_->addStretch(1);
    colorBlock->addLayout(swatchLayout_);
    colorBlock->addStretch(1);
    selectorsRow->addLayout(colorBlock);

    root->addLayout(selectorsRow);
    root->addSpacing(2);

    // ---------- 底部按钮 ----------
    auto* footer = new QHBoxLayout;
    footer->setSpacing(10);
    footer->addStretch(1);

    cancelButton_ = new QPushButton(QStringLiteral("取消"));
    cancelButton_->setObjectName(QStringLiteral("dialogCancelButton"));
    cancelButton_->setCursor(Qt::PointingHandCursor);
    cancelButton_->setMinimumWidth(86);
    cancelButton_->setAutoDefault(false);
    cancelButton_->setDefault(false);
    connect(cancelButton_, &QPushButton::clicked, this, &QDialog::reject);
    footer->addWidget(cancelButton_);

    submitButton_ = new QPushButton(QStringLiteral("创建习惯"));
    submitButton_->setObjectName(QStringLiteral("dialogCreateButton"));
    submitButton_->setCursor(Qt::PointingHandCursor);
    submitButton_->setMinimumWidth(112);
    submitButton_->setDefault(true);
    connect(submitButton_, &QPushButton::clicked, this, &HabitDialog::onSubmitClicked);
    footer->addWidget(submitButton_);

    root->addLayout(footer);

    // 新建模式默认选中第一个颜色。
    selectColor(colors_.first());
}

void HabitDialog::setExistingNames(const QStringList& existingNames) {
    existingNames_ = existingNames;
}

QToolButton* HabitDialog::appendColorSwatch(const QString& colorHex, const QString& colorName) {
    auto* swatch = new QToolButton;
    swatch->setObjectName(QStringLiteral("colorSwatch"));
    swatch->setProperty("colorHex", colorHex);
    swatch->setAccessibleName(colorName);
    swatch->setToolTip(colorName);
    swatch->setCheckable(true);
    swatch->setFixedSize(28, 28);
    swatch->setCursor(Qt::PointingHandCursor);
    swatch->setStyleSheet(
        QStringLiteral("QToolButton { background-color: %1; border: 3px solid transparent; "
                       "border-radius: 14px; } "
                       "QToolButton:hover { border: 3px solid #C4C9D8; } "
                       "QToolButton:checked { border: 3px solid #1B2234; } "
                       "QToolButton:checked:hover { border: 3px solid #1B2234; }")
            .arg(colorHex));

    const int id = colors_.size();
    colors_.append(colorHex);
    colorGroup_->addButton(swatch, id);

    // 构造函数里最后才加 stretch；编辑模式新增“当前颜色”时需要插到 stretch 前面。
    if (swatchLayout_->count() > 0 &&
        swatchLayout_->itemAt(swatchLayout_->count() - 1)->spacerItem() != nullptr) {
        swatchLayout_->insertWidget(swatchLayout_->count() - 1, swatch);
    } else {
        swatchLayout_->addWidget(swatch);
    }
    swatch->show();
    return swatch;
}

void HabitDialog::selectColor(const QString& colorHex) {
    colorGroup_->setExclusive(false);
    for (QAbstractButton* button : colorGroup_->buttons()) {
        button->setChecked(false);
    }
    colorGroup_->setExclusive(true);

    if (colorHex.isEmpty()) {
        selectedColor_.clear();
        return;
    }

    int index = colors_.indexOf(colorHex);
    if (index < 0) {
        appendColorSwatch(colorHex, QStringLiteral("当前颜色"));
        index = colors_.size() - 1;
    }
    if (QAbstractButton* button = colorGroup_->button(index)) {
        button->setChecked(true);
    }
    selectedColor_ = colorHex;
}

void HabitDialog::setHabitToEdit(const studystreak::Habit& habit) {
    mode_ = Mode::Edit;
    setWindowTitle(QStringLiteral("编辑习惯"));
    eyebrowLabel_->setText(QStringLiteral("EDIT HABIT"));
    titleLabel_->setText(QStringLiteral("编辑习惯"));
    subtitleLabel_->setText(QStringLiteral("调整名称、图标或颜色，已有的打卡记录会继续保留。"));
    submitButton_->setText(QStringLiteral("保存修改"));
    submitButton_->setAccessibleName(QStringLiteral("保存修改"));

    nameEdit_->setText(qstr(habit.name));
    clearError();

    const QString icon = qstr(habit.icon);
    int iconIndex = iconCombo_->findData(icon);
    if (iconIndex < 0) {
        if (icon.isEmpty()) {
            iconCombo_->insertItem(0, QStringLiteral("✦  默认"), QString());
        } else {
            iconCombo_->addItem(icon + QStringLiteral("  当前图标"), icon);
        }
        iconIndex = iconCombo_->findData(icon);
    }
    iconCombo_->setCurrentIndex(iconIndex);
    selectColor(qstr(habit.color));

    errorLabel_->setVisible(false);
    nameEdit_->setProperty("invalid", false);
    repolish(nameEdit_);
    nameEdit_->setFocus();
}

QString HabitDialog::habitName() const {
    return qstr(validation::trimWhitespace(utf8(nameEdit_->text())));
}

QString HabitDialog::habitIcon() const {
    return iconCombo_->currentData().toString();
}

QString HabitDialog::habitColor() const {
    return selectedColor_;
}

void HabitDialog::showError(const QString& message) {
    errorLabel_->setText(message);
    errorLabel_->setVisible(true);
    nameEdit_->setProperty("invalid", true);
    repolish(nameEdit_);
    nameEdit_->setFocus();
}

void HabitDialog::clearError() {
    errorLabel_->setVisible(false);
    nameEdit_->setProperty("invalid", false);
    repolish(nameEdit_);
}

void HabitDialog::onNameChanged() {
    if (!errorLabel_->isVisible() && !nameEdit_->property("invalid").toBool()) {
        return;
    }
    clearError();
}

void HabitDialog::onSubmitClicked() {
    std::vector<std::string> names;
    names.reserve(static_cast<std::size_t>(existingNames_.size()));
    for (const QString& name : existingNames_) {
        names.push_back(utf8(name));
    }

    const validation::TextValidationResult result =
        validation::validateHabitName(utf8(nameEdit_->text()), names);
    if (!result.ok) {
        showError(qstr(result.error));
        return;
    }

    clearError();
    accept();
}

} // namespace studystreak::ui

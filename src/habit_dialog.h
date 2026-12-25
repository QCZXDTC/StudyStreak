#pragma once

// 新建/编辑习惯共用的表单对话框。
// 只负责收集输入、展示校验错误并返回字段；不直接访问 DataManager。

#include "models.h"

#include <QDialog>
#include <QString>
#include <QStringList>

class QButtonGroup;
class QComboBox;
class QHBoxLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;

namespace studystreak::ui {

class HabitDialog final : public QDialog {
    Q_OBJECT

public:
    explicit HabitDialog(QWidget* parent = nullptr);

    // 新建时的其他习惯名称，用于重名校验；编辑时调用方需排除正在编辑的习惯自身。
    void setExistingNames(const QStringList& existingNames);
    // 切换为编辑模式并回填名称、图标、颜色；标题/按钮文字同步改为“编辑”。
    void setHabitToEdit(const studystreak::Habit& habit);
    bool isEditMode() const noexcept { return mode_ == Mode::Edit; }

    QString habitName() const;
    QString habitIcon() const;
    QString habitColor() const;

private slots:
    void onSubmitClicked();
    void onNameChanged();

private:
    enum class Mode { Create, Edit };

    QToolButton* appendColorSwatch(const QString& colorHex, const QString& colorName);
    void selectColor(const QString& colorHex);
    void showError(const QString& message);
    void clearError();

    QLabel* eyebrowLabel_ = nullptr;
    QLabel* titleLabel_ = nullptr;
    QLabel* subtitleLabel_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QComboBox* iconCombo_ = nullptr;
    QButtonGroup* colorGroup_ = nullptr;
    QHBoxLayout* swatchLayout_ = nullptr;
    QLabel* errorLabel_ = nullptr;
    QPushButton* submitButton_ = nullptr;
    QPushButton* cancelButton_ = nullptr;
    QStringList colors_;
    QString selectedColor_;
    QStringList existingNames_;
    Mode mode_ = Mode::Create;
};

} // namespace studystreak::ui

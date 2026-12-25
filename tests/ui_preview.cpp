// 开发用截图预览工具（不属于应用本体）：
//   在临时目录生成带历史打卡的示例数据，打开 MainWindow 并保存 PNG，便于视觉检查。
// 用法：studystreak_ui_preview <main.png> [new-habit-dialog.png] [edit-dialog.png] [archive.png]

#include "archived_habits_dialog.h"
#include "data_manager.h"
#include "date_utils.h"
#include "habit_dialog.h"
#include "habit_list_model.h"
#include "main_window.h"
#include "stat_card.h"

#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QLabel>
#include <QListView>
#include <QPixmap>
#include <QPushButton>
#include <QTextStream>
#include <QStyle>
#include <QStyleFactory>
#include <QStringList>
#include <QTimer>
#include <QWidget>

#include <chrono>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {

namespace fs = std::filesystem;

void pumpEvents(int milliseconds) {
    QEventLoop loop;
    QTimer::singleShot(milliseconds, &loop, &QEventLoop::quit);
    loop.exec();
}

void applyStyle(QApplication& app) {
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPointSize(10);
    app.setFont(font);
    QFile styleFile(QStringLiteral(":/assets/styles.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
    }
}

struct TempDataDirectory {
    fs::path directory;

    TempDataDirectory() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        directory = fs::temp_directory_path() /
                    ("studystreak_preview_" + std::to_string(stamp));
        std::error_code ec;
        fs::create_directories(directory, ec);
        ok = !ec && fs::is_directory(directory);
    }

    ~TempDataDirectory() {
        std::error_code ignored;
        fs::remove_all(directory, ignored);
    }

    TempDataDirectory(const TempDataDirectory&) = delete;
    TempDataDirectory& operator=(const TempDataDirectory&) = delete;

    bool ok = false;
};

bool seedCheckIns(studystreak::DataManager& manager, qint64 habitId, const QDate& today,
                  std::initializer_list<int> offsets) {
    for (const int offset : offsets) {
        const QString date = today.addDays(-offset).toString(QStringLiteral("yyyy-MM-dd"));
        if (!manager.addCheckIn(habitId, date.toStdString())) {
            return false;
        }
    }
    return true;
}

QString rectText(const QRect& rect) {
    return QStringLiteral("%1,%2 %3x%4")
        .arg(rect.x()).arg(rect.y()).arg(rect.width()).arg(rect.height());
}

QString sizeText(const QSize& size) {
    return QStringLiteral("%1x%2").arg(size.width()).arg(size.height());
}

void inspectLayout(QWidget* root, const QString& tag) {
    QTextStream out(stdout);
    out << "\n=== layout inspect: " << tag << " root=" << rectText(root->rect()) << " ===\n";
    const QStringList names = {
        QStringLiteral("topBar"),         QStringLiteral("appTitle"),
        QStringLiteral("newHabitButton"), QStringLiteral("searchEdit"),
        QStringLiteral("sortCombo"),      QStringLiteral("sidebarPanel"),
        QStringLiteral("sidebarTitle"),   QStringLiteral("habitCountLabel"),
        QStringLiteral("habitListView"),  QStringLiteral("detailPanel"),
        QStringLiteral("detailNameLabel"), QStringLiteral("detailCreatedLabel"),
        QStringLiteral("detailIconLabel"), QStringLiteral("currentStatCard"),
        QStringLiteral("longestStatCard"), QStringLiteral("totalStatCard"),
        QStringLiteral("heatmapCard"),    QStringLiteral("heatmapTitle"),
        QStringLiteral("heatmapRangeLabel"), QStringLiteral("completionRateLabel"),
        QStringLiteral("checkInHeatmap"), QStringLiteral("checkInButton"),
        QStringLiteral("editHintLabel"),  QStringLiteral("editButton"),
        QStringLiteral("deleteButton"),   QStringLiteral("statusPathLabel"),
        QStringLiteral("statusSavedLabel"), QStringLiteral("detailContentPage"),
        QStringLiteral("archivedButton")};
    for (const QString& name : names) {
        QWidget* widget = root->findChild<QWidget*>(name);
        if (widget == nullptr) {
            out << name << ": <missing>\n";
            continue;
        }
        const QRect rect(widget->mapTo(root, QPoint(0, 0)), widget->size());
        out << widget->metaObject()->className() << " " << name << ": " << rectText(rect)
            << " visible=" << (widget->isVisible() ? "yes" : "no")
            << " hint=" << sizeText(widget->sizeHint())
            << " minHint=" << sizeText(widget->minimumSizeHint());
        if (auto* label = qobject_cast<QLabel*>(widget)) {
            const QString text = label->text();
            out << " textW=" << label->fontMetrics().horizontalAdvance(text)
                << " text=" << (text.size() > 34 ? text.left(34) + QStringLiteral("…") : text);
        } else if (auto* button = qobject_cast<QPushButton*>(widget)) {
            out << " text=" << button->text()
                << " enabled=" << (button->isEnabled() ? "yes" : "no");
        } else if (auto* combo = qobject_cast<QComboBox*>(widget)) {
            out << " text=" << combo->currentText();
        } else if (auto* card = qobject_cast<studystreak::ui::StatCard*>(widget)) {
            out << " value=" << card->valueText();
        } else if (auto* view = qobject_cast<QListView*>(widget)) {
            out << " rows=" << (view->model() ? view->model()->rowCount() : -1);
        }
        out << "\n";
    }
    out.flush();
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    applyStyle(app);

    const QStringList arguments = QCoreApplication::arguments();
    const QString mainOutput = arguments.value(1, QStringLiteral("ui-preview.png"));
    const QString dialogOutput = arguments.value(2);
    const QString editOutput = arguments.value(3);
    const QString archiveOutput = arguments.value(4);

    TempDataDirectory dataDirectory;
    if (!dataDirectory.ok) {
        return 2;
    }

    studystreak::DataManager manager(dataDirectory.directory / "data.json");
    if (!manager.load().ok()) {
        return 3;
    }

    const QDate today = QDate::fromString(
        QString::fromStdString(studystreak::date::todayLocalIso()), Qt::ISODate);
    if (!today.isValid()) {
        return 4;
    }

    // 为演示截图准备有层次的历史记录：
    //   背单词：最近 7 天连续（含今天）；刷算法题：最近 3 天且今天未打；
    //   每日阅读（默认选中）：两段连续记录，共 9 天，今天已打卡。
    const bool seeded =
        seedCheckIns(manager, 1, today, {6, 5, 4, 3, 2, 1, 0}) &&
        seedCheckIns(manager, 2, today, {3, 2, 1}) &&
        seedCheckIns(manager, 3, today, {15, 14, 13, 12, 4, 3, 2, 1, 0});
    if (!seeded) {
        return 5;
    }

    studystreak::ui::MainWindow window(manager);
    window.show();
    pumpEvents(180);

    if (qEnvironmentVariableIsSet("STUDYSTREAK_PREVIEW_INSPECT")) {
        inspectLayout(&window, QStringLiteral("default 1180x760"));
        window.resize(900, 600);
        pumpEvents(150);
        inspectLayout(&window, QStringLiteral("minimum 900x600"));
        window.resize(1180, 760);
        pumpEvents(150);
    }

    const QFileInfo mainInfo(mainOutput);
    QDir().mkpath(mainInfo.absolutePath());
    if (!window.grab().save(mainOutput)) {
        return 6;
    }

    if (!dialogOutput.isEmpty()) {
        studystreak::ui::HabitDialog dialog(&window);
        dialog.show();
        pumpEvents(120);
        const QFileInfo dialogInfo(dialogOutput);
        QDir().mkpath(dialogInfo.absolutePath());
        if (!dialog.grab().save(dialogOutput)) {
            return 7;
        }
        dialog.close();
    }

    if (!editOutput.isEmpty()) {
        const auto habitToEdit = manager.habitById(1);
        if (!habitToEdit.has_value()) {
            return 8;
        }
        QStringList otherNames;
        for (const studystreak::Habit& habit : manager.listHabits(true)) {
            if (habit.id != 1) {
                otherNames.append(QString::fromStdString(habit.name));
            }
        }
        studystreak::ui::HabitDialog editDialog(&window);
        editDialog.setExistingNames(otherNames);
        editDialog.setHabitToEdit(*habitToEdit);
        editDialog.show();
        pumpEvents(120);
        const QFileInfo editInfo(editOutput);
        QDir().mkpath(editInfo.absolutePath());
        if (!editDialog.grab().save(editOutput)) {
            return 9;
        }
        editDialog.close();
    }

    if (!archiveOutput.isEmpty()) {
        // 主截图完成后再归档一个示例习惯，展示归档页面的行、恢复/彻底删除按钮。
        if (!manager.archiveHabit(2)) {
            return 10;
        }
        std::vector<studystreak::ui::ArchivedHabitView> views;
        for (const studystreak::Habit& habit : manager.listHabits(true)) {
            if (!habit.archived) {
                continue;
            }
            studystreak::ui::ArchivedHabitView view;
            view.habit = habit;
            view.checkInCount = static_cast<int>(manager.listCheckIns(habit.id).size());
            views.push_back(std::move(view));
        }
        studystreak::ui::ArchivedHabitsDialog archiveDialog(&window);
        archiveDialog.setHabits(views);
        archiveDialog.show();
        pumpEvents(120);
        const QFileInfo archiveInfo(archiveOutput);
        QDir().mkpath(archiveInfo.absolutePath());
        if (!archiveDialog.grab().save(archiveOutput)) {
            return 11;
        }
        archiveDialog.close();
    }

    // 仅开发时使用：设置 STUDYSTREAK_PREVIEW_HOLD_MS 可让预览窗口停留，供无障碍检查/截图。
    const int holdMs = qEnvironmentVariableIntValue("STUDYSTREAK_PREVIEW_HOLD_MS");
    if (holdMs > 0) {
        pumpEvents(holdMs);
    }

    return 0;
}

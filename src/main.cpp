#include "data_manager.h"
#include "main_window.h"

#include <QApplication>
#include <QCoreApplication>
#include <QFile>
#include <QFont>
#include <QMessageBox>
#include <QStyle>
#include <QStyleFactory>

namespace {

void applyStudyStreakStyle(QApplication& app) {
    // Fusion 让 Windows 与后续其他平台的控件绘制更一致，也便于 QSS 定制。
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    QFont appFont(QStringLiteral("Microsoft YaHei UI"));
    appFont.setPointSize(10);
    app.setFont(appFont);

    QFile styleFile(QStringLiteral(":/assets/styles.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
    }
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("StudyStreak"));
    QCoreApplication::setApplicationName(QStringLiteral("StudyStreak"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));

    applyStudyStreakStyle(app);

    // 数据仓库位于栈上，生命周期覆盖整个事件循环；MainWindow 只持有它的引用。
    studystreak::DataManager dataManager;
    const studystreak::LoadResult result = dataManager.load();
    if (!result.ok()) {
        QMessageBox::critical(nullptr, QStringLiteral("StudyStreak 无法启动"),
                              QString::fromStdString(result.message));
        return 1;
    }
    if (result.status == studystreak::LoadStatus::RecoveredFromCorrupt) {
        QMessageBox::warning(nullptr, QStringLiteral("数据文件已恢复"),
                             QString::fromStdString(result.message));
    }

    studystreak::ui::MainWindow window(dataManager);
    window.show();
    return app.exec();
}

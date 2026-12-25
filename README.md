# StudyStreak

学习打卡 / 习惯追踪器课程项目 · **C++17 · Qt 6 Widgets · CMake · 本地 JSON**

## 1. 项目简介

StudyStreak 是一款本地学习习惯追踪桌面应用，通过每日打卡、连续天数统计和近 30 天热力图，帮助使用者养成并坚持学习习惯。

## 2. 功能截图占位符

提交作业前，建议在 Windows 实机运行程序并截取以下界面。下表是截图占位清单，标注了每个位置应放的画面；现有参考图的链接见“已附参考预览”。

| 占位符 | 建议截取的界面 | 截图应展示的内容 |
|---|---|---|
| `[截图 1：主窗口]` | 主窗口全貌 | 顶部工具栏、左侧习惯列表、右侧当前习惯详情、三张统计卡片、近 30 天热力图和底部状态栏；至少选中一个已打卡的习惯 |
| `[截图 2：新建习惯]` | “新建习惯”对话框 | 填好名称、图标和颜色后的表单，能看到标题、取消按钮和创建按钮 |
| `[截图 3：编辑与校验错误]` | “编辑习惯”对话框 | 回填原名称、图标、颜色，并故意输入超长或重名名称，展示输入框下方红色错误提示 |
| `[截图 4：已归档习惯]` | “已归档习惯”页面 | 至少一条归档记录，显示图标、名称、创建时间、打卡条数以及“恢复”“彻底删除”按钮 |
| `[截图 5：取消打卡确认]` | 今日打卡后的取消确认框 | 标题“取消打卡”、日期、“再想想”和“确认取消”，体现二次确认 |
| `[截图 6：彻底删除确认]` | 归档页的二次确认框 | 明确显示“该习惯的 N 条打卡记录将一并删除且无法恢复。”以及“取消”“彻底删除” |

**已附参考预览**（Release 预览工具生成，只使用临时演示数据）：

- [主窗口预览](docs/screenshots/main-window.png)
- [新建习惯对话框预览](docs/screenshots/new-habit-dialog.png)
- [编辑习惯对话框预览](docs/screenshots/edit-habit-dialog.png)
- [已归档习惯页面预览](docs/screenshots/archived-habits.png)

## 3. 环境要求

| 项目 | 要求 |
|---|---|
| 操作系统 | Windows 10 22H2 x64 或 Windows 11 x64 |
| 编译器 | Visual Studio 2022 或更新版本，安装“使用 C++ 的桌面开发”工作负载，使用 MSVC v143 或更新的 x64 工具集，支持 C++17 |
| CMake | **3.22 或更高**；界面测试用的 `ENVIRONMENT_MODIFICATION` 属性要求 3.22。已用 CMake 4.3.2 验证 |
| Qt | **Qt 6.8.3**，组件 `Widgets`（应用）和 `Test`（仅测试），套件 `MSVC 2022 64-bit`，即 `msvc2022_64` |
| Git | 任意较新版本，仅用于克隆仓库 |

本机实际验证环境为 **MSVC 19.51（Visual Studio 2026 生成器）、CMake 4.3.2、Qt 6.8.3 `msvc2022_64`**，Debug/Release 均通过。下面命令以 Visual Studio 2022 的生成器 `"Visual Studio 17 2022"` 为例；若本机只安装了更新版本，请把 `-G` 改为 `cmake --help` 中列出的实际生成器名称。

不需要 Ninja、vcpkg、Conan、Python 或数据库服务。Qt 需要预先安装；配置、编译、测试和运行时不需要联网。仓库不包含 Qt 安装包或本地验证用的 `.qt/`、`.tools/` 目录。

## 4. 编译运行步骤

以下命令从**克隆代码前**所在的目录开始。把 `YOUR_REPO_URL` 替换成实际 Git 仓库地址，把 `C:/Qt/6.8.3/msvc2022_64`（PATH 中为 `C:\Qt\6.8.3\msvc2022_64`）替换成本机 Qt 6.8.3 `msvc2022_64` 安装目录。

### 4.1 PowerShell（Windows PowerShell 5.1 或 PowerShell 7）

```powershell
git clone YOUR_REPO_URL StudyStreak
Set-Location StudyStreak
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"
cmake --build build --config Release
$env:Path = "C:\Qt\6.8.3\msvc2022_64\bin;$env:Path"
.\build\Release\StudyStreak.exe
```

### 4.2 命令提示符（cmd.exe）

```bat
git clone YOUR_REPO_URL StudyStreak
cd /d StudyStreak
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64"
cmake --build build --config Release
set "PATH=C:\Qt\6.8.3\msvc2022_64\bin;%PATH%"
build\Release\StudyStreak.exe
```

成功标志：配置阶段出现 `Configuring done`、`Generating done`，构建阶段生成 `build\Release\StudyStreak.exe`，随后显示 StudyStreak 主窗口。首次启动若没有数据文件，会自动创建数据目录和 3 个示例习惯。

`PATH` 的设置只影响当前终端窗口，作用是让程序找到 `Qt6Core.dll`、`Qt6Gui.dll`、`Qt6Widgets.dll` 和平台插件。Qt 或 CMake 安装在其他位置时，需同步替换命令中的路径。若 MSBuild 并行构建偶发失败，可在 `cmake --build` 命令末尾加 `-- /m:1` 重试。

### 4.3 Debug、测试与可选开关

```powershell
cmake --build build --config Debug
ctest --test-dir build -C Release --output-on-failure
ctest --test-dir build -C Debug --output-on-failure
```

Debug 版程序位于 `build\Debug\StudyStreak.exe`；运行前同样把 Qt 的 `bin` 加入当前终端的 `PATH`。`ctest` 会给 UI 测试自动设置 `QT_QPA_PLATFORM=offscreen`、Qt `bin` 路径及测试临时目录，不需要手动设置。

只想编译应用、不编译测试和截图工具时，在配置命令末尾加 `-DBUILD_TESTING=OFF`（默认是 `ON`）；此开关不影响应用运行，但 Qt `Test` 组件的检查仅在开启测试时执行。

本次交付在 Debug、Release 两个配置下的最终测试结果：

| 测试套件 | 结果 |
|---|---|
| `studystreak_streak_tests` | 20/20 用例，69 项检查 |
| `studystreak_validator_tests` | 7/7 用例，41 项检查 |
| `studystreak_data_manager_tests` | 12/12 用例，285 项检查 |
| `studystreak_ui_tests` | 13 个功能用例全部通过（QtTest 共 15 项，含初始化和清理） |

### 4.4 生成独立运行目录（可选）

```powershell
cmake --install build --config Release --prefix C:/StudyStreakDist
C:\StudyStreakDist\bin\StudyStreak.exe
```

`cmake --install` 会调用 `windeployqt`，把 Qt DLL、平台插件等放入 `bin`、`plugins` 子目录；`--prefix` 使用绝对路径。复制到其他电脑时可整体复制该目录；若目标电脑没有 VC++ 2015–2022 x64 运行库，需要安装对应的 Microsoft Visual C++ Redistributable。用户数据不会写入安装目录，见第 7 节。

### 4.5 VS Code `tasks.json` 参考（可选）

保存为 `.vscode/tasks.json`，并把 Qt 路径改成自己的安装位置。该文件是可选示例，仓库默认不包含。

```json
{
  "version": "2.0.0",
  "options": { "cwd": "${workspaceFolder}" },
  "tasks": [
    {
      "label": "StudyStreak: configure",
      "type": "shell",
      "command": "cmake",
      "args": ["-S", ".", "-B", "build", "-G", "Visual Studio 17 2022", "-A", "x64", "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64"],
      "problemMatcher": []
    },
    {
      "label": "StudyStreak: build (Release)",
      "type": "shell",
      "command": "cmake",
      "args": ["--build", "build", "--config", "Release"],
      "dependsOn": "StudyStreak: configure",
      "group": { "kind": "build", "isDefault": true },
      "problemMatcher": ["$msCompile"]
    },
    {
      "label": "StudyStreak: test",
      "type": "shell",
      "command": "ctest",
      "args": ["--test-dir", "build", "-C", "Release", "--output-on-failure"],
      "dependsOn": "StudyStreak: build (Release)",
      "problemMatcher": []
    },
    {
      "label": "StudyStreak: run",
      "type": "process",
      "command": "${workspaceFolder}/build/Release/StudyStreak.exe",
      "dependsOn": "StudyStreak: build (Release)",
      "options": { "env": { "PATH": "C:/Qt/6.8.3/msvc2022_64/bin;${env:PATH}" } },
      "problemMatcher": []
    }
  ]
}
```

## 5. 项目结构说明

```text
StudyStreak/
├── .gitignore
├── CMakeLists.txt
├── README.md
├── assets/
│   ├── icons/
│   │   └── chevron-down.png
│   └── styles.qss
├── docs/
│   ├── AI协作开发说明.md
│   ├── 常见编译报错速查表.md
│   └── screenshots/
│       ├── archived-habits.png
│       ├── edit-habit-dialog.png
│       ├── main-window.png
│       └── new-habit-dialog.png
├── third_party/
│   └── nlohmann/
│       ├── json.hpp
│       ├── LICENSE.MIT
│       └── README.md
├── src/
│   ├── main.cpp
│   ├── models.h
│   ├── date_utils.h
│   ├── date_utils.cpp
│   ├── validator.h
│   ├── validator.cpp
│   ├── statistics.h
│   ├── statistics.cpp
│   ├── data_manager.h
│   ├── data_manager.cpp
│   ├── view_utils.h
│   ├── elided_label.h
│   ├── elided_label.cpp
│   ├── habit_list_model.h
│   ├── habit_list_model.cpp
│   ├── habit_item_delegate.h
│   ├── habit_item_delegate.cpp
│   ├── stat_card.h
│   ├── stat_card.cpp
│   ├── checkin_heatmap.h
│   ├── checkin_heatmap.cpp
│   ├── habit_detail_widget.h
│   ├── habit_detail_widget.cpp
│   ├── habit_dialog.h
│   ├── habit_dialog.cpp
│   ├── archived_habits_dialog.h
│   ├── archived_habits_dialog.cpp
│   ├── main_window.h
│   └── main_window.cpp
└── tests/
    ├── test_streak.cpp
    ├── test_validator.cpp
    ├── test_data_manager.cpp
    ├── test_ui.cpp
    └── ui_preview.cpp
```

| 文件 | 作用 |
|---|---|
| [CMakeLists.txt](CMakeLists.txt) | CMake 配置：Qt 6.8、C++17、`studystreak_data` / `studystreak_ui` 静态库、应用、资源、四个测试目标和预览工具，以及安装部署脚本 |
| [README.md](README.md) | 本交付文档 |
| [.gitignore](.gitignore) | 忽略构建目录、本地 Qt/工具、IDE 文件、临时文件等，不把本机环境提交进仓库 |
| [docs/AI协作开发说明.md](docs/AI协作开发说明.md) | 可直接用于作业报告的 AI 协作说明（约 200 字） |
| [docs/常见编译报错速查表.md](docs/常见编译报错速查表.md) | Qt 6 + CMake + MSVC 常见报错、原因与处理命令 |
| [docs/screenshots/main-window.png](docs/screenshots/main-window.png) | 主窗口参考预览图 |
| [docs/screenshots/new-habit-dialog.png](docs/screenshots/new-habit-dialog.png) | 新建习惯对话框参考预览图 |
| [docs/screenshots/edit-habit-dialog.png](docs/screenshots/edit-habit-dialog.png) | 编辑习惯对话框参考预览图 |
| [docs/screenshots/archived-habits.png](docs/screenshots/archived-habits.png) | 已归档习惯页面参考预览图 |
| [assets/styles.qss](assets/styles.qss) | 全局 QSS 主题，由 Qt 资源系统嵌入程序 |
| [assets/icons/chevron-down.png](assets/icons/chevron-down.png) | 下拉框箭头图标，同样嵌入 Qt 资源 |
| [third_party/nlohmann/json.hpp](third_party/nlohmann/json.hpp) | 随源码分发的 nlohmann/json v3.11.3 单头文件 |
| [third_party/nlohmann/LICENSE.MIT](third_party/nlohmann/LICENSE.MIT) | nlohmann/json 的 MIT 许可证原文 |
| [third_party/nlohmann/README.md](third_party/nlohmann/README.md) | 记录所内置 json.hpp 的版本、来源、大小和 SHA-256 |
| [src/main.cpp](src/main.cpp) | 程序入口：创建 QApplication、设置 Fusion 与全局样式、`DataManager::load()`、错误/恢复提示，注入并显示 `MainWindow` |
| [src/models.h](src/models.h) | 共享数据结构：`HabitId`、`Habit`、`CheckInRecord`、`HabitStats`，不依赖 Qt 或 JSON |
| [src/date_utils.h](src/date_utils.h) / [date_utils.cpp](src/date_utils.cpp) | 声明/实现日期工具：严格解析 `YYYY-MM-DD`、转整数日序号、取得本机当天日期 |
| [src/validator.h](src/validator.h) / [validator.cpp](src/validator.cpp) | 声明/实现纯 C++ 输入校验：Unicode 去首尾空白、按码点计数、习惯名非空/1–20 字符/重名、打卡日期合法且不晚于今天 |
| [src/statistics.h](src/statistics.h) / [statistics.cpp](src/statistics.cpp) | 声明/实现纯函数统计：当前连续、历史最长连续、累计打卡和近 30 天完成率 |
| [src/data_manager.h](src/data_manager.h) / [data_manager.cpp](src/data_manager.cpp) | 声明/实现数据仓库：习惯与打卡 CRUD、名称/日期校验、唯一约束、默认路径、JSON 读写、首次示例数据、损坏备份恢复与原子保存 |
| [src/view_utils.h](src/view_utils.h) | UI 共用转换工具：QString/UTF-8、颜色混合、创建时间/日期范围/百分比格式化 |
| [src/elided_label.h](src/elided_label.h) / [elided_label.cpp](src/elided_label.cpp) | 单行省略标签，解决长名称显示不下时挤压布局的问题 |
| [src/habit_list_model.h](src/habit_list_model.h) / [habit_list_model.cpp](src/habit_list_model.cpp) | `HabitListModel`（把数据转成带统计的行快照）和 `HabitFilterProxyModel`（名称过滤、三种排序） |
| [src/habit_item_delegate.h](src/habit_item_delegate.h) / [habit_item_delegate.cpp](src/habit_item_delegate.cpp) | 自定义列表行绘制：图标、名称、完成率、连续天数徽章和选中状态 |
| [src/stat_card.h](src/stat_card.h) / [stat_card.cpp](src/stat_card.cpp) | 自绘统计卡片，显示标题、数值和提示文字 |
| [src/checkin_heatmap.h](src/checkin_heatmap.h) / [checkin_heatmap.cpp](src/checkin_heatmap.cpp) | 自绘 3×15 热力图：近 30 天统计格、15 个禁用未来格、日期提示与点击信号 |
| [src/habit_detail_widget.h](src/habit_detail_widget.h) / [habit_detail_widget.cpp](src/habit_detail_widget.cpp) | 右侧详情面板：名称、创建时间、统计卡片、完成率、热力图、今日打卡/取消、编辑/删除按钮；共用的取消打卡确认函数 |
| [src/habit_dialog.h](src/habit_dialog.h) / [habit_dialog.cpp](src/habit_dialog.cpp) | 新建/编辑共用表单：名称、图标、颜色，编辑回填，输入框下方行内校验提示 |
| [src/archived_habits_dialog.h](src/archived_habits_dialog.h) / [archived_habits_dialog.cpp](src/archived_habits_dialog.cpp) | 已归档习惯页面：显示历史条数，发出恢复/彻底删除请求，永久删除二次确认 |
| [src/main_window.h](src/main_window.h) / [main_window.cpp](src/main_window.cpp) | 主窗口组装与交互编排：工具栏、列表、详情、归档入口、状态栏、所有写操作和统一刷新 |
| [tests/test_streak.cpp](tests/test_streak.cpp) | 连续/最长/累计/完成率纯函数测试，20 个用例 |
| [tests/test_validator.cpp](tests/test_validator.cpp) | 名称与日期校验测试，7 个用例（中文、emoji、空白、重名、非法 UTF-8、未来日期等） |
| [tests/test_data_manager.cpp](tests/test_data_manager.cpp) | DataManager 测试，12 个用例（CRUD、持久化、外键、失败回滚、损坏恢复、版本保护等） |
| [tests/test_ui.cpp](tests/test_ui.cpp) | 13 个 QtTest 功能用例：新建/编辑/删除/归档/搜索/排序/热力图/快速点击，以及销毁窗口并从磁盘重载的验收回归 |
| [tests/ui_preview.cpp](tests/ui_preview.cpp) | 开发用截图与布局检查工具，不属于正式应用功能或安装目标 |

> 命名提示：不要新增 `ui_*.h` 头文件。Qt AutoUic 会把这类 `#include` 当成 `.ui` 生成文件；本项目曾因此触发编译错误，所以主窗口和工具头文件分别命名为 `main_window.h`、`view_utils.h`。

## 6. 核心功能说明

### 6.1 增删改查操作

| 操作 | 操作步骤 | 行为 |
|---|---|---|
| 增：习惯 | 点击顶部“+ 新建习惯”，填写名称并选择图标、颜色，点击创建 | 新习惯立即保存并出现在主列表、被自动选中；名称规则见下文 |
| 增：打卡 | 点击详情页“今日打卡”，或点击热力图中近 30 天内未打卡的日期 | 今日打卡新增当天记录；点击过去日期是补打卡；同一习惯同一天最多一条 |
| 删：归档 | 点击详情页“删除”，在确认框确认 | 默认的“删除”是软删除：设置 `archived=true`，从主列表移除，但保留所有打卡历史和统计 |
| 删：彻底删除 | 从侧边栏“已归档习惯（N）”进入，找到习惯后点“彻底删除”，再次确认 | 只有点击确认框中的“彻底删除”才会级联删除该习惯及其全部打卡；取消或按 ESC 不删除 |
| 恢复 | 在“已归档习惯”页面点击“恢复” | 习惯回到主列表并被自动选中，历史记录仍在 |
| 改：习惯 | 双击左侧列表项，或点击详情页“编辑”，修改名称、图标或颜色后保存 | 列表、详情和归档页同步刷新；`id`、创建时间和全部打卡记录不变 |
| 改：打卡状态 | 已打卡后点击“取消打卡”，或在热力图点击已打卡日期并选择“确认取消”；之后可重新补打 | 取消必须二次确认，默认按钮是“再想想”；取消后按钮、统计卡片、热力图、列表徽章和排序立即更新 |
| 查：详情 | 单击左侧任一习惯 | 右侧显示名称、创建时间、当前连续/最长连续/累计打卡、完成率和近 30 天热力图 |
| 查：搜索与排序 | 在搜索框输入名称片段；在排序框选择“创建时间 · 最新”“连续天数 · 最多”或“完成率 · 最高” | 列表实时过滤和重排，选中项尽量保持；搜索词只匹配当前未归档习惯，归档记录在归档页查看 |
| 查：归档 | 点击侧边栏“已归档习惯（N）” | 每行显示图标、名称、创建时间、打卡记录数以及恢复/彻底删除按钮 |

**名称规则**：原始输入去除首尾 ASCII 与 Unicode 空白后必须非空，长度为 1–20 个 Unicode 码点（中文、emoji 各算 1 个字符，不是按 UTF-8 字节数）。同一用户下的其他习惯（包括已归档习惯）不能重名；比较前双方都去除首尾空白，编辑自身时排除自己的旧名称，比较区分大小写。校验失败时名称输入框下方显示红色中文错误，不弹窗，开始修改后错误消失；UI 和 DataManager 调用同一个 validator。

**日期规则**：打卡日期必须是合法的 `YYYY-MM-DD` 公历日期，且不能晚于本机今天；同一 `(habitId, date)` 只能有一条记录。热力图前 30 格是 `[today-29, today]`，第三行 15 格为未来日期，置灰、不可点击，仅提示“未来日期不可打卡，明天再来吧”。当前界面不提供打卡备注或直接修改打卡日期的表单，备注字段存在于数据模型和数据层 API 中。

### 6.2 连续天数怎么算

把每个合法且不晚于 `today` 的打卡日期转成整数日序号，去重并按日期排序；非法日期、重复日期和未来日期不参与统计。**当前连续天数**从今天向前数：若今天已打卡，就从今天起连续计数；若今天还没打卡，则不算断签，从昨天起向前数；若今天和昨天都没有记录，结果为 0。**历史最长连续天数**在所有不晚于今天的有效记录中找最长的一段“相邻自然日”；**累计打卡天数**是这些有效日期的去重数量；**近 30 天完成率**是 `[today-29, today]` 共 30 个自然日中有有效打卡的天数除以 30（范围 0.0–1.0）。连续按自然日判断，缺少任意一天即断签，不按每周计划日折算；因为日期直接转整数日序号而不是经 `mktime` 转时间戳，跨月、跨年、闰年及夏令时切换都不影响连续性判定。

## 7. 数据存储位置说明

### 7.1 文件在哪里

Windows 默认位置：

```text
%APPDATA%\StudyStreak\data.json
```

即 `C:\Users\<用户名>\AppData\Roaming\StudyStreak\data.json`。程序在 [data_manager.cpp](src/data_manager.cpp) 的 `DataManager::defaultDataFilePath()` 中用 `SHGetKnownFolderPath(FOLDERID_RoamingAppData)` 取得该目录，再拼接固定的 `StudyStreak\data.json`；不读取或写入安装目录、构建目录和 `docs`。项目定位为 Windows 10/11 桌面应用，COM 路径不可用时还有 `APPDATA`、POSIX XDG/HOME 和临时目录的回退代码；非 Windows 分支未作为交付环境验证。自动化测试全部使用临时目录，不会触碰真实用户数据。

### 7.2 文件格式

UTF-8 明文 JSON，当前 `schemaVersion` 为 1；示例（仅展示一个习惯和一条打卡）：

```json
{
  "schemaVersion": 1,
  "nextHabitId": 2,
  "habits": [
    {
      "id": 1,
      "name": "每日阅读",
      "icon": "📖",
      "color": "#22A06B",
      "createdAt": "2026-12-23T14:00:00Z",
      "archived": false
    }
  ],
  "checkIns": [
    { "habitId": 1, "date": "2026-12-23", "note": "" }
  ]
}
```

- `habits[].id` 是自增整数，`nextHabitId` 持久化且编号不复用；`archived=true` 表示已归档，历史打卡仍保留。
- `checkIns[].habitId` 关联 `habits[].id`，`date` 只存本地日历日期 `YYYY-MM-DD`；`(habitId, date)` 逻辑唯一。`createdAt` 是 UTC 的 ISO-8601 时间；`note` 可为空字符串。
- `currentStreak`、`longestStreak`、`totalDays`、`completionRate` 是运行时派生统计，不写入 JSON。
- 每次成功的写操作都会立即保存：先在同一目录写临时文件并关闭，再原子替换正式文件；保存失败时本次内存修改回滚，旧文件保持有效。文件损坏或结构非法时，原文件另存为 `data.json.corrupt-<时间戳>` 备份，再以 3 个示例习惯重建；若 `schemaVersion` 高于程序支持的版本，则返回失败且不覆盖原文件。

### 7.3 如何备份与恢复

1. **先退出 StudyStreak**。程序是单机单进程设计，没有跨进程文件锁；程序运行时复制可能得到旧版本或半更新快照，恢复时也可能被正在运行的实例再次覆盖。
2. 打开 `%APPDATA%\StudyStreak`，把整个 `data.json` 复制到其他目录并改成带日期的名称，例如 `data-backup-20261223.json`。归档习惯及其历史记录都在这个文件里，**不需要**另存别的数据库或配置。
3. 恢复时先退出程序，把备份文件复制回 `%APPDATA%\StudyStreak\data.json` 并覆盖当前文件，再启动程序。恢复会覆盖当前数据，建议先备份当前文件；不要手工修改 JSON，损坏的文件会被备份后重建为示例数据。
4. 数据文件是明文，没有任何加密或访问控制；备份可能包含习惯名称和打卡备注，不要上传到公开仓库或发给无关人员。Windows 账户的 `%APPDATA%` 默认权限仍是唯一的访问保护。

也可以在**关闭程序后**用命令备份（生成带时间戳的副本）：

PowerShell：

```powershell
$dataDir = "$env:APPDATA\StudyStreak"
Copy-Item -LiteralPath "$dataDir\data.json" -Destination "$dataDir\data-backup-$(Get-Date -Format yyyyMMdd-HHmmss).json"
```

cmd.exe：

```bat
copy "%APPDATA%\StudyStreak\data.json" "%APPDATA%\StudyStreak\data-backup.json"
```

如需还原，先关闭程序并把当前文件另存一份，再用 `Copy-Item ... -Force`（PowerShell）或 `copy /Y ...`（cmd）把备份复制回 `%APPDATA%\StudyStreak\data.json`。

## 8. 已知限制与后续可扩展方向

### 已知限制

- **单用户、单实例假设**：没有账号、多用户隔离、云同步或提醒；多个程序实例同时写同一份 `data.json` 时没有跨进程锁，后保存者可能覆盖先保存者的修改。
- **删除不是都可撤销**：归档可恢复，但“彻底删除”没有回收站或撤销，会永久移除习惯及其全部打卡记录。
- **同步全量 I/O 和统计**：每次修改都在 GUI 线程同步重写整份 JSON，窗口刷新会重算全部习惯统计。课程规模（几个到几十个习惯、几 KB 数据）无明显卡顿；数据达到数万条或磁盘很慢时，连续操作可能有可感知停顿。
- **断电级持久化不保证**：临时文件加原子替换用于防进程崩溃留下半写文件，但没有 `FlushFileBuffers`/`fsync`，突然断电时最后几次成功修改不保证一定落盘；数据文件无加密、无访问控制。
- **损坏后整库重建**：JSON 或结构损坏时只保留原文件备份并重建 3 个示例习惯，不提供界面上的部分字段抢救或一键恢复；手工备份见第 7.3 节。
- **界面功能边界**：热力图只能补打卡或取消近 30 天内的记录，更早日期没有入口，未来日期永远禁用；当前界面没有打卡备注编辑、修改单条打卡日期、导出/导入或周期目标设置，仅数据层保留 `note` 和 `updateCheckIn()` 能力。
- **依赖本机时钟**：连续天数、未来日期限制和完成率都以本机当前日期为准；手动修改系统时间会影响“今天”的判断。
- **历史数据不重新套用全部新规则**：加载 JSON 时检查结构、重复 id、悬空 `habitId` 和日期合法性，但旧名称若超过 20 字符或历史重名不会被拒绝加载；新增或编辑时 validator 才会强制新规则，这类旧习惯编辑时可能需要改名。
- **验证范围有限**：主要目标与验证环境是 Windows x64 + MSVC + Qt 6.8.3；POSIX 路径/rename 回退分支未实际运行。UI 自动化测试使用 Qt `offscreen` 平台，截图由 Release 预览工具生成；未接入 AddressSanitizer/Valgrind，也没有做大规模压力测试、真实断电测试或多人同时操作测试。

### 后续可扩展方向

- 将保存与统计移到工作线程或使用增量统计，避免界面随数据量增长而卡顿。
- 增加单实例锁或文件锁，明确多实例下的只读/冲突策略；为保存增加更强的落盘保证。
- 增加导出/导入（CSV、Markdown）、自动版本化备份、从 `.corrupt-*` 备份恢复和恢复前预览。
- 支持打卡备注编辑、更早日期的补录/批量补录、按周计划或目标频率计算完成率。
- 引入显式的数据迁移机制，对旧文件逐步归一化名称并报告不合规的历史记录。
- 增加标签/分类、月历、趋势图、提醒和系统托盘等学习计划功能。
- 增加跨平台 CI、真实 Windows 平台 UI 冒烟测试、Sanitizer 和压力测试，并完善高 DPI、键盘导航和屏幕阅读器支持。

## 9. 第三方依赖及其许可证

| 组件 | 版本 | 用途 | 许可证 | 分发说明 |
|---|---|---|---|---|
| [nlohmann/json](third_party/nlohmann/json.hpp) | v3.11.3 | 数据层 JSON 解析与序列化 | **MIT** | 单头文件随源码内置；[LICENSE.MIT](third_party/nlohmann/LICENSE.MIT) 已保留，[内置说明](third_party/nlohmann/README.md) 记录版本、来源和 SHA-256 |
| Qt（Core、Gui、Widgets；测试另用 Test） | 6.8.3，`msvc2022_64` 开源版 | GUI、事件循环、资源、测试 | **LGPLv3 / GPLv3 / 商业许可** | 不随源码仓库分发；由使用者从 Qt 官方安装，程序动态链接。对外发布时需遵守所选许可，随附 Qt 许可证/第三方声明，并保留用户替换兼容 Qt 库的能力 |
| CMake | 最低 3.22；验证用 4.3.2 | 配置、构建、CTest、安装 | **BSD-3-Clause** | 仅构建工具，不随应用运行库分发 |
| Visual Studio / MSVC 及 Windows SDK | VS 2022 或更新（实际验证 MSVC 19.51） | 编译、链接、MSBuild；Windows 头文件与系统库 | Microsoft 专有许可 | 仅构建/运行环境；发布目录中的 VC++ 运行库按 Microsoft 可再分发条款提供 |
| Windows 系统组件 `shell32`、`ole32` | 随 Windows 提供 | `SHGetKnownFolderPath`、`CoTaskMemFree` 等 | Windows 许可 | 操作系统自带，不在仓库中分发 |

Qt 的完整许可与义务以官方文档为准：[Qt Licensing](https://doc.qt.io/qt-6/licensing.html)。`nlohmann/json` 许可证原文见 [LICENSE.MIT](third_party/nlohmann/LICENSE.MIT)，上游项目为 <https://github.com/nlohmann/json>。CMake 许可证见 <https://cmake.org/licensing/>。除上述第三方组件外，界面样式、图标和业务代码均为本项目自写；未从网络引入其他代码或美术资源。

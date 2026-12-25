cmake_minimum_required(VERSION 3.22)

project(StudyStreak VERSION 1.0.0 LANGUAGES CXX)

# 固定 C++17，关闭编译器扩展
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /utf-8 /permissive-)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
elseif(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---------- 数据层（纯 C++17，无 Qt 依赖） ----------

add_library(studystreak_data STATIC
    src/date_utils.cpp
    src/statistics.cpp
    src/validator.cpp
    src/data_manager.cpp
)

target_include_directories(studystreak_data
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
)

if(WIN32)
    # SHGetKnownFolderPath -> Shell32；CoTaskMemFree -> Ole32。
    target_link_libraries(studystreak_data PRIVATE shell32 ole32)
endif()

# ---------- Qt Widgets UI ----------

# 通过 -DCMAKE_PREFIX_PATH=<Qt 安装目录>/6.8.3/msvc2022_64 传入 Qt 位置。
find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup(REQUIRES 6.8)

add_library(studystreak_ui STATIC
    src/view_utils.h
    src/elided_label.h
    src/elided_label.cpp
    src/habit_list_model.h
    src/habit_list_model.cpp
    src/habit_item_delegate.h
    src/habit_item_delegate.cpp
    src/stat_card.h
    src/stat_card.cpp
    src/checkin_heatmap.h
    src/checkin_heatmap.cpp
    src/habit_detail_widget.h
    src/habit_detail_widget.cpp
    src/habit_dialog.h
    src/habit_dialog.cpp
    src/archived_habits_dialog.h
    src/archived_habits_dialog.cpp
    src/main_window.h
    src/main_window.cpp
)

target_include_directories(studystreak_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(studystreak_ui PUBLIC studystreak_data Qt6::Widgets)

qt_add_executable(StudyStreak src/main.cpp)
target_link_libraries(StudyStreak PRIVATE studystreak_ui)

# 把 styles.qss 嵌入可执行文件，运行时资源路径为 :/assets/styles.qss。
qt_add_resources(StudyStreak "studystreak_assets"
    PREFIX "/"
    FILES
        assets/styles.qss
        assets/icons/chevron-down.png
)

set_target_properties(StudyStreak PROPERTIES
    WIN32_EXECUTABLE TRUE
)

install(TARGETS StudyStreak
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)

# cmake --install 时自动调用 windeployqt，把 Qt DLL 和 platforms 插件复制到 dist/bin。
qt_generate_deploy_app_script(
    TARGET StudyStreak
    OUTPUT_SCRIPT study_streak_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${study_streak_deploy_script})

# ---------- 测试 ----------

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/test-tmp")
    set(STUDYSTREAK_TEST_TEMP_MODS
        "TEMP=set:${CMAKE_CURRENT_BINARY_DIR}/test-tmp;TMP=set:${CMAKE_CURRENT_BINARY_DIR}/test-tmp"
    )

    add_executable(studystreak_streak_tests tests/test_streak.cpp)
    target_link_libraries(studystreak_streak_tests PRIVATE studystreak_data)
    add_test(NAME studystreak_streak_tests COMMAND studystreak_streak_tests)
    set_tests_properties(studystreak_streak_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "${STUDYSTREAK_TEST_TEMP_MODS}"
    )

    add_executable(studystreak_validator_tests tests/test_validator.cpp)
    target_link_libraries(studystreak_validator_tests PRIVATE studystreak_data)
    add_test(NAME studystreak_validator_tests COMMAND studystreak_validator_tests)
    set_tests_properties(studystreak_validator_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "${STUDYSTREAK_TEST_TEMP_MODS}"
    )

    add_executable(studystreak_data_manager_tests tests/test_data_manager.cpp)
    target_link_libraries(studystreak_data_manager_tests PRIVATE studystreak_data)
    target_include_directories(studystreak_data_manager_tests
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
    )
    add_test(NAME studystreak_data_manager_tests COMMAND studystreak_data_manager_tests)
    set_tests_properties(studystreak_data_manager_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "${STUDYSTREAK_TEST_TEMP_MODS}"
    )

    add_executable(studystreak_ui_tests tests/test_ui.cpp)
    target_link_libraries(studystreak_ui_tests PRIVATE studystreak_ui Qt6::Test)
    qt_add_resources(studystreak_ui_tests "studystreak_ui_test_assets"
        PREFIX "/"
        FILES
            assets/styles.qss
            assets/icons/chevron-down.png
    )
    add_test(NAME studystreak_ui_tests COMMAND studystreak_ui_tests)

    # UI 测试在离屏平台运行；把 Qt 的 bin 目录放到 PATH 最前面以便加载 Qt DLL。
    get_filename_component(STUDYSTREAK_QT_PREFIX "${Qt6_DIR}/../../.." ABSOLUTE)
    set_tests_properties(studystreak_ui_tests PROPERTIES
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${STUDYSTREAK_QT_PREFIX}/bin;QT_QPA_PLATFORM=set:offscreen;${STUDYSTREAK_TEST_TEMP_MODS}"
        TIMEOUT 40
    )

    # 仅供开发时生成截图，不属于应用功能和安装目标。
    add_executable(studystreak_ui_preview tests/ui_preview.cpp)
    target_link_libraries(studystreak_ui_preview PRIVATE studystreak_ui)
    qt_add_resources(studystreak_ui_preview "studystreak_preview_assets"
        PREFIX "/"
        FILES
            assets/styles.qss
            assets/icons/chevron-down.png
    )
endif()

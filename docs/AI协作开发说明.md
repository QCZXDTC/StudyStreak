# AI 协作开发说明

我要求做 Windows 本地 C++17/Qt 6 打卡应用，数据只存 JSON，先跑通查询、新建、打卡，再补编辑、归档、补打卡和统一校验。AI 初版主张用 Qt 自带 JSON、确认后硬删；我否决，改用内置 nlohmann/json，使数据层可脱离 Qt 单测，并以归档保历史，彻底删除才级联清理。它还误把界面头文件命名为 ui_main.h、ui_utils.h，触发 AutoUic 报错，改为 main_window.h、view_utils.h 后通过；双击测试只发 DblClick，改用 QWindow* 重载才生效。

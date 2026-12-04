# L2 自检回执

- 执行人：主代理（未分派子代理；本回执记录串行实现的自测证据）
- 改了哪些文件与关键行：新增 `framework/include/imfw/{settings,settings_ui,soft_keyboard_data,ui_backend}.hpp`、`framework/src/{settings,settings_ui}.cpp`、`framework/platform/win32/ui/{settings_dialog,settings_dialog_win,toolbar_window,soft_keyboard}.{h,cpp}`、`pinyin/host/settings_store_win.cpp`、`pinyin/include/rospinyin/settings_store.hpp`、`pinyin/src/settings_store.cpp`、`tests/{settings,soft_keyboard_data,ui_backend}_test.cpp`；`framework/CMakeLists.txt`/`framework/platform/win32/CMakeLists.txt`/`tests/CMakeLists.txt`/`.github/workflows/ci.yml` 登记新 TU
- 命令：`ctest --test-dir build -R 'settings|soft-key-data|ui-backend' --output-on-failure`；`g++ -std=c++17 -fsyntax-only -Itools/syntax_stub ...`（含 4 个新 UI TU）；`cmake --build build-standalone -j4`
- 红：新文件尚不存在时 `rospinyin-settings`/`soft-key-data`/`ui-backend` 三个测试目标不存在；`imfw::Settings`、`soft_key_at()`、`UiBackend` 均未定义；`UiWindow` 无 `on_click`，`ImeConfigure` 无对话框。
- 绿：三项新测试通过且已进 ctest 30 项；CI 同款语法检查 0 错误；交叉编译修正 `GET_X_LPARAM`→`LOWORD/HIWORD`、`IDC_STATIC`→`-1` 后 31/31 步完成；设置对话框 `WM_CREATE` 参数改为 `DialogState*` 后再无类型错误。

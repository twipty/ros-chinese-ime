# L1 自检回执

- 执行人：主代理（本轮未实际分派并行子代理；三车道由主代理串行完成，按 S2 门要求补回自测证据）
- 改了哪些文件与关键行：`framework/include/imfw/{candidate_pager,session_state,scheme,toolbar_text}.hpp`（页大小/全半角/设置快照/宽度字幕）、`framework/src/{candidate_pager,host_key,toolbar_text}.cpp`、`framework/platform/win32/ui/{candidate_window,ui_window,ime_ui}.cpp/.h`、`framework/platform/win32/imm32/{imm_entry,session_store}.cpp`、`pinyin/src/scheme.cpp` 与 `pinyin/include/rospinyin/scheme.hpp`、`tests/{candidate_pager,host_key,toolbar_text,scheme}_test.cpp`、`tools/install-rospinyin/install.cpp`（/settings 与菜单项）、`tools/seams.py`（核对后未提额）
- 命令：`ctest --test-dir build -R 'candidate-pager|host-key|toolbar-text|scheme' --output-on-failure`；`ctest --test-dir build --output-on-failure`；`cmake --build build-standalone -j4`
- 红：`CandidatePager` 无 `set_page_size()`；`LanguageToggle` 是 no-op；`PinyinScheme::configure()` 默认拒绝；`toolbar_text_with_mode_width()` 不存在。新测试先编译失败。
- 绿：candidate-pager/host-key/toolbar-text/scheme/settings 全通过；两配置 ctest 30/30；CI 语法桩 0 错误；MinGW 交叉编译 31/31 步完成。

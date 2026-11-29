# 形码（RosXingMa）缺陷登记表

本清单登记 **L1 局部缺陷**：修复范围未超出该缺陷原功能设计影响模块的 bug。
判据基线：原功能的 S1 改造清单文件集合；实际改动文件超出该集合即升级为 L2，走 `xingma/.devloop/` 的 S0–S7 完整流程，不登记在本清单。拿不准按 L2 处理。
L1 仍须留最小验证证据（红绿测试或可复现步骤），但不开阶段确认门、不产 S0–S7 报告。

> 本表是 `xingma/` 内的形码专属缺陷表（owner 2026-11-29 裁决：xingma 内重建，不碰仓库根 `docs/DEFECTS.md`）。

## 登记项

| ID | 发现时间 | 现象 | 级别 | 根因 | 修复范围 | 验证证据 | 状态 |
|---|---|---|---|---|---|---|---|
| L1-001 | 2026-11-29 | `make_pack.py --zip` 产出 `...-v1.0.zip` 而非规范的 `...-v1.0.0.zip`（丢修订号） | L1 | `Path.with_suffix(".zip")` 把 `-v1.0.0` 末尾的 `.0` 当扩展名替换 | `xingma/tools/mkdat-shape/make_pack.py` 一行 | 修复后重跑一键构建，产物名为 `RosXingMa-Pack-{Shape86,Shape98}-v1.0.0.zip` 且两次构建字节一致 | 已修复 |
| L1-002 | 2026-11-29 | `.devloop/状态.json` 的 `history` 数组多处 `}` 后缺逗号，JSON 语法无效 | L1 | 历次追加 history 项的编辑未补数组分隔符 | `xingma/.devloop/状态.json` 三处逗号 | 修复后 `python3 -m json.tool` 解析通过 | 已修复 |
| L1-003 | 2026-11-29 | 版本已到 0.0.10，但 IME/GUI 安装器/GUI 配置工具的版本戳仍停在 0.0.5/0.0.7/0.0.9 | L1 | 0.0.7–0.0.10 每轮只更新 devloop/VERSIONING，漏改各组件版本头 | `xingma/ime/version.h`、`xingma/tools/install-gui/version.h`、`xingma/tools/table-config/gui_version.h` 及对应测试字面量 | 全量重建后各 GUI 标题与 PE 版本资源显示 0.0.10，ctest 全绿 | 已修复 |
| L1-004 | 2026-11-29 | 安装进行中仍可点击协议勾选框和安装/卸载按钮，存在重入 | L1 | 安装期间未禁用交互控件；MessageBox/许可弹窗未绑定主窗口，嵌套消息循环可回到主窗口 | `xingma/tools/install-gui/gui.cpp`、`xingma/include/roxingma/install_gui_logic.hpp`、`tests/install_gui_logic_test.cpp` | BusyState 拒绝二次 begin 的测试通过；操作期禁用全部控件且 WM_COMMAND 守卫早退；模态框绑定主窗口 | 已修复 |
| L1-005 | 2026-11-29 | 安装步骤只显示 `[1/4]`、`[2/4]`，没有文字提示 | L1 | MinGW CRT 将 CLI 中文输出重定向到管道时裁剪中文，GUI 仅拿到 ASCII 数字标记 | `xingma/tools/install-gui/gui.cpp`、`xingma/include/roxingma/install_gui_logic.hpp`、`tests/install_gui_logic_test.cpp` | 解析 `[n/4]` 并由 GUI 侧渲染完整中文文案；四步文案与解析单测通过；附带码表 3/3 也有文案 | 已修复 |
| L1-006 | 2026-11-29 | 安装完成后无重启询问对话框，也不自动退出安装器 | L1 | 安装成功后只弹一个 MB_OK 信息框就返回主窗口，没有复用拼音安装器的重启选择与关闭流程 | `xingma/tools/install-gui/gui.cpp`、`xingma/include/roxingma/install_gui_logic.hpp`、`tests/install_gui_logic_test.cpp` | 完成弹窗改 MB_YESNO；选是进入 10 秒可取消倒计时（提权 + ExitWindowsEx），选否不碰重启 API；两者均自动关闭安装器；RebootController 单测与文案断言通过 | 已修复 |
| L1-007 | 2026-11-29 | 码表管理点「详情」只显示「错误码 0」 | L1 | `do_details()` 调 CLI `verify` 并展示管道输出，中文被 MinGW CRT 裁剪，只剩错误码 | `xingma/tools/table-config/main_gui.cpp`、`xingma/include/roxingma/table_registry.hpp`、`tests/table_registry_test.cpp` | 改为直读注册表 `TableRecord` 并用 Windows-free `format_table_details()` 组装完整字段（名称/路径/条目数/SHA-256/许可/上游提示）；单测通过 | 已修复 |
| L1-008 | 2026-11-29 | 安装目录只有 table 工具、无 config 工具；table 工具运行后闪退 | L1 | 自包含 setup 只内嵌 IME/CLI/TableCLI 三件 payload，config GUI 未纳入；table 为 CUI 工具，双击无参会立即退出属预期行为但用户缺少可用 GUI | `xingma/tools/install-gui/gui.cpp`、`tools/install-gui/pack_payload.py`、`CMakeLists.txt` | config 作为第 4 个 RCDATA payload（ID 104）内嵌并解压到临时目录供 CLI 拷贝；构建日志确认 4×RCDATA；安装目录将同时含 config GUI 与 table CLI | 已修复 |
| L1-009 | 2026-11-29 | 托盘图标更新后未随 IME 生效 | L1 | 图标文件时间戳更新但 windres 未强制重编 RC 对象 | `xingma/ime/rosxingma.ico`、`ime/rosxingma_res.rc` | touch ico 后全量重建，ico 位图 SHA-256 `abd37484…` 在 rosingma.ime 偏移 1373512 命中；五件产物两次构建字节一致 | 已修复 |

## 裁决记录

- **auto_commit（2026-11-29 10:22）**：owner 确认 `auto_commit=1` 的正确行为是「满四码且可见候选唯一才自动上屏」，与引擎现状一致。曾为 86 包增加 `AutoCommit=1` 配置链的改动已按 owner 裁决**全部回滚**；86 包 dat 头保持 `auto_commit=0`，不作为缺陷。引擎语义与规划 §5.1 规则 5 / Q6 均未改动。
- **auto_commit 定义修订（2026-11-29 11:00）**：owner 重新裁决——`0`=用户必须选字确认才上屏（满长唯一也不自动提交）；`1`=保持现有满码长+唯一可见候选自动上屏；`2` 不变。随包 shape86 当前版（含词组）取 `1`；词组/自动上屏运行时开关明确不做，改由不同 `PackId` 的码表实现，单字版与不自动上屏版后续独立发行。此裁决**取代**上一条 10:22 的「随包保持 0」口径，引擎本身仍未改动。

## 已关闭轮次

- L1-001（2026-11-29）：zip 文件名保留完整三段版本号；已验证。
- L1-002（2026-11-29）：devloop 状态 JSON 分隔符修复；已验证。
- L1-003（2026-11-29）：三处组件版本头统一到当前构建版本；已验证。
- L1-004（2026-11-29）：安装期忙守卫 + 全控件禁用 + 模态 owner；已验证。
- L1-005（2026-11-29）：步骤数字由 GUI 侧渲染为中文文案；已验证。
- L1-006（2026-11-29）：完成重启询问 + 可取消倒计时 + 自动退出；已验证。
- L1-007（2026-11-29）：详情直读注册表完整字段；已验证。
- L1-008（2026-11-29）：config GUI 作为第 4 payload 内嵌；已验证。
- L1-009（2026-11-29）：新托盘图标强制重建并确认内嵌；已验证。

# 缺陷及修复清单

本清单登记 **L1 局部缺陷**：修复范围未超出该缺陷原功能设计影响模块的 bug。
修复范围超出原影响模块（公共层、新增模块、跨模块契约、冻结资产、跨服务）的缺陷归为 **L2**，走 dev-loop S0–S7 完整流程，不登记在本清单。

判据基线：原功能的 S1 改造清单文件集合；实际改动文件超出该集合即升级为 L2。拿不准按 L2 处理。
L1 仍须留最小验证证据（红绿测试或可复现步骤），但不开阶段确认门、不产 S0–S7 报告。

## 登记项

| ID | 发现时间 | 现象 | 级别 | 根因 | 修复范围 | 验证证据 | 状态 |
|---|---|---|---|---|---|---|---|
| DEF-001 | 2026-11-27 | 新安装包「我已阅读并同意许可协议」复选框点击后完全无变化，安装按钮一直禁用 | L1 局部 | `tools/install-rospinyin/gui.cpp:673-676` 用 `BS_CHECKBOX`（手动切换），而 `WM_COMMAND` 分支（703-718）只 `BM_GETCHECK`、不回写 `BM_SETCHECK`，状态永远为未勾选 | `tools/install-rospinyin/gui_logic.hpp`（控件契约）、`tools/install-rospinyin/gui.cpp`（Win32 样式组装与状态同步）、`tests/installer_logic_test.cpp`（宿主测试）——均在 alpha0.1.2 安装器 S1 清单内 | 红：`cmake --build build-host-off --target rospinyin-installer-logic` 报 `agreement_control_spec 不是 gui 的成员`；绿：同命令编译通过后 `ctest` 两种配置各 24/24 通过；重建 EXE `05982db2…` / 3,649,382 B（后由 DEF-002 重建覆盖为 `7d167373…` / 3,556,710 B，复选框修复保留），`sha256sum -c` 6/6 成功；**owner 实机确认六项全通过**：选中→可安装、取消→不可安装、重选→可安装、Tab 聚焦+空格切换、连续/双击不反向、协议窗口开关不影响勾选，按钮门禁与状态文字同步 | 六项验收标准实机确认通过 |
| DEF-002 | 2026-11-27 | 协议中文显示不全；NOTICE 仍有形码残留字样 | L1 局部 | **截图已确认**：中文全部渲染为空白/点/下划线，英文 ASCII 完整、文本连续、滚动正常 → guest 字体缺字（nightly 0.4.17-dev 缺 DroidSansFallback.ttf），**不是 EDIT 截断**；`NOTICE-pinyin.txt:6` 协议拆分时漏删 RosXingMa 那句 | `tools/install-rospinyin/NOTICE-pinyin.txt`（中英双语、删残留）、`tools/install-rospinyin/payload_base64.hpp`（重生成）——均在协议拆分 S1 清单内 | 双语标题存在、英文段全 ASCII、无 xingma/形码 字样；内嵌 NOTICE 与源文件 5,505 B 逐字节一致；`ctest` 两种配置各 24/24；重建 EXE `7d167373…` / 3,556,710 B，`sha256sum -c` 6/6，HTTP Content-Length 已更新；owner 截图来自**旧包**（仍见 `(RosXingMa)` 与 `—` 标题）；12-06 双机验收已覆盖安装器功能，双语 NOTICE 文本未单列复核 | 根因已判读，双语规避已部署；安装器功能随 12-06 双机验收通过，NOTICE 文本仍按已知字体问题豁免（不单设门） |
| DEF-003 | 2026-11-27 | 用户可见 NOTICE 第 2 条提及 mzimeja 蓝本（含 GPLv3 版本边界），但该蓝本不分发、不链接、不构建 | L1 局部 | 协议拆分时把工程尽调文档 `vendor/LICENSE-NOTICE.txt` 的内容搬进了用户可见协议，未区分受众；M1 报告明确 `ime/` 代码从零写、蓝本只读参考，故对最终用户无授权告知义务，完整边界说明已在仓库内 `vendor/LICENSE-NOTICE.txt` | `tools/install-rospinyin/NOTICE-pinyin.txt`（删中英第 2 条并顺延编号）、`tools/install-rospinyin/payload_base64.hpp`（重生成）——均在协议拆分 S1 清单内；`NOTICE-xingma.txt` 核查后无此段，未改 | 静态校验：内嵌 NOTICE 与源文件 4,542 B 逐字节一致、无 mzimeja/xingma/形码、英文段纯 ASCII；四个 payload SHA-256 与 SHA256SUMS 一致。17:27 经 owner 授权后重建 EXE `6fc345865d24de5998d6c251ef23c49dc85d2861db2e29bed0166330e23b2adf` / 3,555,686 B，已覆盖 `m0/share` 并同步 SHA256SUMS 第 5 行；`sha256sum -c` 6/6、HTTP Content-Length 一致，两种配置 `ctest` 各 24/24 | 源、生成物与 EXE 已修正部署；实机复验并入下一阶段（仅影响安装器，不单设门） |
| DEF-004 | 2026-11-30 | 用户词库写盘时崩溃/掉电会留下半截 `rospinyin-user.dat`，加载端 `read_blob()` 静默拒绝，用户已学词丢失 | L1 局部 | `pinyin/host/user_data_win.cpp` 的 `write_blob()` 直接对目标 `CreateFileW(..., CREATE_ALWAYS, ...)` 写入，非原子；写满前失败即覆盖有效旧文件 | `pinyin/host/user_data_win.cpp`（Win32 写路径）、`pinyin/include/rospinyin/dat_source.hpp` + `pinyin/src/dat_source.cpp`（Windows-free 临时路径策略，供宿主测试）、`tests/user_data_test.cpp`——均在 M5 功能影响模块/既有测试内 | 红：旧代码没有临时路径策略，新增 P2-1 断言先编译失败；绿：`rospinyin-user-data` 通过 3 项断言（`.tmp` 兄弟路径、不别名目标、同目录同卷）。Win32 侧 `WriteFile → FlushFileBuffers → CloseHandle → MoveFileExW(REPLACE_EXISTING｜WRITE_THROUGH)` 由 `build-cross` 编译覆盖 | 已修复，随提交 `235f41e` 入库（v0.2.x 基线） |
| DEF-005 | 2026-11-30 | 自学习词达到阈值后继续选择，重启后 `count` 回退到 3；词还在，但排序精修丢失 | L1 局部 | `pinyin/src/user_lexicon.cpp::observe()` 仅在 `count == kPromoteThreshold` 时调用一次 `save_hook`，之后 `count` 继续涨却不再落盘 | `pinyin/src/user_lexicon.cpp`、`tests/user_data_test.cpp`——均在 M5 S1 清单内 | 红：临时回退旧 `user_lexicon.cpp` 后 `ctest -R '^user-data$'` 报 2 项 P2-2 失败；绿：恢复修复后通过，断言 blob 含 `5\tjinxiedai` 且重载 `count == 5` | 已修复，随提交 `235f41e` 入库（v0.2.x 基线） |
| DEF-006 | 2026-11-30 | 极端反复选择同一用户词时，词权 `kUserBase + count*1000` 无限增长，可压过 M4 词典层 | L1 局部 | `pinyin/src/sentence_decode.cpp` 对用户词 `count` 不设上限；100 次与 100000 次选择的解码分数相差 30 倍 | `pinyin/src/sentence_decode.cpp`、`tests/sentence_decode_test.cpp`——均在 M5 S1 清单内 | 红：临时回退旧 `sentence_decode.cpp` 后 `ctest -R '^sentence-decode$'` 报 P2-3 失败；绿：恢复修复后 100 次与 100000 次选择得到相同 decode score，且仍解出「金蟹贷」 | 已修复，随提交 `235f41e` 入库（v0.2.x 基线） |
| DEF-007 | 2026-12-04 | 软键盘第二排页签点不到 | L1 局部 | `soft_keyboard.cpp::hit_tab()` 先用一个整条 y 带做粗判，再只比较 x，未对每排 `tab_rect()` 做完整 y 判定；两排页签时第二排水桶失效 | `framework/platform/win32/ui/soft_keyboard.cpp`、`tools/check_m1.py`——均在 M6/P9 软键盘功能影响模块/既有门禁内 | 红：旧逻辑 `y` 只与整条页签带比较、`x` 才逐矩形比；绿：`hit_tab()` 改为逐 `tab_rect()` 做 x/y 双轴命中，`check_m1` 新增逐矩形命中断言，两配置 ctest 32/32 | 已修复；owner 2026-12-08 确认 R23 在另一台电脑验收通过；2026-12-12 干净 guest 实机回归：第二排「数学/音标/纸牌/麻将/其他」五个入口全部响应、标题栏跟随正确，「其他」末项「希伯来」可点（证据 `m0/vm/evidence/font-def011/REPORT-SOFTKEY.md`） |
| DEF-008 | 2026-12-06 | 软键盘打开时物理字母键上屏符号整体错位（希腊页按 q 出 π 而非 α） | L1 局部 | `soft_keyboard.cpp::physical_from_vk()` 用 `vk - 'A'`（字母序）索引一份 **QWERTY 序**的 `kPhysical[]`；26 个字母键全部错位，数字键正常。函数注释已写明枚举是 QWERTY 序却仍用错索引 | `framework/platform/win32/ui/soft_keyboard_data.hpp`（OS-free 显式 VK→物理键 switch）、`soft_keyboard.cpp`（删掉局部表，转调数据层）、`tests/soft_keyboard_data_test.cpp`（26 字母回归 + 每键面案例）、`tools/check_m1.py`（新布局门禁）——均在软键盘功能影响模块及既有测试内 | 红：6080 预验实机 `q→π / a→α / b→β / c→γ` 与错误索引推导逐项吻合；绿：`soft-key-data` 单测钉死 26 个字母映射、25 键面案例、空格与功能键约束；新包实机复验见 `m0/vm/evidence/m6-6080-precheck/REPORT-U1.md`；M6 双机验收 6082 希腊页 `q→α`、俄文页 `q→а` 逐项确认（报告 `m0/vm/evidence/m6-acceptance/REPORT.md`） | 已修复，6082 实机复验通过（6081 注入下受焦点不稳影响未稳定复现） |
| DEF-009 | 2026-12-06 | 「其他」下拉菜单只绘制前 8/10 项，末 4/2 页签（韩文/拉丁/卢恩/希伯来）空白不可点 | L1 局部 | ReactOS 0.4.16 `TrackPopupMenu` 对命令 ID 有隐含上限：base=200 时 ID 208+ 的项文字不绘制（只 8/12），base=100 时 ID 110+ 不绘制（只 10/12）；菜单窗口高度正常、空白行仍在，属平台绘制限制而非数据缺失 | `framework/platform/win32/ui/soft_keyboard.cpp::show_other_menu()`（命令基址 200→100→1，12 项 ID 落在 1..12）——在软键盘功能影响模块内 | 6080 实机 A/B/C：`u3-09` base=200→8 项、`u4-35` base=100→10 项、`u5-09` base=1→**12 项全显示**（音标…希伯来），点击末项能高亮「其他」；`check_m1.py` 130/130 | 已修复，6080 实机确认 |
| DEF-010 | 2026-12-06 | 反引号（`~）物理键在软键盘上不高亮、R14 直出不发符号 | L1 局部 | `physical_key_slot()` 的扫描序列首项写成 ASCII `L'`'`（0x60），而 Win32 反引号键的 VK 是 `VK_OEM_3`（0xC0）；`physical_from_vk()` 不认 0x60 → 返回 None，该键永不命中。与 DEF-008 同属「VK 数值用错」，但落在 `kScan` 而非字母表 | `framework/platform/win32/ui/soft_keyboard_vk_win32.hpp`（新增 OS-free 全量 VK→物理键表 + 唯一扫描序列，首项 0xC0）、`soft_keyboard.cpp`（删本地 `physical_from_vk`/`kScan` 转调新表 + 22 条 `static_assert` 钉死 VK 数值）、`tests/soft_keyboard_data_test.cpp`（全键位映射 + 扫描序列覆盖 + 0x60 拒绝回归）、`tools/check_m1.py`（DEF-010 门禁）——均在软键盘功能影响模块/既有测试内 | 红：把扫描首项改回 0x60 后 `soft-key-data` 报 3 项失败（映射/槽位/反引号缺扫描）；绿：恢复 0xC0 后 `soft-key-data` 通过、`check_m1.py` 137/137、`soft_keyboard.cpp` 语法检查（含 static_assert）通过 | 已修复；host 红绿 + 2026-12-12 干净 guest 实机：PC 页按物理反引号直出反引号字符（实测行 `abc` + 反引号 + `xy`），与键面点击同一符号；键面「灰底高亮」子项实机不可观测——对照字母 `q` 同样无按下态，属全键面共用现象，已单独立项 DEF-012（低优先，排下一里程碑） |
| DEF-011 | 2026-12-12（发现/修复同日） | 干净 guest 上装完 RoseSymbol 字体并重启后，卸载只删 HKCU Owned 标记，字体文件 `ROSESYM.TTF`（221,504 B）与 HKLM `RoseSymbol (TrueType)` 注册表值均残留，重启后依旧；违反 `ROSE-SYMBOL-FONT.md` §5「卸载确认 TTF 被清理」判据 | L1 局部 | **主因（复核后推翻初判）**：所有权标记住在 CLI 自己会删的键里，而 GUI 在 CLI 之后才判定。`rose::uninstall()` 首行用 `state()` 判所有权，`state()` 读 `HKCU\SOFTWARE\RosPinyin\Install\RoseSymbolFontOwned`；GUI 先跑 `run_cli("/u")`，CLI 的 `RegDeleteKeyW(HKCU, kRegInstall)` 把该键连值一起删掉（形码线同型：`reg_delete_tree(HKCU, SOFTWARE\RosXingMa)`）→ Owned 先消失 → `state()` 返回 `System` → `should_remove()==false` → 清理被静默跳过且返回成功。**次因**：卸载路径丢弃 `RegDeleteValueW` / `DeleteFileW` 返回值，字体被 GDI 占用时无兜底。初判的「GDI 占用」只解释文件删除一步，解释不了 HKLM 值残留与「根本没尝试删」 | 新增 `tools/shared/rose_symbol_cleanup.hpp`（无字体数据依赖的清理实现）、`rose_symbol_install.hpp` 瘦身为安装侧、`framework/include/imfw/rose_symbol_font.hpp`（`FileDeleteOutcome` / `CleanupOutcome` + constexpr 判定）、拼音/形码 CLI 的 `/u` 在删键前捕获 `rose::owned()` 并调 `uninstall(snapshot, key, detail)`、两个 GUI 移除重复清理、`tests/installer_logic_test.cpp`（+7 断言）、`tools/check_m1.py`（DEF-011 静态断言）、`payload_base64.hpp` 外科式重打（仅换 CLI） | 红：新增断言时 `needs_reboot_delete` / `FileDeleteOutcome` 未声明，编译失败（`installer_logic_test.cpp:252-256`，12 处错误）；绿：实现后 `installer_logic_test` 全过、`ctest` **32/32**、`check_m1` **140/140**、`check_docs` 7/7、`check_core` 10/10、`check_icons` 33/33、根工程与形码工程（86 目标 / 10 测试）交叉构建全通过；payload round-trip 校验：IME/DAT 压缩字节前后逐字节相同，内嵌 CLI == 新构建（751,816 B，`2817fded…`） | **已修复（宿主红绿 + 全门禁 + 干净 guest 实机复验通过）**；实机证据 `m0/vm/evidence/font-def011/`（63 图 + REPORT.md）：干净克隆盘安装（哈希 `c3c056b6…`）→重启（字体 221,504 B / `bbb6c119…`、HKLM 值、Owned 0x1 齐备）→GUI 卸载后 TTF / HKLM 值 / Owned 全部清除，再次重启不复活；`DeferredToReboot` 分支本轮未走到（ReactOS 上 `DeleteFileW` 直接成功），仅宿主断言覆盖；已知限制：旧版卸载留下的孤儿字体不自动迁移（重装再卸载可清干净） |
| DEF-012 | 2026-12-12 | 软键盘不绘制物理按键的按下态：按住任意物理键，键面无灰底变化。分别测反引号与字母 `q`（后者作对照，排除「只有 OEM 键特殊」），逐像素比对按下/抬起两帧，差异仅落在记事本字形与光标闪烁，键面区域零变化 | L1 局部（若修复需 IME 键盘路径向 UI 转发事件，则按判据升 L2） | **已定位并修复（e299d8f）**：假设①证实——GetAsyncKeyState 按线程消息队列维护，软键盘窗口线程不持焦点恒读 0：`soft_keyboard.cpp` 具备 `pressed_slot_`、60 ms `WM_TIMER` 轮询、`GRAY_BRUSH` 填充三件套。断点在 `physical_key_slot()` 的取值源——用 `GetAsyncKeyState(vk) & 0x8000` 判按下，而该 API 的异步键状态随**线程消息队列**更新：软键盘窗口所在线程通常不持键盘焦点（焦点在目标编辑控件），故恒读为 0，`pressed_slot_` 永远 `-1`。次候选：ReactOS 0.4.16 的 `GetAsyncKeyState` 对注入/异步键事件不反映。两假设可观测表现相同，需实机插桩区分 | 已按首选方案修复（e299d8f，9 处落点）：`imfw/soft_key_press.hpp` 状态机 + `ImeProcessKey` 同线程转发 `note_physical_key` + `poll_physical_state` 轮询兜底（显式态 500ms 内压过轮询） | 2026-12-12 干净 guest 实测：`90-backquote-down.png` / `91-backquote-up.png`，对照 `93-q-down.png` / `94-q-up.png`；键面区域（slot0 框 `26,342-68,367`）两态亮度统计无差异。证据 `m0/vm/evidence/font-def011/REPORT-SOFTKEY.md` §3 | **已修复（2026-12-14，e299d8f）**，实机复验随 M7 尾巴批次执行。不影响出字：DEF-008/010 的「直出当前页符号」实机已通过，本项仅失视觉反馈；DEF-010 的「灰底高亮」子项因此不可观测，回归判据以直接出字为准 |
| DEF-013 | 2026-12-12 | 候选窗出现完全相同的重复词条：输入 `jisuanji`，第 1 候选与第 2 候选**都是「计算机」**，文字一致、仅分数不同；按 2 与按 1 上屏结果相同 | L1 局部 | 候选装配未去重。`pinyin_session.cpp` 的 M5 整句提升段在 `syllables >= 3 && decoded.word_backed && syllable_count == syllables.size()` 时 push 一条 `score = 3000000` 的候选；紧随其后的 M4 词带又为同一 key push 词典词（`2000000 - rank`）。当整句路径解出的文本与词典同 key 词条**逐字相同**时，两条并列进入候选窗。触发条件需 ≥3 音节（2 音节不走整句路径），故 `zhongwen` / `cizu` 不出现、`jisuanji`（ji-suan-ji）出现 | `pinyin/src/pinyin_session.cpp`（`recompute()` 装配末尾按 `text` 去重，保留首条=最高分，并同步 `candidate_syllable_counts_`；不在各 push 点分散判重，以免漏掉三条路径中的任何一条）、`tests/pinyin_session_test.cpp`（同文本只出一条 + 仍消费 3 音节）——均在 M5 功能影响模块/既有测试内 | 2026-12-12 6082 stable 实机：`m0/vm/evidence/m4-6082/steps/332-jisuanji.png`（1 计算机 2 计算机 3 机…），同轮 `331-zhongwen.png`（1 中文 2 中…）与 `330-cizu.png`（无重复）作对照 | **已修复（2026-12-13 第 16 轮）**：`--probe jisuanji` 前两条为 计算机(3000000) / 机，重复项消失；6082 实机候选 1 计算机、2 机（`m0/vm/evidence/p17/15_jisuanji.png`） |

| DEF-014 | 2026-12-13 | 含**轻声（第 5 声）**的词条永远无法作为词组候选出现：输入 `women` 得到「我」而不是「我们」，`yige` 得「一哥」而非「一个」，`shenme` 只剩「什」。500 条常用词样本中 56 条含轻声，其中 55 条**完全未出现**在候选里 | L1 局部（影响面大：4,151 词条，且占常用词 11%） | `pinyin/src/pinyin.cpp:123` 的 `is_tone_digit()` 只认 `'1'..'4'`，而 CC-CEDICT 用数字 `5` 表示轻声。词库里的键形如 `wo3men5`，加载时经 `syllable_of()` 归一化，`5` 剥离不掉 → 键变成 `women5`，与用户键入的 `women` 永不相等。单字 dat 的键不含 `5`，故单字不受影响，问题只在词带 | `pinyin/src/pinyin.cpp`（新增 `is_tone_marker`，只让 `syllable_of` 剥 5；`is_tone_digit`/`tone_of`/`is_canonical` 不动）、`tests/pinyin_test.cpp`（3 条含 5 归一化断言）、`pinyin/src/pinyin_session.cpp` 与 `tests/pinyin_session_test.cpp`（DEF-013 同轮去重） | 现状证据（未修）：`m0/analysis/lexeval/run-20261213.log`——含轻声 n=56 首选 1.8%、未出现 55；无轻声 n=444 首选 65.3%、首页 99.5%、未出现 0。单键复现：`rospinyin-lexeval --probe women` → 候选 98 条，前四条为「我/握/沃/卧」，无「我们」 | **已修复（2026-12-13 第 16 轮，owner 授权 S1 落实）**：lexeval 500 样本首选 58.20%→**65.20%**、未出现 55→**0**、含轻声首选 1.8%→**69.6%**；`--probe women/yige/shenme` 首位分别为 我们/一个/什么；6082 实机候选 1 同（`m0/vm/evidence/p17/REPORT.md`，候选窗截图 12/13/14）；dat 仍 6,530,601 B / `a89ec5e5…` |
| DEF-015 | 2026-12-14 | LiberNT 上 TIP 装好、注册齐全、profile 可枚举，但 0804 布局打不出汉字：`ImmGetContext` 拿到上下文却 `conv=0`，`rospinyin-tip.dll loaded=0`，按键按 ASCII 落屏 | L1 局部（镜像组件） | 镜像 `System32\msctfime.ime`（216,576 B / 2026-10-13）的 `CtfImeInquireExW` 对 0804 返回 `fdwProperty=0x0003000A`，缺 `IME_PROP_UNICODE(0x80000)`；当前源码 `base/ctf/msctfime/msctfime.cpp:157` 无条件 `|= IME_PROP_UNICODE`（整树导入 `^618c71d7`），故是**组件过期**。imm32 因此在 `ime.c:168-183` 走 ANSI 分支，把宽类名压成 `"M"`，`GetClassInfoW` 失败 → `fLoadFlag=1` 永久锁定 → 不调 `CtfImmTIMActivate` | `tools/install-rospinyin/install.cpp`：`ensure_bridge_component()` 部署 `System32\rpmsctf.ime`（补丁件）并把 `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\IMM\IME File` 指向它（备份原值，`/tsfu` 还原）；不覆盖被映射的平台文件 | RVA `0x57C2` 单字节 `03`→`0B`（含校验和重算）：`prop 0x0003000A→0x000B000A`、`plain_load_flag 1→2`、`conv 0→0x1`、`TIP loaded 0→1`、`ActivateLanguageProfile 0x80070057→S_OK`；`evidence/tsf-t0/r3-harness/R3-DEF015-016-FIX-20261215.md` + `s6c-rpmsctf/`、`r3e-fixed-nihao/` | **已修复（2026-12-15 Dec 基线复验通过，补丁桥已不需要）**：Dec 基线用系统原件 `msctfime.ime`（307,656 B，`stored_prop=0x000D000A` 含 `0x80000`），`/tsf` 不再部署 `rpmsctf.ime`（共享目录无该文件，`/status` 报 `IMM\IME File: msctfime.ime`、`imm package absent`）；`r3m-dec-nihao-space` 实测出「你好」 |

| DEF-016 | 2026-12-15 | 干净基线上 `/tsf` 装好后执行 `/tsfdefault`，重启后用户语言仍是 0409；`ActivateLanguageProfile` 返回 `0x80070057`，TIP 不加载 | L1 局部（安装器） | `install.cpp` 从不写 `HKCU\Control Panel\International\Locale`；而 Oct 构建（`8e478a2`）实测 `ChangeCurrentLanguage` 是 `E_NOTIMPL`（Dec 构建待复核），profile 的 0804 必须与 `GetUserDefaultLCID()` 一致才可激活 | `install.cpp`：`ensure_user_locale()` 写 `Locale=00000804`（原值备份到 `HKCU\SOFTWARE\RosPinyin\Tip\LocaleBackup`，`/tsfu` 还原/删除）；`report_tip()` 增 `user locale` 行 | 手工 `Locale=0804` 重启后 `ActivateLanguageProfile hr=S_OK`、`loaded=1`（`s6c-rpmsctf`）；`user=0x0409` 时 `0x80070057`（`r3b-locale409-nihao`） | **已修复（2026-12-15 Dec 基线复验通过）**：干净基线 `/tsf` 自动写 `Locale=00000804`，重启后 `user locale 00000804`，harness `after_create_window` 无显式 ACT 即 `ours=1`、`enumerate 0804 active=1` |
| DEF-017 | 2026-12-15 | 补 `Locale=0804` 后 TIP 能实例化（`loaded=1`），但按键不进 TIP：`ime_msgs=0`、`result_strs=0`，EDIT 里逐键 ASCII（记事本同样如此） | L1 局部（测试基线构建回退） | **不是平台问题，是基线构建差两个月**：克隆基线 `0.4.17-amd64-dev 20261013-8e478a2`（12-14 18:31 用 `ReactOS.img`/2026-10-13 重装），6084 是 `20261209-4b393a4`（12-09 换上的 CI artifact `48298563858`）。Oct 构建的 `msctfime.ime`（216,576 B）`CtfImeCreateThreadMgr` 返回 `E_FAIL` → 无 TIM → 任何 TIP 收不到键；补 UNICODE 位只过加载门（`flag=2`、`conv=1`），建 TIM 仍失败（`r3h`）。Dec 构建的同一文件（307,656 B）在 6084 上无显式激活即 `ours=1` + 键被吃 + 出「你好」 | 基线回到 Dec 构建：重取 CI artifact `48298563858` 或按 `4b393a4` 重跑构建，重建 `snapshots/libernt-amd64-base-*.qcow2`；同批撤掉 `rpmsctf.ime` 补丁（`/tsf` 不再部署，`IMM\IME File` 指回 `msctfime.ime`） | `FINDING-t1-success-why.md`、`t1-harness/t1-FINAL-nihao-20261214/`、`harness/s9-fine-grain-20261214/`、`ci-build-retry/result.md`、`r3d-ansibranch/`、`r3h-tim/`、`r3j-tim-origname/` | **已修复（2026-12-15 Dec 基线复验通过）**：`r3m-dec-nihao-space` 实测 `plain_load_flag` 全程 =2（`before_first_apply_layout`/`after_create_window`/`before_after_ImmGetContext`），`prop=0x000D000A`、`msctfime.ime/msctf.dll/rospinyin-tip.dll loaded=1`、无显式 ACT 即 `after_create_window ours=1`、cmd 实机 `nihao`+空格→候选窗→「你好」上屏 |
| DEF-018 | 2026-12-15 | LiberNT 上 GUI 中文正常、`/status` 报 `droid font present` + `fontlink present`，但 **cmd 里中文全是方框**（`echo 中文` 显示为点/框） | L1 局部（UI 字体链） | `tools/install-rospinyin/droid_font.hpp` 的 `kFontLinkFamilies[]` 只覆盖 6 个 UI 家族（Tahoma / MS Shell Dlg / MS Shell Dlg 2 / Microsoft Sans Serif / Segoe UI / Arial），**没有控制台字族**。conhost 的默认 TTF 面是 `Lucida Console`，`SystemLink` 里没有它就不会回退到 CJK 面，字形因此全是方块——字体装了、链接也写了，但没写在 cmd 用的那个家族上 | `tools/install-rospinyin/droid_font.hpp`（追加 `Lucida Sans Unicode`、`Lucida Console`、`Consolas`、`Courier New`），`/fontinstall` 由 6 家族变 `10/10 UI families`；无需改 install.cpp 的写入逻辑 | clone（Dec `4b393a4`）实机：`[fontlink] DROID.TTF chained for 10/10 UI families`；`echo RosPinyin 中文渲染测试` 与 `第一行：你好，世界 第二行：拼音输入法` 在 cmd 里全为真字形（含 `测` `试` `输`）；`m0/vm/libernt/evidence/ginject-clone/font-cmd-20261215/` | **已修复（2026-12-15）**；残留一条 L1：记事本用 Lucida Console 时 `测`/`试`/`输` 仍出点，显式选 `Droid Sans Fallback` 则完整——GDI fontlink 局部缺字，控制台路径不受影响 |
| DEF-019 | 2026-12-15 | 注入器在 Dec 构建上「报成功但没输入」：`TYPE` 每字符都回 `OK` 却不落地；`echo ABC:123 xyz_test` 只落 `echo   xyztest`（全部 Shift 字符丢失）；`CONSOLE parent` 恒 `pid=-1 err=87` | L1 局部（测试设施 tools/ginject） | 三条独立原因：①`KEYEVENTF_UNICODE` 被 `SendInput` 接受但 conhost 不消费（GUI 的 EDIT 收得到，控制台收不到）；②只填 `wVk` 的按键事件在该构建不携带修饰键状态，`VkKeyScanA` 得到的 Shift 组合被吞；③`gi-run.bat` 用 `start` 拉起 ginject，父进程已不是那台 cmd，`AttachConsole(ATTACH_PARENT_PROCESS)` 因而失败 | `tools/ginject/ginject.cpp`（新增 `TYPEKS`/`KEYS` 扫描码通道、`CONIN`/`CONINT` 走 `WriteConsoleInputW` 直写控制台输入队列，支持 CJK）、`tools/ginject/deploy-on-guest.sh`（`gi-run.bat` 改内联启动，不用 `start`）、`tools/ginject/README.md` | `CONIN echo ABC:123 xyz_test` 原样执行；`CONIN echo 中文测试成功 world` 渲染为真字形且 `CONSOLE parent` 回读 UTF-16→UTF-8 无损；`CONSOLE parent` 回读 610–750 字节含中文；`m0/vm/libernt/evidence/ginject-clone/font-cmd-20261215/` | **已修复（2026-12-15）**；`TYPE` 保留原语义（面向 GUI 控件），控制台一律用 `CONIN` |
| DEF-020 | 2026-12-15 | LiberNT Dec 基线 TIP 能实例化、能打「你好」，但**任务栏通知区没有输入法图标、浮动工具条也不出现** | L1 局部（TSF 前端 UI 接入） | ①工具条：IMM32 由 `activate_session()` 调 `UiToolbarShow` 并以 `ImeSessionState`/`Win32Host(himc)` 取状态，TIP 的 `Activate` 只 `AdviseKeyEventSink`、会话键为 `ITfContext*`、状态在 `imfw::tsf::Session`，两处都不适用；②托盘：Dec 镜像默认不起 `ctfmon.exe`，且 `msutb.cpp` 的 `CTipbarWnd::ShowFloating` 与 `langbarmgr.cpp` 的 `CLangBarMgr::s_ShowFloating`/`s_GetShowFloatingStatus` 均为 `E_NOTIMPL`（`Shell_NotifyIconW` 经 explorer 托盘实测可用） | `framework/platform/win32/imm32/ime_ui.h`（`UiToolbarBridge` + Set/ClearBridge）、`framework/platform/win32/ui/ui_session_context.hpp`、`framework/platform/win32/ui/ime_ui.cpp`（桥分支，IMM32 路径不变）、`tip/tip_internal.hpp`、`tip/tsf_text_service.cpp`、`tip/tsf_key_sink.cpp`、`tip/tsf_toolbar.cpp`（新）、`tip/tsf_tray.cpp`（新）、`tip/tip_res.rc`、`tip/CMakeLists.txt`（+`shell32`） | clone（QMP 6615）实机：新 cmd 工具条 7 图标出现；托盘溢出区玫瑰图标 + tooltip「RosPinyin 拼音输入法」；点托盘切中/英工具条首图标同步玫瑰↔A；Width/Glyph 点击生效；齿轮打开「RosPinyin 设置」模态框（`act=5`→`pre-configure`/`post-configure`，取消可关）；Keyboard 弹出软键盘标点页；最终产物 `e9668d01…`/3,563,533 B 重部署 `nihao`+空格→「你好」；`check_m1` 195/195、`check_docs` 7/7。证据 `m0/vm/libernt/evidence/tsf-t2/toolbar-tray-20261215/` | **已修复（R3/T4 UI 可见性实机通过；2026-12-15 补：设置框修复 DEF-025、字体 DEF-026、安装器字体 DEF-027、T2 反向互斥与选字/翻页实机取证）**；残余（2026-12-15 第二轮 owner 目检）：**工具条不消失、托盘多图标（枇杷重复）均已无**；托盘右键菜单未自动取证（菜单可点验）；`INST64.EXE` 与 TIP 双包哈希已同步（`caec75fc…`/`1337a4ae…`） |
| DEF-021 | 2026-12-15 | 托盘「语言图标」呈纯白方块（中文态/英文态同样白），与玫瑰输入法图标属于两套独立通知图标；不影响输入通路 | L2 平台侧（独立问题单，owner 明确不纳入第 20 轮 dev-loop） | 待定位。clone 实机白块 tooltip = `Chinese (Simplified, China)`，与 TIP 玫瑰图标不同源；系统色实测正常（`HIGHLIGHT=D77800`、`HIGHLIGHTTEXT=FFFFFF`、`WINDOW=FFFFFF`，见 `diag2.png` 中的 `SYSCOL.TXT` 输出）。源码层面 kbswitch `CreateTrayIcon`（`4b393a4-kbswitch.c:688-780`）在存在 `IME File` 时优先 `FakeExtractIcon` 取 IME 首个图标组；仓库内 `rpmsctf.ime` 首组是 32×32 1bpp 的「UNICODE」图标，按 `SM_CXSMICON` 缩到 16×16 后近乎无特征——为高置信来源，但分支尚未实机证实，不写成定论 | 独立问题单；第 20 轮不改平台/kbswitch/语言图标路径，遵循 K4「不影响其他平台」。后续修复需另开 dev-loop 并先补分支取证 | `hover1z.png`（白块 + tooltip）、`eng3z.png`（英文态同样白）、`ovw1.png`/`11-tray-overflow-three-icons.png`（两套图标并存）；分析记录见 `.devloop/S0-需求澄清.md` §O1 复核 | **独立平台侧问题单，待定位**；第 20 轮 K5/AC1 只约束玫瑰图标计数/显隐，本项不在其范围内 |

| DEF-024 | 2026-12-15 | 真 Win11（26200.9974）用本 TIP：**记事本激活并打字时绝大部分时间不显示输入条/工具条**；Win+D 回桌面工具条与托盘图标不消失；Win+Space 切到微软拼音后我们的浮工具条仍残留 | L2 跨平台（TSF/TIP 前台判据；改动只在 `tip/` 前端，按 A 方案判据修正走 L2 记录） | ①Win11 Notepad 顶层窗口线程与 TIP 线程不同但同进程（窗口线程 2068，TIP 槽位 4844/2284），旧判据只认 `thread == GetCurrentThreadId()`，全部槽位 `want=0`；②Win+D 恢复后记事本前台但同一 TIP 的 `ITfThreadMgr::GetFocus` 仍为空（实测 492 个看门狗 tick `tsf=0`），仅靠 focus document 继续拒绝；③Win+D 回桌面时 Progman 属 explorer 且其 TIP 线程 4748==前台窗口线程并 `tsf=1`，同线程分支把桌面当文本宿主 | `tip/tsf_tray.cpp`（同进程进程门 + `has_input_focus()` + `is_shell_surface()`）、`tip/tip_internal.hpp`（`m_tsf_foreground`/`set_tsf_foreground`/`has_input_focus`）、`tip/tsf_key_sink.cpp`（OnSetFocus 记录并清 stale active ctx）、`tip/tsf_toolbar.cpp`（set_active_context 标 live）、`tip/tsf_text_service.cpp`（Deactivate 清标志）、`tools/check_m1.py`（DEF020-A8..A10） | 真 Win11（VBox `win11` 26200.9974）：clean DLL `ef3f9866…`（3,568,268 B）经 admin cmd 同口径部署 `C:\Windows\System32\rospinyin-tip.dll` + regsvr32 + `INSTALLTIP.EXE` 退出 0，自动写出 `IconFile=C:\Windows\System32\rospinyin-tip.dll`/`IconIndex=0`；重启后记事本激活即见 7 图标工具条+托盘玫瑰，`nihao` 出候选 `1.你好…9.腻` 空格上屏「你好」（`102/103`、`112/113`）；Win+D 回桌面工具条消失（`114-wind-clean2.png`）；恢复后 Alt+Tab 激活记事本输入 `zhongwen` 出候选 `1.中文…` 并上屏「中文」，工具条全程可见（`121/122`）；`check_m1` 205/205、`check_docs` 7/7、`check_core` 10/10。证据 `m0/vm/win11/evidence/def020-a-win11-r2/` | **已修复并真 Win11 复验**；残余：Win+Space 切到微软拼音时我们的自画工具条仍残留（`123-switch-ms.png`，需按活动 TIP profile 过滤，另开单）；Win10 补 dat 复验、右键菜单/设置框 21 子控件/图标计数序列未取证 |
| DEF-022 | 2026-12-15 | owner 实机：真 Windows 10/11 可切换本 TIP，打字时**有组合窗、无候选窗且字不上屏**；Win11 还表现为绝大部分时间不显示输入条 | L2 跨平台（TSF/TIP 候选 UI 与上屏链路；首轮为测试环境缺数据，非产品缺陷） | **Win11 已定位：首轮部署只复制了 TIP DLL，未把 `rospinyin.dat`/`rospinyin-lexicon.dat` 放进 64 位 `System32`。release 构建把 `kBuiltin[]` 编译成空表，因此候选为空、空格无提交。** 补两份 dat（sha `db0c7bcf…` / `a89ec5e5…`）后，cmd 中 `nihao` 出候选 `1.你好 2.你…`，空格上屏「你好」；`UiShowAt`/`InsertTextAtSelection` 本身正常。Win10 现象大概率同源，待按同口径补 dat 复验 | 交付/测试流程需保证 64 位 System32 同时有 DLL + dat + lexicon（ installer `/tsf` 已有 64 位视角逻辑，但本轮手工部署漏了）；产品代码零改动。输入条显隐需在 owner 的宿主/语言组合下复验（已由 DEF-024 修复） | `m0/vm/win11/evidence/def020-a-win11/result.md` §12:58 复测：`71-nihao-with-dat.png`、`72-commit-with-dat.png`；clean DLL 复验见 DEF-024（`112/113`、`121/122`） | **Win11 已澄清并复验（补 dat 后候选与上屏通过；clean DLL `ef3f9866…` 上 `nihao`/`zhongwen` 均出候选并上屏）**；Win10 待补 dat 复验。原「维持 A」裁决撤回，但该现象不构成新代码缺陷，不并入 `7251be8` |
| DEF-023 | 2026-12-15 | Win11 通知区只有语言图标 `简体`，**没有本 TIP 的输入法品牌图标**；对照微软拼音有 `简体` + `拼` 两个图标 | L2 跨平台（TSF/TIP 品牌图标注册；已定位为交付元数据缺失，不需先实现 GetIcon） | **已定位：`INSTALLTIP.EXE` 写出的 LanguageProfile `IconFile` 为空串，Win11 平台无图可显示。** 手动 `reg add …\LanguageProfile\0x00000804\{C0F7AF71-…} /v IconFile /t REG_SZ /d C:\fixA.dll /f` 后，通知区立即出现玫瑰品牌图（`72-tray-wide.png`）。故 S1 R1「平台无品牌图可托管」的旧判据错误；平台通道一直在，只是我们没填。A 自画浮动手工具条不是通知区品牌图 | 修复交付流程：`DllRegisterServer`/`INSTALLTIP` 写入 `IconFile=<交付 DLL 路径>`、`IconIndex=0`；正式路径不能写临时 `C:\fixA.dll`。无需先做 `ITfLangBarItemButton::GetIcon`（H1 降为备选） | owner 12:58 实机对照；`m0/vm/win11/evidence/def020-a-win11/result.md` §12:58 复测注册表回读与 `72-tray-wide.png` | **已修复并 Win11 复验**：`tip/tsf_register.cpp` 的 `AddLanguageProfile`/`register_machine_profile` 现写自身 DLL 路径的 `IconFile`/`IconIndex=0`，`check_m1` 增 DEF020-A7 锁定；clean DLL `ef3f9866…` 经 `regsvr32` 自动写出该值，Win11 任务栏显示玫瑰品牌图（`112/113`） |
| DEF-025 | 2026-12-15 | LiberNT 上「RosPinyin 设置」模态框只显示标题与「取消」/「确定」，其余 40 个子控件区域空白 | L1 局部（Win32 UI 绘制） | 消息追踪（`DLGTRACE.TXT`）证实 42 个子控件全部 `vis=1` 且都收到 `WM_PAINT`，但 LiberNT 的父窗口背景擦除不遵守 `WS_CLIPCHILDREN`：每次子控件绘制后又收到 `WM_ERASEBKGND`（一轮 22 次交错），灰底把已画控件全部盖掉，只剩最后绘制的「取消」。独立 `dlgtest` 证明子控件类本身可正常绘制 | `framework/platform/win32/ui/settings_dialog.cpp`：`WM_ERASEBKGND` 改为自行 `CreateSolidBrush(RGB(192,192,192))` 填充，填充前遍历 `GW_CHILD` 并把每个子窗口矩形 `ExcludeClipRect` 排除；`WM_PAINT` 只 `BeginPaint/EndPaint`（不再覆盖子控件）；临时追踪代码已移除 | clone（QMP 6615，干净基线与新构建 DLL `caec75fc…`/3,573,712 B）：设置框全部可见（每行候选数 9、翻页键 `-/= ,/.`、候选排列 横排、界面字号 12、候选颜色 00000000、8 个禁用复选框、确定/取消），点「确定」正常提交关闭；`check_m1` 216/216（DEF025-B1..B3）；证据 `m0/vm/libernt/evidence/def020-cleanup-20261215/verify-final-20261215/` | **已修复（2026-12-15 干净 clone 实机复验通过）** |
| DEF-026 | 2026-12-15 | 装好 `ROSESYM.TTF` 后软键盘键面符号反而缩成小点（此前缺字体回退 Droid Sans Fallback 时反而可读） | L1 局部（字体度量/交付） | U6 合并产物沿用 NotoSansMath 的 `OS/2.usWinAscent/usWinDescent=3105/2550`（hhea 1480/-738，unitsPerEm 1000）；GDI `CreateFontW(正 lfHeight)` 把 lfHeight 映射到 winAscent+winDescent 单元，16 px 下字形只有约 1/3。实测 5 变体：legacy h16 `asc=9 desc=7` 墨迹宽 21 px；Droid `asc=13 desc=3` 宽 78 px | `tools/fonts/build_rose_symbol.py` 新增确定性 `remediate()`/`fix_vertical_metrics()`（对旧 pin `bbb6c119…` 用 fontTools `recalcTimestamp=False` 只改 hhea/typo/win 度量四组，其余表逐字节不变）；新 pin `3c504706…`/221,504 B；重生成 `rose_symbol_font_data.hpp`，同步 `rose_symbol_font.hpp`、`tests/installer_logic_test.cpp`、`docs/font/ROSE-SYMBOL-FONT.md`；`INST64.EXE`/`INST32.EXE` 重建携带新字体 | `build_rose_symbol.py --check` OK（sha `3c504706…`）；新度量 hhea `1069/-293/0`、sTypo `1069/-293/0`、win `1069/293`，16 px 下 `asc=13 desc=3`、墨迹宽 84 px；clone `/tsf` 后 `rhash C:\Windows\Fonts\ROSESYM.TTF`=`3c504706…`/221,504 B，重启后标点/注音/数学页键面正常可读；`check_m1` 216/216（DEF026-B1..B3）、ctest 33/33；证据同上 | **已修复（2026-12-15 干净 clone 实机复验通过）** |
| DEF-027 | 2026-12-15 | 功能缺口：CLI `/tsf`、`/tsfdefault` 安装 TIP 时不安装软键盘字体，LiberNT 上无 GUI shell 代劳，装完 `ROSESYM.TTF` 缺失导致键面空白/回退字体 | L1 局部（安装器） | 字体安装原先只在两个 GUI 的 `rose::install()`；CLI TIP 分支只复制 DLL/dat/lexicon | `tools/install-rospinyin/install.cpp`：`install_tip_font()` 在 `/tsf`/`/tsfdefault` 末尾调用 `rose::install(kPinyinInstallKey)`（缺失才装、已有保留并提示）；`remove_tip_font()` 在 `/tsfu` 先采样 `rose::owned()` 再 `rose::uninstall()`；自有副本升级时刷新字体，被 GDI 占用则暂存 `ROSESYM.NEW` 并登记重启替换；`/tsfu`（及 `/u`、桥组件）对占用中的 DLL/font 登记 `MOVEFILE_DELAY_UNTIL_REBOOT`；更新 `tools/check_m1.py`（DEF015/016、TIPFONT-B1..B4）与 `tools/syntax_stub/windows.h`（CI 全量语法检查所需 API） | clone 干净基线：`/tsf` 输出 `bundled RoseSymbol soft-keyboard font installed (ROSESYM.TTF); reboot to render key faces`，`rhash` 回读与 pin 一致；`/tsfdefault` 再次运行输出 `already present; left untouched`；`check_m1` 218/218、ctest 33/33、CI Win32 语法桩 `SYNTAX_OK`；实机另验占用中字体重启替换与 `/tsfu` 占用中 DLL/font 重启删除（重启后 System32 仅剩 200 B `rospinyin-settings.dat`）；证据 `verify-final-20261215/` | **已修复（2026-12-15 clone 实机复验通过）** |
| DEF-028 | 2026-12-17 | owner 在 6082 实测：点软键盘「其他」类别下拉按钮，若鼠标停在按钮中部，一松开左键就自动选中最下排「希伯来」键面；只有按住拖到目标项再松开才能正常选 | L1 局部（软键盘 UI 消息时序） | `SoftKeyboardWindow::on_click` 在 `WM_LBUTTONDOWN` 里同步调 `show_other_menu()`→`TrackPopupMenu`。菜单进入模态循环时左键**仍处于按下状态**，随后的 button-up 被菜单当作「确认当前悬停项」。弹出菜单用 `TPM_BOTTOMALIGN` 从按钮底边向上生长，按钮中部正对着菜单最后一项（page 24「希伯来」，是 17→24 共 8 项的最下排），于是普通单击就误选末项 | `framework/platform/win32/ui/ui_window.h`（新增 `virtual on_left_up`，默认空）、`framework/platform/win32/ui/ui_window.cpp`（`WM_LBUTTONUP` 分发）、`framework/platform/win32/ui/soft_keyboard.h`（`on_left_up` override + `other_tab_armed_`）、`framework/platform/win32/ui/soft_keyboard.cpp`（「其他」格按下只 arm、抬起复核位置后再弹菜单，`dismiss()` 清 arm）、`tools/check_m1.py`（DEF028 门禁）——均在软键盘功能影响模块内 | 待补：宿主 `check_m1` DEF028 断言 + 干净 guest 6082 实机单击/拖选双路径 | 已修复；6082 注入实测（2026-12-18）单击「其他」只弹出菜单，未自动选希伯来（见 m0/vm/evidence/def030-6082/09-softkeyboard-other.png） |
| DEF-029 | 2026-12-17 | owner/测试人员 6082 实机裁决：输入法工具栏图标是 artcraft 重绘前的旧版（中英标点按钮为「空心圆+水滴逗号」，非新版音符形） | L1 局部（交付打包） | 源码 `ui_icon_raster.hpp`、独立 `rospinyin.ime`、check_icons 52/52 均已是 12-15 artcraft 重绘；但 GUI 安装器 `install-rospinyin-gui.exe` 内嵌的 IME 来自 checked-in `tools/install-rospinyin/payload_base64.hpp`（12-14 生成），其 IME 源 SHA `32df1509…`（1,186,507 B）**不含 artcraft 字节**。owner 从 HTTP 下载 GUI 安装器安装后，装进去的是旧 IME → 6082 显示旧图标。上一轮重建只更新了独立 .ime 与 GUI shell，漏了重打包 payload | `tools/install-rospinyin/payload_base64.hpp`（用 `pack_payload.py` 以 CI 权威 IME/DAT/CLI/LEX 重生成；内嵌 IME 现为 `b38ad9ab…`、含 artcraft）、`tools/check_gui_payload.py`（新增门禁：payload 内嵌 IME SHA 必须等于本批构建 IME）、`.github/workflows/ci.yml`（release 组装前调用该门禁）、`m0/share/install-rospinyin-gui.exe`（重编部署，新哈希 `25a1999a…`）、`docs/DEFECTS.md` | 红：旧 payload 跑 `check_gui_payload.py` 报 `embedded 32df1509… != built 23379e13…`（exit 1）；绿：重生成后 PASS、新 GUI EXE 内嵌字节 = 新 IME 压缩字节且旧字节不存在、导入表干净、HTTP `sha256sum -c` 13/13 | 已修复（宿主红绿 + CI release 门禁 `check_gui_payload.py`；0.2.3 打包沿用新 IME 并过门禁） |
| DEF-030 | 2026-12-17 | 6082 Firefox 52.9 ESR：有组合窗/候选窗，但不在当前光标处；选字后地址栏/搜索栏不上屏 | L1 局部（IMM32 UI/提交路径；若补平台组合串桥则升 L2） | ① `caret_anchor()` 只用 `GetFocus()+GetCaretPos()`；Firefox 无 Win32 caret，锚点落到 focus HWND 的 client 原点。Firefox 52 `IMMHandler::HandleQueryCharPosition` 支持 `WM_IME_REQUEST/IMR_QUERYCHARPOSITION(0x0006)` 并填 `IMECHARPOSITION.pt`，我们未发该请求。② `ImeToAsciiEx` 只返回 `WM_IME_CHAR` TRANSMESSAGE；Firefox 52 `IMMHandler::OnIMEChar` 明确 `mConsumed=true` 且不插入文本（注释写明提交应由 `WM_IME_COMPOSITION` 处理），`HandleComposition` 仅在 `GCS_RESULTSTR` 时提交；ReactOS imm32 无 `ImmSetCompositionString`，我们不发 `WM_IME_COMPOSITION`，故 Firefox 收不到提交文本 | 已按 [docs/plan/DEF-030-COMPAT-COMMIT-PLAN.md](plan/DEF-030-COMPAT-COMMIT-PLAN.md) 实施（owner 2026-12-18 确认方案，接受「孤儿应用不保」边界）：腿 A 提交改走 IMM32 标准 `WM_IME_COMPOSITION/GCS_RESULTSTR`（`result_string.cpp` 经 `ImmLockIMC`/`ImmReSizeIMCC`/`ImmLockIMCC` 写 `COMPOSITIONSTRING.ResultStr` 并成对解锁，失败/超 4096 单元回退 `WM_IME_CHAR`；`key_translate.cpp::emit_commit` 先写 IMC 再返回唯一一条 `WM_IME_COMPOSITION`）；腿 B `caret_anchor()` 先 `SendMessageTimeoutW(focus, WM_IME_REQUEST, IMR_QUERYCHARPOSITION, …50ms)` 取 `IMECHARPOSITION.pt`（`anchor_from_caret=3`），未应答再回退 `GetCaretPos()`/鼠标；`focused_window()` 复用软键盘焦点解析。改动：`framework/include/imfw/emit_text.hpp`、`framework/src/emit_text.cpp`、`framework/platform/win32/imm32/{imm32_ddk.h,result_string.h,result_string.cpp,key_translate.h,key_translate.cpp,imm_entry.cpp,ime_ui.h}`、`framework/platform/win32/ui/{ime_ui.cpp,ui_session_context.hpp}`、`framework/platform/win32/CMakeLists.txt`、`xingma/CMakeLists.txt`、`tests/emit_text_test.cpp`、`tools/check_m1.py`、`tools/syntax_stub/{windows.h,imm.h}`、`.github/workflows/ci.yml` | 宿主：`ctest` 34/34（含 `emit_text` 新增标准槽/容量/长度/回退断言）、`check_m1` 226/226（DEF-030 提交/IMC/锚点断言）、`check_core` 10/10、`check_docs` 7/7；CI 同款 `g++ -fsyntax-only -Itools/syntax_stub` 全通过（含新增 `result_string.cpp`）；i686（GCC14 posix）与 x64 交叉构建均成功，`objdump -p` 见 `ImmLockIMC/ImmUnlockIMC/ImmLockIMCC/ImmUnlockIMCC/ImmReSizeIMCC/ImmGetIMCCSize` + `SendMessageTimeoutW`、无 Win7+ 家族符号；`xingma` 构建通过。6082 实机复验待 owner | **已实施并通过 6082 实机验收（2026-12-18）：Firefox 页面搜索框/地址栏/顶部搜索栏组合窗与候选窗贴光标（trace caret=3）且 `你好` 仅上屏一次；记事本提交一次（字节核对）；软键盘「其他」单击正常。cmd 未激活 conime，未计入通过；Qt/GTK/Tk 未装未抽测。证据见 m0/vm/evidence/def030-6082/README.md** |
| DEF-031 | 2026-12-20 | Haiku 真机 StyledEdit 敲 `nihao`：先是 `nihao你◆◆`（原字母+乱码），经第一轮修复变为 `nihao你好`（原拼音残留+确认文本双份上屏） | L1 局部（Haiku adapter；根因在公共框架 `apply_commit` 时序，若根治上抬至跨平台契约则升 L2） | 公共框架 `framework/src/host_key.cpp::apply_commit()` 在 commit 时先经 `finish_composition()` → `host.hide()` 发出 `B_INPUT_METHOD_STOPPED`，早于平台 adapter 发出 `be:confirmed=true` 的 CHANGED。Haiku `BTextView` 收到 STOPPED 即 `delete fInline`，把蓝色组合串 `nihao` 固化为正文；随后的 confirmed CHANGED 因 `fInline == NULL` 被丢弃，只剩逐字符 KeyDown 插入的「你好」追加其后。另 `be:selection` 是双值 int32 数组（消费端 `FindInt32(...,0/1)`），原只发单值 → 替换范围未定义。Win32 走 `WM_IME_CHAR`/`WM_IME_COMPOSITION`，不受 inline 事务约束，故该雷仅在 Haiku 踩响 | Haiku 适配层：`framework/platform/haiku/haiku_host.{h,cpp}`（`hide()` 延迟 STOPPED 为 `fStoppedPending`、`commit()` 先发 confirmed CHANGED 再 `flush_stopped()`、selection 补双值）、`ime_addon.cpp`（cancel/deactivate 改走 `end_transaction()` 真发 STOPPED）；门禁 `tools/check_core.py`（A3-order）；回归哨兵 `m0/share/haiku-build/imhost.cpp`。**公共 `framework/src/`、`framework/include/` 零改动，Win32/Linux 运行时零影响** | `check_core.py` 22/22（含 A3-order 顺序断言）；两包重打（build 138 条目 / release 145 条目）源码三向同步；imhost 新增 `stopped_early`/`commit_sel_values` 哨兵，待 owner 真机跑 `build_imhost.sh` 复验；现象铁证 `m0/vm/evidence/nihao-nihao-both.png` | **Haiku 适配已落地，待 owner 真机复验**；按 owner 2026-12-20 裁决「先做 Haiku 平台适配」，公共框架根治（令 `apply_commit()` 不主动 hide、STOPPED 决定权下放各 adapter）挂起，待第三平台接入时统一处理 |
| DEF-032 | 2026-12-20 | Haiku 真机切到 RosPinyin 后第一次打字卡顿、StyledEdit 假死数秒；首字之后恢复流畅；同时 owner 确认 `nihao` 不再提交原英文字母（DEF-031 修复生效的正面证据） | L1 局部（Haiku adapter） | 码表构造被放在**第一次 `B_KEY_DOWN`** 的 `Filter()` 路径：`acquire_session()` → `create_engine()` → `scheme_instance()` → `new PinyinScheme()` → `load_pinyin_table()` 读 `rospinyin.dat`(1,088,122 B) + `rospinyin-lexicon.dat`(6,530,601 B)、SHA-256 校验、建 ~44k 条 `std::map`/`std::set` 索引。全过程在 `Filter()` 的 `BAutolock fLocker` 临界区内同步执行，而 Haiku `input_server` 是**单进程服务所有应用**，其线程被占住数秒 → 所有 app 的键盘输入冻结，表现为 StyledEdit 假死。非死锁，纯 CPU/IO 阻塞；后续按键命中已构造的 function-local static，故只卡第一次 | Haiku 适配层 `framework/platform/haiku/ime_addon.cpp`：`RosPinyinMethod` 新增 `fWarmedUp` 标志；`MethodActivated(true)` 在**取 `fLocker` 之前**调用 `imfw::scheme_instance()` 预热码表（此刻 `fActive` 仍为 false、无 Filter 在途，锁外执行不阻塞），并用 `system_time()` 打 syslog 计时；`Filter()` 首次按键只剩 O(1) 的 `create_engine()`（shared_ptr 拷贝）。**公共 `framework/src/`、`framework/include/` 零改动，Win32/Linux 零影响**；未引入任何线程（项目因 SIGILL 明确规避 BLooper/线程） | `check_core.py` 23/23（新增 A3-warmup 断言：预热必须在 `MethodActivated` 的 `BAutolock` 之前、用 `scheme_instance()` 触发、`fWarmedUp` 幂等）；码表体量实测 6.5MB+1MB；待 owner 真机 `build-a3.sh` 重部署后：切换输入法时应有一次可感知的短暂停顿（预热），随后首次打字不再假死，syslog 见 `scheme warm-up … us (on activation)` | **2026-12-20 晚：预热方案已撤销（真机打脸）**——owner 反馈「切换输入法时卡死、窗口失去响应」，HMP 只读抓帧铁证 `scheme warm-up 8177134 us`（8.18 秒同步阻塞）+ `usage: shutdown [-rcqa]`（重启参数错误）。根因：`MethodActivated` 是 Deskbar 菜单**同步回调**，在其中跑 8.18 秒预热会冻结整个桌面，比原「首次按键卡几秒」更严重；此前「切换有停顿预期、可接受」的取舍判断**错误**。已撤销同步预热（`ime_addon.cpp` 删 `fWarmedUp`/`scheme_instance()`/`system_time()`；门禁 A3-warmup 反转为 A3-no-sync-warmup，23/23）。根治转 DEF-033（owner 裁决提前实施）。证据 `m0/vm/evidence/haiku-a3-tray/freeze-now.png` 等四帧 |

| DEF-033 | 2026-12-20 | **优化需求（非缺陷）**：码表加载在启动时产生约 25 万次堆分配，Haiku 上表现为首次打字卡顿（已由 DEF-032 在 adapter 层绕开）；公共层根治时点需要独立排期 | L2 公共框架优化需求（2026-12-21 实测重估：**中优先级**，M7 末/M8 初做 companion 索引原型，目标 O2 TOTAL < 300ms；详见本节末"2026-12-21 实测重估"） | `imfw::CodeTable::load_dat()`/`load_lexicon_dat()`/`build_index()` 把磁盘上**本已 mmap-friendly 且按 key 排序**的 dat（`dat_format.hpp` 设计目标第 8 行：`No pointers, no relocation needed`；`LexCode` 注释：`binary-search the pool without a second index`）全量反序列化进 `std::vector<Entry>`/`std::map`/`std::set`。实测 dat 头：字符表 44,683 条、词库 109,428 词条 + 102,105 个 LexCode key → 约 15.2 万次字符串构造 + 10.2 万组 map 节点/vector ≈ **25 万次堆分配**；`validate_lexicon()` 另全量遍历 6.3 MB。注：前缀插入仅 503 次（419 音节），不是热点 | 公共框架 `framework/include/imfw/code_table.hpp`（`CodeTable` 内部表示、`TableEntry`/`TableWord` 值语义保持）、`framework/src/code_table.cpp`（新增零拷贝 view 加载路径）、`pinyin/host/dat_source_win.cpp` + `pinyin/host/dat_source_haiku.cpp`（blob 所有权随 `TablePtr` 传递）、`tests/code_table_test.cpp`。**`dat_format.hpp` 不改**（`status: freeze`，布局由 mkdat sha256 与 lexicon_guard 钉死）；`scheme`/`engine` 调用面仅 `is_code`/`is_prefix`/`lookup`/`lookup_words` 四 API，不改 | **2026-12-20 实测修正方案前提**：原以为「dat 按 key 排序可直接二分、无新增文件」，实测推翻——词库 `LexCode` key 带声调且严格有序，但查询用 `syllable_of()` 去声调后**9,288 处逆序 + 17,248 重复 key**（102,105 词条→84,857 唯一），故词库不能直接对 dat 做去声调二分。字符表 `SylEntry` 无声调按名排序、可零拷贝二分 ✓。修正方案：**A 预生成 companion 索引**（构建期把去声调 key 排序 + bucket 扁平化，运行时 mmap 二分；实测辅助索引约 1.86 MB）＋字符表零拷贝；B 纯零拷贝 view 对词库不成立；C arena/flat container（降到几万但仍是构建期成本） | **owner 2026-12-20 裁决提前实施**（原 M8）；同步预热已撤销（DEF-032 晚补记），根治待 companion 索引方案定型后落地。此前行"零拷贝 view 无新增文件（推荐）"判断已被实测证伪，见 `m0/vm/evidence/haiku-a3-tray/REPORT.md` |

| DEF-034 | 2026-12-31 | **快捷键冲突（Win32 全局热键）**：同时装有 ≥2 个键盘布局/输入法时，按 `Ctrl+Shift+G` 切 `[快]/[全]` 会把活动布局切到下一个输入法（6082 上切到 RosXingMa），`[快]/[全]` 未翻转，随后 `uriyue` 被形码按 4 码截成 `uriy`；同族的 `Ctrl+Shift+S`（整句开关）、`Ctrl+Shift+Space`（备用中英切换）同险。只装 RosPinyin 一个布局（6081）不触发 | L2 跨模块（公共框架 Win32 热键策略 FR-D5 与系统 `Ctrl+Shift` 布局切换热键冲突；修复将触及 `framework/platform/win32/imm32/key_translate.cpp` 热键表、工具栏/文档文案与 `check_m1` 热键契约） | 框架自有热键全部以 `Ctrl+Shift` 起始（`key_translate.cpp:23-25,60-73`：`kModeToggleVk='G'`、`kSentenceToggleVk='S'`、`kLanguageToggleVk=VK_SPACE`），而 `Ctrl+Shift` 同时是 ReactOS 全局键盘布局切换热键；IME 只能在按键送达自己（`ImeProcessKey`/`ImeToAsciiEx`）后识别组合，无法抢在系统全局热键之前拦截。单布局时无可切目标故症状被隐藏；6082 同装 RosXingMa 必现 | 待定（需另开 dev-loop S0 重选触发键，避开 `Ctrl+Shift`/`Alt+Shift` 系统热键）：候选 A 以工具栏入口/双击式手势为主、旧热键降为可选；B 换 `Ctrl+Alt+X` 类组合；C 仅单布局启用旧热键。落点：`key_translate.cpp`、`ime_ui.h:61` 注释、`tools/check_m1.py` 热键断言、`docs/handover/HANDOVER.md:537`、`docs/plan/COMPATIBILITY-TEST-PLAN.md` C6 与 release notes | 6082 实测（U1 第 21 轮 S8 验收）：`m0/vm/evidence/umode-6082/steps/54-rshiftg.png`、`zz-58-tray.png`；同轮改点工具条「快/全」图标成功切 `[全]`（`42-click-glyph.png`、`47-glyph-done.png`）；6081 对照 `Ctrl+Shift+G` 正常（见 [S8-实机验收](../.devloop/rounds/U1-U模式部件拆字/S8-实机验收.md) §1、§2 注、§4-3） | **未修，待排期**（2027-01-01 owner 指示登记；不阻塞 U 模式 AC7，另开 dev-loop 修复） |

### DEF-034 详情

- 类型：真实缺陷（快捷键冲突），不是 U 模式回归。2026-12-31 23:5x 在 U1 第 21 轮 6082 stable 实机验收中暴露；2027-01-01 00:06 owner 指示「记录快捷键冲突这个缺陷」后登记，本轮只登记不修。
- 复现（6082 stable，同时装有 RosPinyin 与 RosXingMa 两个输入法布局）：中文态记事本 → 按 `Ctrl+Shift+G` → 工具条 `[快]` 不翻 `[全]`，活动布局变为 RosXingMa；随后键入 `uriyue` 只被形码收 4 码 `uriy`（RosXingMa 定长 4 码），U 模式不触发。改点工具条第 4 个图标（快/全）可正常切到 `[全]`（同轮 AC7 用此法，需 QMP 绝对坐标点击，VNC 鼠标在此机漂移）。
- 对照（6081 nightly，仅 RosPinyin 一个输入法布局）：`Ctrl+Shift+G` 正常把 `[快]` 翻到 `[全]`（S8 §1 部署记录），故只在多布局共存时出现。
- 影响面：`Ctrl+Shift+G`（`[快]/[全]`，FR-D5）、`Ctrl+Shift+S`（整句开关）、`Ctrl+Shift+Space`（备用中英切换）三个 `Ctrl+Shift+X` 热键。中文输入本身不丢键，但用户会被静默切到另一个输入法，体感等同「切输入法失败」；多布局（尤其同时装 RosXingMa/形码或系统多语言布局）为常见配置，命中面不低。
- 根因判断（机制层，未再深挖 ReactOS win32k 热键触发点）：框架热键与系统热键共用 `Ctrl+Shift` 起始组合；`key_translate.cpp` 只在按键进入本 IME 后才看到 `G`/`S`/`Space`，对系统把同一组合当布局切换无能为力。修复前 S0 需先确认 ReactOS 是「按下 Ctrl+Shift 即切」还是「释放时切」，判断能否靠消费键消息规避（预判只能避开，不能拦截）。
- 历史关联：`docs/handover/CHANGELOG.md` 已有 `Ctrl+Shift+G` 的两次修补记录（2026-11-23「G 进拼音串 + 候选不即时重建」）与「备用热键 Ctrl+Shift+Space」设计，属同一族热键的历史欠账；`docs/releases/` 多份发布说明写明 `Ctrl+Shift+G` 切换，改键时需同步 release notes 与 `HANDOVER.md:537`。
- 处置：未修待排期，建议单独立小轮次（S0 重选热键 → S1 影响面 → 实现 + 6082 多布局实机复验 + 6081 回归）。U1 第 21 轮回写：S8-实机验收 §2 注 / §4-3 已改为指向本条；`DEFERRED-BACKLOG.md` §5.1 C 层已登记。

### DEF-031 详情

- 来源：owner 2026-12-19/20 真机反馈两轮——切到 RosPinyin 后敲 `nihao`，先出现 `nihao你◆◆`（原字母 + 乱码菱形），修复 commit 协议后又出现 `nihao你好`（拼音原串残留 + 确认文本双份）。owner 裁决：「给平台层记一条缺陷，先做 haiku 平台的适配」，即本条按 L1 局部登记于 Haiku adapter，公共框架层根治挂起。
- 期望行为：aware 视图（StyledEdit 的 BTextView）收到确认时，蓝色组合串 `nihao` 应被最终文本「你好」**替换**，屏幕只留「你好」，无拼音残留、无乱码。
- 根因链（三段，逐层剥开）：
  1. **乱码 `◆`**：`replay_commit` 用 `AddData(B_STRING_TYPE, bytes.data(), 3)` 塞 `e4 bd a0` 无 NUL 结尾，`FindString` 读越界 → 改为 `CHANGED(be:confirmed=true)` 承载最终 UTF-8 文本，raw B_KEY_DOWN 移除。
  2. **双份上屏**：公共 `host_key.cpp::apply_commit()` 内部先 `finish_composition()` → `host.hide()` 发 STOPPED；Haiku adapter 的 confirmed CHANGED 在其后才发。BTextView 见 STOPPED 即 `delete fInline`，`nihao` 固化成正文；confirmed CHANGED 因 `fInline == NULL` 被丢弃，「你好」另起插入 → `nihao你好`。
  3. **范围未定义**：`be:selection` 是双值 int32 数组，消费端用 `FindInt32(..., 0/1)` 读 start/end；原只发单值，替换范围不确定。
- 修复（Haiku adapter 内，公共框架不动）：`HaikuHost::hide()` 不再立即发 STOPPED，改为置 `fStoppedPending`；`HaikuHost::commit()` 先发 `CHANGED(be:confirmed=true, be:string=最终文本, be:selection×2, 无 clause)`，再 `flush_stopped()` 补发 STOPPED；add-on 的纯 cancel/deactivate 路径显式走 `end_transaction()` 关闭事务。`tools/check_core.py` 加 A3-order 断言（STOPPED 必须在 confirmed CHANGED 之后、selection 至少 4 处 AddInt32），防回归。
- 权威参照：Haiku `TextView.cpp::_HandleInputMethodChanged()` 源码 + BeCJK `InputAddOn.cpp::Refresh()` 确认分支（confirmed 时发 `be:string=Display()`、`be:confirmed=true`、双值 selection、不发 clause，且从不 raw B_KEY_DOWN）——本修复逐字段对齐。
- 验证：静态门禁 22/22；两包重打且三向源码同步；imhost 新增 `stopped_early`（须为 0）与 `commit_sel_values`（须为 2）哨兵。**待 owner 在终端跑 `build_imhost.sh`（期望 `protocol=OK, stopped_early=0, commit_sel_values=2`）与 `build-a3.sh` 重部署，重启后回桌面在 StyledEdit 敲 `nihao` 确认只剩「你好」**。
- 部署体验修复（2026-12-20）：owner 反馈 `build-a3.sh` 出现「报错 + 白屏」——根因是原地 `kill input_server` 触发 Terminal team-tracker attach 失败 + QEMU TCG framebuffer 未重绘。`build-a3.sh` 第 5 步改为**默认 `shutdown -r now` 干净重启**（带 `reboot` 回退），add-on 由 input_server 开机全新加载；`--no-reboot` 保留原地 kill 快路径。见 HAIKU-IME-PLAN.md §7.7。
- 挂起项（L2 候选）：公共框架 `apply_commit()` 的「commit 先 hide」时序是跨平台设计债务——本次仅在 Haiku adapter 以延迟 STOPPED 绕过，Win32 因 `WM_IME_CHAR` 通道不受影响、Linux 无真实 IME 协议故亦不触发。若第三平台接入且同样依赖「confirmed CHANGED 先于 STOPPED」，应上抬为 L2：令 `apply_commit()` 不主动 hide、STOPPED 决定权下放各平台 adapter，并补齐对应回归。见 `docs/plan/HAIKU-IME-PLAN.md` §7.6 与 §8 风险登记第 9 条。

### DEF-033 详情

- 类型：**优化需求，非缺陷**。owner 2026-12-20 裁决「记录到公共框架的 DEF，类型为优化需求，较低优先级，排期 M8」。M8 定义见 `docs/handover/HANDOVER.md`「收尾与发布」。
- 来源：Haiku 首次加载卡顿（DEF-032）排查中的衍生发现。DEF-032 已在 Haiku adapter 用 `MethodActivated` 锁外预热消除假死，但**公共框架每次加载仍要做约 25 万次堆分配**——三平台都承担此成本，只是 Win32 的 `ImeInquire` / LiberNT 的 TIP 激活把它藏到了用户有预期的时点，未表现为故障。
- 定量（2026-12-20 解析真实 dat 头，文件在 `m0/share/haiku-build/data/`）：

  | 数据 | 数值 | 来源 |
  |---|---|---|
  | `rospinyin.dat` | 1,088,122 B；44,683 字符；419 音节 | dat 头 |
  | `rospinyin-lexicon.dat` | 6,530,601 B；109,428 词条；102,105 个 key | dat 头 |
  | 字符串构造 | ≈ 15.2 万次（字符 reading + 词条 UTF-8→UTF-32） | `load_dat()`/`parse_lexicon()` |
  | map 节点 + vector | ≈ 10.2 万组（`by_word_` 每个 key 一组） | `build_index()` |
  | 前缀插入 | **仅 503 次**（419 音节的唯一前缀） | `prefixes_` — 不是热点 |
  | 合计堆分配 | **≈ 25 万次** | — |

- 关键洞察：`dat_format.hpp` 第 8 行把磁盘格式设计为 `mmap-friendly: no pointers, no relocation needed`，`LexCode` 结构注释更明确写着 `Records are sorted by key bytes, which lets the runtime binary-search the pool without a second index`。**磁盘上早就是索引，是 `load_dat()` 执意把它反序列化进 STL 才造出 25 万次分配。** 修复方向不是新增预生成索引，而是让 `CodeTable` 学会直接拿 dat 当索引用。
- 方案候选：A 预生成 companion `.idx`（构建期把 STL 容器 dump 成扁平 blob，运行时 mmap；代价：新增文件 + 格式版本 + 三端加载器）；**B 零拷贝 view（推荐）**：`CodeTable` 持 blob 的 `string_view`，`SylEntry`/`LexCode` 二分查找，启动分配归零，无新增文件，完美绕开 `status: freeze` 约束；C arena / flat container（降分配次数但不消除构建期成本）。
- 影响面：调用面已确认仅 `pinyin_session.cpp` / `sentence_decode.cpp` / `dat_source_win.cpp` 使用 `is_code`/`is_prefix`/`lookup`/`lookup_words` 四 API，内部换实现不动 `scheme`/`engine`。`dat_format.hpp` 保持 `status: freeze`，已发布码表与 sha256/lexicon_guard 全部有效。
- 已知代价（方案 B）：blob 生命周期须与 `CodeTable` 绑定（blob 所有权随 `TablePtr` 共享）；`lookup_words()` 的 UTF-8→UTF-32 解码从加载期挪到查询期（每次查询仅几条词，可忽略）；alt 读音那 503 个前缀的语义须保留。
- 未实施。owner 已否决本轮做原型 benchmark 与直接实现，M8 收尾时再评估。

#### 2026-12-21 实测重估（owner 要求"真实做一次 ReactOS benchmark 对比两平台"）

- **实测方法**：编译两个全静态 benchmark（`m0/share/reactos-bench/load_timing.cpp`，仅依赖 KERNEL32），
  O0/O2 各一版，链接同一份 `CodeTable`/`pinyin`/`utf8` 源码与同一份码表，唯一差别是 `-O` 标志。
  在 ReactOS 6080（QEMU TCG）与 Haiku（QEMU TCG）guest 内各跑一遍，取真实墙钟时间。
- **四组数据（TOTAL，秒）**：
  | 平台 | O2 优化 | O0 零优化 |
  |---|---|---|
  | ReactOS QEMU | **1.324** | 11.665 |
  | Haiku QEMU | **1.549** | 6.921 |
  | 宿主 Windows 原生 | 0.091 | 0.563 |
- **结论一（纠正平台差异归因）**：同为 QEMU TCG、同为 O2 时，ReactOS 1.32s vs Haiku 1.55s，
  仅差 17%。此前"Haiku 环境/TCG 慢 16 倍"的说法**不成立**——真正的放大来源是 **O0 零优化编译**：
  Haiku add-on 曾被编成 `-O0 -g`（`m0/share/haiku-build/build.sh:13`），ReactOS 用 Release/O2。
  两脚本已改 -O2。O0→O2 提速：ReactOS 8.8×、Haiku 4.5×。
- **结论二（ReactOS 秒切 vs Haiku 卡顿的真因）**：不是 ReactOS 算得快——它 O2 也要 1.32s。
  差别在**构造时机**：ReactOS 的 `scheme_instance()` 在 `ImeInquire`（加载时、用户有预期、
  不占按键全局锁）触发；Haiku 在首次按键的 `input_server` 全局锁内同步触发，故 1.5s 直接
  表现为全桌面键盘冻结。O2 把 Haiku 从 8s 降到 1.5s，但**仍卡近 3s**（owner 实测反馈），
  因为 1.5s 构造 + 锁内等待 + 调度叠加。DEF-033 零拷贝是缩短这 1.5s 的根本手段。
- **结论三（剩余优化靶点，ReactOS O2 相位占比）**：`load_lexicon_dat` 748ms(56%)、
  `load_dat` 294ms(22%)、SHA-256 校验 220ms(17%)、read 62ms(5%)。companion 索引直击前两项
  （约 78%），且能顺带砍掉 SHA-256 全量校验（改为索引自带哈希）——**本实测反而抬升了 DEF-033 的价值**。
- **优先级重估**：维持 L2 公共框架优化需求，但**从"低优先级/M8 收尾"上调为"中优先级"**——
  理由：① 实测证明 O2 后仍有 1.3–1.5s 无法靠编译选项消除；② 三平台共享 CodeTable，
  一次实施三端受益；③ Haiku 卡顿体验仍不达标（近 3s）。但**不列为阻断项**：
  加载时机（DEF-032 adapter 层）与 O2 已把"假死"降为"短暂停顿"，剩余是体验优化而非功能故障。
  建议排期：M7 末 / M8 初做 companion 索引原型 + benchmark 验证，目标 O2 下 TOTAL < 300ms。

### DEF-020 详情

- 来源：owner 2026-12-15 在 T1 基线上实机复验「nihao+空格→你好」后提出的两个可见性问题——「输入法图标没有，工具条也没出现」。
- 实测定性：TIP 已激活（`ours=1`、能上屏），缺的是 UI 呈现而非输入通路。`tasklist` 确认 Dec 镜像无 `ctfmon.exe`；手动 `start ctfmon.exe` 后进程在但不出现任何语言栏/图标；源码查证 `msutb`/`msctf` 的浮动语言栏接口是 `E_NOTIMPL`。自写 `traytest.exe` 用 `Shell_NotifyIconW` 实测 `nim_add ok=1 err=0`、点击回调可弹 MessageBox，证明 explorer 托盘通道可用。
- 实现要点：新增 `imfw::UiToolbarBridge` 三函数指针（`state`/`action`/`reload`）挂在 `UiSessionContext`，TIP 以 `TextService*` 作为 UI 句柄复用共享 Win32 UI 层；`Activate`/`Deactivate`/`OnSetFocus`/每条按键维护显示与同步；`adopt_focus_context()` 用 `ITfThreadMgr::GetFocus`→`GetTop` 兜底「首键前点托盘」；托盘用 `Shell_NotifyIconW`（左键切中/英、右键菜单、`TaskbarCreated` 重建）。
- 验证：见 `m0/vm/libernt/evidence/tsf-t2/toolbar-tray-20261215/README.md`（含截图 11 张、测试通道坑、待办）。
- 已知限制：①设置对话框在 LiberNT 上只画出标题与「取消」，其余子控件与「确定」空白；②托盘溢出区出现 3 个玫瑰图标（每进程只有一个托盘窗，疑 explorer 对同 `(hWnd,uID)` 删除/重加不回收旧项）；③explorer 激活过 TIP 后桌面常驻其工具条；④托盘右键菜单未取证；⑤`INST64.EXE` 尚未重建为新 TIP 哈希。
- 第 20 轮 A 方案（2026-12-15，`tip/tsf_tray.cpp` + `tip/tsf_toolbar.cpp`）：每进程用「TSF focus document（有则为主）+ Win32 前台线程交叉验证/控制台回退」自判前台，低频 `WM_TIMER`（350 ms）兜底；非前台只删自己的 `(hWnd,uID)` 并调现成 `UiToolbarHide`+`UiHide` 级联收起，`TaskbarCreated` 也只经同一判据重建。共享层零新增入口、`ime/` 零改动。clone 实机已证实 TIP 仍能打「你好」、工具条随记事本前台显隐；**通知区玫瑰图标总数 ≤1 未取得可复核截图序列，不记为通过**（见 `m0/vm/libernt/evidence/def020-a/clone/README.md`）。`check_m1` 201/201、ctest 33/33。H/M0 退让层按 S1 第 14 版留待真 Win11 验证门裁决。

### DEF-025 详情

- 来源：T2/T4 实机验证设置框时发现 `RosPinyinSettingsDlg` 只剩标题栏、「确定」「取消」背景空白；`dlgprobe2` 扫描显示 42 个子控件全部存在、`vis=1`、样式/坐标正确。
- 根因：清理轮插入消息追踪（`DLGTRACE.TXT`）看到 `dlg_erase` → 22 次 `child_erase` → `dlg_paint` → 42 次 `child_paint`，但从第 14 个子控件起每次 `child_paint` 后紧跟一次 `dlg_erase`。LiberNT 对自建窗口的父背景擦除不应用 `WS_CLIPCHILDREN`，后画覆盖前画；独立 `dlgtest`（普通窗口 + Static/Button/Edit）5 控件正常绘制，排除子控件类因素。
- 修复：`WM_ERASEBKGND` 用 `ExcludeClipRect` 排除所有 `GW_CHILD` 子窗口矩形后自行灰底填充，`WM_PAINT` 只做 `BeginPaint/EndPaint`。追踪宏/日志代码全部移除后重新构建（DLL `caec75fc…`，3,573,712 B）。
- 验证：clone 实机设置框完整显示并可「确定」提交关闭；`check_m1` 新增 DEF025-B1..B3；截图 `verify-final-20261215/v1-settings.png` / `v1-ok.png`。

### DEF-026 详情

- 来源：U6 字体按新 pin 装入 clone 后，点击工具条键盘图标弹软键盘，键面符号变成小点；对照缺字体回退 Droid Sans Fallback 时反而可读。
- 根因：fontTools 检查 legacy U6 字体头，`unitsPerEm=1000`、hhea `1480/-738`，但 `OS/2.usWinAscent/usWinDescent=3105/2550`（与 NotoSansMath 一致）；GDI 正 lfHeight 按 win 单元缩放 → 16 px 字形仅约 1/3。`fonttest` 实测 A–E 五组变体：新度量组 16 px `asc=13 desc=3`、墨迹宽 84 px；legacy 组 `asc=9 desc=7`、宽 21 px；Droid 对照 `asc=13 desc=3`、宽 78 px。
- 修复：`build_rose_symbol.py::remediate()` 对旧 pin 做确定性纵向度量修正（`recalcTimestamp=False`），`FONT_SHA256=3c504706…`；重生成文本头并同步产品常量/测试/文档；两架构安装器重建。
- 验证：`--check` OK；clone `/tsf` 写出 `3c504706…`，重启后标点、注音、数学页均可读（`v1-softkbd.png`、`v1-kbd-pinyin.png`、`v1-kbd-math.png`）；`check_m1` 216/216。

### DEF-027 详情

- 来源：用户指令「安装器集成软键盘字体」；对照发现 CLI `/tsf` 未安装 `ROSESYM.TTF`。
- 修复：`install.cpp` 新增 `install_tip_font()` / `remove_tip_font()`；`/tsf`、`/tsfdefault` 调用 `rose::install()`，`/tsfu` 先采样 ownership 再清理；已存在不覆盖。
- 验证：clone 干净基线 `/tsf` 输出 `bundled RoseSymbol soft-keyboard font installed (ROSESYM.TTF); reboot to render key faces`，`/tsfdefault` 幂等输出 `already present; left untouched`；`rhash` 一致；证据 `verify-final-20261215/v1-tsf.png` / `v1-tsfdefault.png` / `v1-fontsha.png`。

### DEF-001 详情

- 来源：owner 原话「新安装包问题：”我已阅读并同意许可协议“无法勾选」。
- 期望行为：鼠标单击可切换勾选；Tab 聚焦后空格可切换；勾选状态变化时安装按钮与状态文字同步；未勾选时按钮禁用；连续/双击不反向；协议窗口开关不影响勾选状态。
- 修复实现：`gui_logic.hpp` 新增 `AgreementControlSpec`（`auto_toggle=true`、`keyboard_focusable=true`）；`gui.cpp` 据此创建 `BS_AUTOCHECKBOX | WS_TABSTOP`，其余按钮补 `WS_TABSTOP`，消息循环加 `IsDialogMessageW` 才能在普通窗口里真正走 Tab 链；`WM_COMMAND` 原已每次重读 `BM_GETCHECK` 并同步按钮/文字，保持不变。
- 版本：重建 alpha0.1.2（尚未正式打 tag），不升版本号、不动协议文本/payload/IME 哈希。
- 部署：新 EXE 已覆盖 `m0/share/install-rospinyin-gui.exe`，SHA256SUMS 第 5 行同步为 `05982db25ed33d2e79bf71bbcfb75dacf31da1a04e22e1b8dadacf43d427a2b3`（大小 3,649,382 B），其余 5 个资产哈希未变；后经 DEF-002 重建覆盖为 `7d167373…`，17:27 再经 DEF-003 重建覆盖为 `6fc34586…`，DEF-001 修复在两次重建中保留（gui.cpp / gui_logic.hpp / 测试未再改动）。
- **实机确认（owner 2026-11-27）**：
  - 首批原话：「已成功：1.点击选中同意协议可安装；2.取消选中不可安装；3.重新选中可安装；2.安装结束无干预自动重启」——第 1–3 点覆盖鼠标勾选/取消/重选三态，按钮门禁按预期同步；第 4 点属于安装器「完成后自动重启」需求的实机证据，不是本缺陷项。
  - 补充原话：「tab聚焦和空格切换测试通过，连续点击/双击已通过，协议窗口开关已通过」——覆盖剩余三项。
  - **DEF-001 六条验收标准全部实机通过**；仍未验的是 DEF-002 的双语协议内容（英文段可读、无 xingma，owner 未报告），以及 DEF-003 的 mzimeja 清理尚未进 EXE。
  - 实机包按上下文为 6081 当前部署的 `7d167373…`（DEF-002 重建版，含 DEF-001 修复）；owner 未明确指定 guest 与包哈希。
- dev-loop：本缺陷曾误开一轮（S0 待确认），按 2026-11-27 分流纪律作废，不再推进。

### DEF-002 详情

- 来源：owner 原话「协议中文字显示不全，推测中文支持较差，请优化协议内容，notice部分准备中英双语版本。此外仍有残留的xingma文字」。
- 中文显示不全：**owner 截图已判读**。图中 `SOFTWARE.`、`================ NOTICE ================`、`MIT License ( LICENSE ).`、`ReactOS (GPLv2-or-later)`、`katahiromz/mzimeja v1.0.0.3 ... (PDS).` 等 ASCII 文本完整可读，滚动条位置正常、文本连续；对应中文行全部渲染为空白、孤立标点和下划线。结论是 **guest 字体缺字**（nightly 0.4.17-dev 缺 DroidSansFallback.ttf，见 alpha0.1.2 release 说明的已知问题），**不是 EDIT 控件截断**，因此本轮的双语规避有效，不需要改窗口布局。
- 同一截图仍可见 `(RosXingMa)` 和 `RosPinyin — Third-party notices /` 的 `—` 标题，说明 owner 截的是**旧包**，不是已部署的 `7d167373…` 新包；新包待重新下载复验。
- 修复实现：`NOTICE-pinyin.txt` 改为 `[中文]` + `[English]` 两段（中文在前），英文段纯 ASCII，缺字体时仍可读；删除第 6 行 RosXingMa 残留；`NOTICE-xingma.txt` 保留给形码独立产品。`payload_base64.hpp` 用 `pack_payload.py` 默认参数重生成，四个 payload 的 SHA-256 与 SHA256SUMS 一致。
- **额外发现**：仓库里旧的 `payload_base64.hpp` 内嵌的 CLI 压缩数据是过期的（287,911 B），`m0/share/install-rospinyin.exe` 当前版本压缩后为 193,189 B（sha `c070c197…`）。重生成同步到发布资产，这是 EXE 从 3,649,382 B 降到 3,556,710 B 的原因，不是数据丢失。
- 部署：新 EXE SHA256 `7d167373f6821e78b56466e7df6eb164adcab1b646c846174b350e45307521ee`，已覆盖 `m0/share/install-rospinyin-gui.exe` 并同步 SHA256SUMS 第 5 行。
- dev-loop：L1，未开轮次。

### DEF-003 详情

- 来源：owner 给出新包协议两张截图后提问「notice 里为什么要提及 mzimeja？」。
- 结论：mzimeja v1.0.0.3 是 M1 阶段的只读架构蓝本（IMM32 状态机、UI 框架、`.def` 导出、CMake 布局），上游 2026-01-12 改 GPLv3，写进 NOTICE 的原意是留一条「只用 PDS 版、不复制 GPLv3 源码」的工程尽调边界。但该蓝本按 `vendor/LICENSE-NOTICE.txt` 明示「NOT built / NOT linked / NOT shipped」，`docs/milestones/M1-REPORT.md:82` 确认 `ime/` 代码全部新写，`tools/check_m1.py` 还会扫 `mzimeja` 残留——对用户没有告知义务，内容属于工程尽调误入用户协议，与 DEF-002 的 xingma 残留同类。
- 修复实现：删除 `NOTICE-pinyin.txt` 中英文第 2 条（mzimeja 段落），后续条款顺延编号（中文 3→2、4→3、5→4、6→5；英文同），第 3 条内「见第 3 条」改为「见第 2 条」。`NOTICE-xingma.txt` 全文核查无 mzimeja 段落，未改。
- 生成物：`pack_payload.py` 默认参数重生成 `payload_base64.hpp`；内嵌 NOTICE 4,542 B 与源文件逐字节一致，四个 payload 哈希（IME `87c8f3cc…` / DAT `db0c7bc…` / CLI `c070c197…` / LEX `a89ec5e5…`）与 SHA256SUMS 一致。
- **初始交付边界（owner 16:37 指令）**：「把修改生成链上的 notice 修正，不重建 EXE，下次生成和重建时一并测试」。该边界在 17:27 被 owner「执行并提交，完成后推动下一阶段」追加授权取代，见下条。
- **后续推进（2026-11-27 17:27）**：重建 `cmake --build build-cross --target install-rospinyin-gui`，新 EXE SHA256 `6fc345865d24de5998d6c251ef23c49dc85d2861db2e29bed0166330e23b2adf`、3,555,686 B；已覆盖 `m0/share/install-rospinyin-gui.exe`，SHA256SUMS 第 5 行同步；`sha256sum -c` 6/6，HTTP `Content-Length: 3555686` 与磁盘、下载流哈希三方一致。二进制内 `mzimeja` / `RosXingMa` / `xingma` / `形码` 均不存在，`[中文]` / `[English]` / `MIT License` 标记存在；`ctest` 两种配置各 24/24。
- 2026-11-27 17:42 owner 裁决：DEF-002/003 的新包实机复验并入下一阶段（仅影响安装器），不单独设验证门、不阻塞 M5 计划检查。
- **2026-11-30 20:09 C2 静态复验**：当前部署 GUI `b94be6ab…` 内嵌 NOTICE 4,542 B / SHA-256 `e54488e0…` 与 `NOTICE-pinyin.txt` 逐字节一致；内嵌 LICENSE 1,079 B / SHA-256 `504b5b71…` 与仓库根 `LICENSE` 逐字节一致；双语标题与 `[English]` 段存在，`mzimeja` / `RosXingMa` / `xingma` / `形码` 四类残留均为 0。结论：C2 静态判据通过（中文缺字按已知字体问题豁免），实机截图仍待 owner 回传。
- **LICENSE 告知缺口同批修复**：CI `release-pipa` 的 assemble 现在 `cp LICENSE out/` 并把它写入 `SHA256SUMS.txt`；`docs/releases/pipa/pipa-v0.1.2.md` 资产表补 `LICENSE` 行；本地 `m0/share/LICENSE` 已就位，`sha256sum -c` 7/7。已发布 `pipa-v0.1.2` 补传 LICENSE、重传含 LICENSE 行的 SHA256SUMS（资产 8→9）、PATCH release notes 补 LICENSE 资产行，全量下载后 `sha256sum -c` 8/8 成功。
- dev-loop：L1，未开轮次。

### DEF-004 详情

- 来源：M5 S5 人工审查第 1 项 P2（2026-11-30）；owner 19:56「启动D」授权按 L1 修复。
- 旧行为：`write_blob()` 直接 `CreateFileW(target, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, ...)`；写到一半失败会截断目标。`load_user_lexicon()` 的 `read_blob()` 对半截 blob 走 `deserialize()` 失败 → 返回空串，用户已学词全部丢失且无提示。
- 修复：`user_data_temp_path()` 生成同目录 `.tmp` 兄弟路径；`write_blob()` 写临时文件 → `FlushFileBuffers` → `CloseHandle` → `MoveFileExW(temp, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`；任一步失败删临时文件并返回 false，旧目标保持不变。
- 验证：宿主侧 `rospinyin-user-data` 新增 3 项断言（临时路径以 `.tmp` 结尾、不别名目标、与目标同目录同卷）；Win32 侧由 `build-cross` 完整编译链接覆盖（新 IME SHA256 `08e6976b4b3bdfa82242814ace88c8b932ccf312bd6942c829835b24f3558751`）。
- 边界：本轮只改源码与宿主测试，**没有**重打包安装器/更新 `m0/share`/发布 tag；当前 `pipa-v0.1.2` 仍含旧 IME `2d009770…`。是否升版本重发由 owner 决定。
- dev-loop：L1，未开轮次。

### DEF-005 详情

- 来源：M5 S5 人工审查第 2 项 P2（2026-11-30）；owner 19:56「启动D」授权按 L1 修复。
- 旧行为：`UserLexicon::observe()` 在 `count == kPromoteThreshold` 时设置 `promoted_` 并调用一次 `save_hook`；之后 `count` 从 4 涨到 N 不再落盘，重启后排序权重回退到阈值。
- 修复：每次已晋升词的 `count` 增长都调用 `save_hook_(serialize())`；`observe()` 的返回值仍只在晋升那一刻为 true，AC2 语义不变。
- 验证：红绿实测——临时回退旧 `user_lexicon.cpp` 后 `ctest -R '^user-data$'` 报 2 项 P2-2 失败（`later observations refresh the persisted blob` / `final count survives a reload`）；恢复修复后通过，blob 含 `5\tjinxiedai` 且重载 `count == 5`。
- dev-loop：L1，未开轮次。

### DEF-006 详情

- 来源：M5 S5 人工审查第 3 项 P2（2026-11-30）；owner 19:56「启动D」授权按 L1 修复。
- 旧行为：`decode_sentence()` 的用户词分为 `kUserBase + count * 1000`，`count` 无上限；实测 100 次与 100000 次选择的 decode score 分别为 930 万与 3.09 亿（30 倍差），单个用户词可长期压过更长的 M4 路径。
- 修复：新增 `kUserCountCap = 100`，计权时 `std::min(word.count, kUserCountCap)`；用户层仍按 S0 分层覆盖高于 M4 层，但不再无限增长。
- 验证：红绿实测——临时回退旧 `sentence_decode.cpp` 后 `ctest -R '^sentence-decode$'` 报 P2-3 失败；恢复修复后 100 次与 100000 次选择得到相同 score，且仍解出「金蟹贷」。
- dev-loop：L1，未开轮次。

### DEF-007 详情

- 来源：owner 2026-12-04 09:23 原话「新问题：第二排页签点不到」。
- 期望行为：任意页签行（含第二排及后续新增页签行）点击后立刻切页，当前页高亮跟随。
- 根因：`hit_tab()` 只按整条页签带的 y 范围做一次粗判，随后逐页仅比较 x；第二排页签的 y 落在带内但 x 又可能命中第一排同列矩形，导致点击落到错误页或无效。
- 修复：`hit_tab()` 改为遍历全部 `tab_rect()`，同时比较 x/y 完整矩形；页签行数由 `kSoftKeyPageCount` 与 `kTabsPerRow` 推导，R23 的 25 页 5×5 网格共用同一绘制/命中来源。
- 验证：`check_m1` 新增逐矩形命中字符串断言；两配置 ctest 32/32；R23 实机步骤要求逐行点击第二排 5 个页签。
- 实机状态：**已验收收口**（owner 2026-12-08 原话：`R23确认在其他电脑上验收通过，这部分功能现在收口`）。历史记录保留：owner 2026-12-04 曾说`这周我来不及测了，先按这个状态同步远端，标记为未测试`；12-06 双机验收报告和 owner 12-08 确认已取代该状态，报告与截图保存在验收电脑，本机未同步。
- dev-loop：L1，未开轮次；R23 的 25 页键面重做属同一功能影响模块，原登记在 S2 报告，该轮已于 2026-12-08 整轮归档收口。

### DEF-008 详情

- 来源：6080 开发机预验（`m0/vm/evidence/m6-6080-precheck/REPORT.md` §3）；实机希腊页按 `q/a/b/c` 分别上屏 `π/α/β/γ`。
- 期望行为：软键盘可见时物理字母键输出**该键位当前页显示的符号**：希腊页 `q→α`、`a→κ`、`b→χ`、`c→υ`。
- 根因：`physical_from_vk()` 里的 `kPhysical[]` 按 QWERTY 排布（`Q,W,E,...,M`），却用 `vk - 'A'`（A..Z 字母序）作下标，`vk Q→i=16→J` 槽位（希腊页 J=π），与实机四个采样完全一致。
- 修复：把映射移进 OS-header-free 的 `soft_keyboard_data.hpp`，改为 26 个 `case` 的显式 switch `soft_key_physical_from_ascii_upper()`；Win32 TU 只负责 VK→ASCII 的转接。同时 `symbol_for_vk()` 改用 `soft_key_entry_text()`，与鼠标点击共用同一取值路径，上层的 `alt_text`（假名/中文数字/拉丁）不再被大小写近似覆盖。
- 验证：`tests/soft_keyboard_data_test.cpp` 新增 26 字母逐项回归、25 键面 emit 案例、空格/功能键约束；`check_m1.py` 新增两排+「其他」下拉门禁，130/130 通过；`soft-key-data` ctest 通过。实机复验另见 `REPORT-U1.md`。

### DEF-009 详情

- 来源：owner 2026-12-06 布局调整要求「新增『其他』下拉按钮，其余页签归入」；6080 预验时发现下拉菜单绘制不全。
- 期望行为：「其他」下拉列出全部 12 个次级页签，每项文字可见且可点击切页。
- 根因：ReactOS 0.4.16 的 `TrackPopupMenu` 在菜单命令 ID 越过某个隐含阈值后不再绘制该项文字，但菜单窗口仍为其保留空白行。三次实测锁定阈值与 ID 数值强相关：
  - U3 base=200：ID 200..211，只绘制 200..207 共 8 项（音标…箭头），韩文/拉丁/卢恩/希伯来空白（`u3-09-other-menu.png`）。
  - U4 base=100：ID 100..111，只绘制 100..109 共 10 项（音标…拉丁），末 2 项空白（`u4-35-other-menu.png`）。
  - U5 base=1：ID 1..12，**12 项全部绘制**（`u5-09-other-menu.png`）。
- 排除项：不是字体缺字 —— 同菜单里"韩文""拉丁"在 base=100 时已能显示，说明中文字形齐备；空白是 ID 越界导致绘制跳过，不是字形缺失。
- 修复：`show_other_menu()` 的 `kOtherCommandBase` 从 100 改为 1。这是私有 popup，命令值只经 `TrackPopupMenu` 返回值分发，不与主窗口命令 ID 冲突。
- 验证：`check_m1.py` 130/130；6080 实机三次 A/B/C 截图对比；点击末项后「其他」按钮进入高亮态（`u5-10-select-hebrew.png`）。
- dev-loop：L1，未开轮次；与 owner 布局调整同一功能影响模块。

### DEF-010 详情

- 来源：owner 2026-12-06 要求「修掉那个 VK 映射 bug 并补单测」。静态审查 `physical_key_slot()` 发现扫描序列首项用 `L'`'`（ASCII 0x60），而 `physical_from_vk()` 只认 `VK_OEM_3`（0xC0）。
- 期望行为：反引号键在软键盘可见时应被扫描到 → 灰底高亮命中对应槽位，R14 物理键直出应发当前页该键符号（PC 页为 `` ` ``）。
- 根因：Win32 反引号键的虚拟键码是 `VK_OEM_3 = 0xC0`，不是 ASCII 反引号码点 0x60。旧 `kScan` 把字符字面量 `L'`'`（0x60）与真正需要 VK 常量的 OEM 键混写；`physical_from_vk(0x60)` 返回 `None`，`continue` 跳过，该键既不高亮也不直出。数字键/字母键恰好「ASCII 码 == VK 码」才没暴露这个问题。
- 修复方式：与 DEF-008/DEF-009 同属软键盘功能影响模块的 L1 局部修复：
  - 新建 OS-header-free 的 `framework/platform/win32/ui/soft_keyboard_vk_win32.hpp`（沿 `key_char_win32.hpp` 的 A0-3 模式）：把全量 `soft_key_physical_from_vk()`（数字/字母/OEM/功能键）与唯一权威的 `kSoftKeyPhysicalScanVks[]`（57 项，首项 `SVK::Oem3`=0xC0）放一起，二者在同一头文件内可交叉校验。
  - `soft_keyboard.cpp` 删本地 `physical_from_vk()` 与 `kScan[]`，改转调新表；新增 22 条 `static_assert` 把 OS-free 数值钉死到真实 `<windows.h>` 的 VK 宏，防数值漂移。
  - `check_m1.py` 新增 DEF-010 门禁（137/137）。
- 红绿验证（host，不依赖 guest）：
  - 红：把扫描首项临时改回 `0x60` → `soft-key-data` 报 3 项失败（`every scanned VK has a physical mapping` / `resolves to a live slot` / `backquote VK is in the physical scan sequence`）。
  - 绿：恢复 `SVK::Oem3`（0xC0）→ `soft-key-data` 通过；`check_m1.py` 137/137；CI 同款 `g++ -fsyntax-only` 对 `soft_keyboard.cpp`（含 22 条 static_assert）通过。
- 未做的验证：guest 实机灰底高亮 / R14 反引号直出尚未在 6080/6082 复验（VM 已关闭）；按 L1 纪律留 host 红绿证据即可，实机复验并入下次 VM 会话。
- dev-loop：L1，未开轮次；改动均在软键盘功能影响模块 + 既有单测/门禁内。

### DEF-012 详情

- 来源：2026-12-12 DEF-007/DEF-010 软键盘实机回归时的副产品观察。owner 2026-12-12 裁决：立项、标低优先、排下一里程碑实现。
- 现象：软键盘可见时按住物理键，键面既不显示按下态也不高亮，视觉上与「没按」完全相同。回归 `abc` + 反引号 + `xy` 时，出字判据通过，但 DEF-010 原文写的「灰底高亮」子项无法观测——这既不是通过也不是失败，是无从观测。
- 排除项（已做）：不是「实现缺失」。代码里 `pressed_slot_`、`kPollTimerId`（60 ms）、`GRAY_BRUSH` 填充、`InvalidateRect` 重绘链齐备；也不是「按得太快没赶上轮询」——实验里按住键保持 0.5–0.6 s，跨 8 个以上轮询周期。
- 根因假设（**待实机插桩确认**）：
  1. **主线**：`physical_key_slot()` 用 `GetAsyncKeyState(vk) & 0x8000` 读按下态。Win32 文档明确该异步状态随调用线程的**消息队列**推进，只有投递到该线程的键消息才更新它。软键盘窗口线程通常不持键盘焦点（焦点在记事本等编辑控件），因此它看到的永远是 0，`pressed_slot_` 恒为 `-1`，绘制自然回落到白底。
  2. 次线：ReactOS 0.4.16 的 `GetAsyncKeyState` 实现可能不反映 QMP 注入或异步键事件。
  3. 两者可观测表现一致，需在 guest 里加临时日志（或提供「强制 pressed_slot_=某槽」的调试分支）区分。
- 影响面：纯视觉反馈，不影响上屏。DEF-008/DEF-010 的「物理键直出当前页符号」实机已通过，用户仍能正常输入，故定低优先。
- 修复候选：改为事件驱动——IME 侧已有完整按键路径，可把按键状态转发给软键盘窗口（跨 `ime/` 与 framework 时按判据升 L2）；或软键盘线程接管键盘焦点时用 `GetKeyState` 读取。轻量折中：仅在软键盘窗口 `WM_ACTIVATE` 期内轮询。
- 判据改写（待批准后随修复同步）：DEF-010 的验收以「物理键直出当前页符号」为准，删去「灰底高亮」子项；本缺陷修好后恢复该子项。

### DEF-013 详情

- 来源：2026-12-12 M4 6082 stable 词组对照时的对照样本。测 `jisuanji` 期望验证「人工权重词首选」，结果首选确实是「计算机」，但第 2 项也是「计算机」——同一屏出现两条一模一样。
- 判据矛盾点：M4 的权重词（`weights.txt` 里 `计算机 1`）本来应当只有一条。出现两条说明装配链上多了一条来源不同的同名候选。
- 根因链（代码已核）：
  1. `pinyin_session.cpp` 的 M5 段：`syllables_.size() >= 3` 且整句 `word_backed` 且音节数吻合 → push `score = 3,000,000` 的整句候选；
  2. 同一函数紧接着的 M4 段：`lookup_words(key)` 返回词典词 → 每条 push `score = 2,000,000 - rank`；
  3. 两段都没有检查「是否已存在相同 `text` 的候选」。
- 为什么不普遍：整句段有 `>= 3` 音节门槛，且要求整句解码结果恰好等于某个词典词的文本。`zhongwen`、`cizu` 都是 2 音节，根本进不了整句段，所以干净；`zhongwenshurufa` 的整句结果是「中文输入法」，词典里没有同字词条（或未被命中），也只有一条。`jisuanji` 恰好三条全中。
- 影响：纯重复占位。按 `1` 与按 `2` 结果相同，不产生错误文本；但会占用候选位、让用户以为有第二个选项，翻页计数也被白白占掉一格。
- 修复方向：push 前用「文本 → 最高分条目」的小表去重（保留整句条的 `syllable_count`，否则整词提交会退化成单音节）；另加宿主断言，钉住「`jisuanji` 候选列表无重复文本」。
- 边界：本轮只登记，不改码。改动落在候选装配热路径，须走宿主红绿 + 重新打包验证。
- 待查边界（2026-12-13 补）：P4/P12 取证时在 `zhong` 的**第 2 页**看到同一页两个「冢」
  （1 衷 **2 冢** 3 踵 4 盅 5 锺 6 种 7 腫 **8 冢** 9 肿，帧 `m0/vm/evidence/p4p12/steps/315-case39-page2.png`）。
  这次两者都在**词带内部**，与「整句段 vs 词带段」不是同一条路径，说明排序池本身允许同文本多条
  （可能是同音不同调的重复词条，或 dat 里确有两条）。修 DEF-013 时须一并查清，
  否则只去重两段之间，页内重复仍会留下。

### DEF-014 详情

- 来源：2026-12-13 P11 词带评估（500 条按外部词频抽样的常用词），首跑即出现「未出现 55 条」，逐条看失败样本时发现它们**全部含轻声音节**。
- 现象复现（离线，无需实机）：
  - `--probe women` → 候选 98 条，前四条「我/握/沃/卧」，**没有「我们」**；而 `wo3men5` 在词库里的 rank 是 4（`weights.txt` 显式权重）。
  - `--probe yige` → 首选「一哥」(score 1,998,775)，「一个」不在前 9。
  - `--probe jisuanji` / `zhongwen` 正常（键为 `ji4suan4ji1`、`zho1ngwe2n`，无 5），说明不是词带整体坏了。
- 根因链：`is_tone_digit(c)` 定义为 `c >= '1' && c <= '4'`；CC-CEDICT 的轻声标 `5`。`syllable_of("wo3men5")` 剥掉 `3`、保留 `5`，得 `women5`；用户键入的裸音节是 `women`，`lookup_words()` 自然命中不到。字符 dat 的构建口径不含 `5`，所以单字输入一直正常——这也是该缺陷能潜伏到 M4 验收之后的原因（M4 的验收样本 `nihao`/`cizu`/`jisuanji` 恰好都不是轻声词）。
- 规模：109,112 个可查词条里 4,151 条含轻声（3.8%）；但在 500 条**最常用**样本里有 56 条（11.2%）——轻声词在常用词中占比更高，用户感知会远大于 3.8%。
- 影响：这些词只能逐字输入，词带对它们等于不存在。以 500 样本口径衡量，把命中率从 65.3% 拉到 58.2%，并把「未出现」从 0 拉到 55。
- 修复方向：`is_tone_digit` 扩到 `'1'..'5'`（一行）；补 `tests/pinyin_test.cpp` 的 5 声归一化断言。**不需要重建 dat**——键里保留 `5`，归一化发生在加载期。改后须重跑 P11 与 M4 判据：4,151 个词条会首次进入候选池，`cizu`/`jisuanji` 之类顺序可能再动。
- 待查边界：56 条含轻声样本中有 1 条确实命中，推测该词另有不带 `5` 的重复键（与 DEF-013 同源的「同文本多条」），修复前应先确认，否则修完仍会重复。

### D 批次统一回归（2026-11-30）



- 两配置 ctest：`build` 27/27、`build-host-off` 27/27。
- 静态门禁：`check_m1.py --root .` 120/120、`check_docs.py .` 7/7、`check_core.py --root .` 8/8、`check_icons.py --root .` 20/20。
- CI 同款 Win32 语法桩 `g++ -fsyntax-only` 通过（含 `pinyin/host/dat_source_win.cpp`；`user_data_win.cpp` 不在该命令内，由 `build-cross` 覆盖）。
- `cmake --build build-cross -j4` 成功；stdcall fixup 警告为既有现象。
- 改动文件 8 个（+103/-11）；工作区产品文件仅这 8 个，`.devloop/` 历史工作数据保持未提交。

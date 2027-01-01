# 变更日志

本项目版本号遵循 [语义化版本](https://semver.org/lang/zh-CN/)。1.0 之前次版本号可能包含不兼容变更。
`alpha` 前缀的含义：**可在 ReactOS 0.4.16+ 上实机安装并输入单字**，但功能、数据与接口尚未定型。

---

## 未发布

### U 模式（部件拆字）落地：`u` + 部件拼音组字，候选带调读音（2027-01-01，第 21 轮 S0–S4）

- **背景**：U1 / M6-F2（`PLAN.md` §14 原「待评估、未排期」）是「不知读音」兜底通道；M6 设置框对应项原为禁用占位。2026-12-25 完成调研（`docs/reviews/U-MODE-RESEARCH.md`）后 owner 拍板启动第 21 轮，首版**只做部件拼音**（不做笔画 / 混输）。
- **行为**：全拼 `u` 引导，按书写顺序键入部件读音（`uriyue`→`明(míng)`、`ucheqian`→`软(ruǎn)`、`ushuishuishui`→`淼(miǎo)`、`umumu`→`相/林`）；出现完整部件读音才进 U 态，否则整串按原大小写回放普通拼音（`usb`/`Uber` 零回归）；退格到仅剩 `u` 再退格退出、Enter 原样上屏、Esc 清空；U 提交不写 M5 用户词库（普通提交照学）。候选窗在字后带调标注（`1. 明(míng)`）。
- **数据与许可**：独立文件 `rospinyin-umode.dat`（自有 `RPU1` 魔数头，`DAT-FORMAT-V2` 冻结头零改动），602,651 B / 13,238 序列 / 22,865 记录；构建期 `tools/umode/build_umode_dat.py` 从 `kfcd/chaizi`（CC BY 3.0）+ `yi-bai/ids`（MIT）+ 主表读音 + 自研助记音表 `tools/umode/radical_readings.txt` 生成；`NOTICE.txt` 第 9 条署名，上游原始文件不入库。
- **改法**：`PinyinSession` 内子状态机（`u_pending_`/`u_mode_active_`，懒加载只在合成串为空且首键 `u/U` 触发一次）；新头 `pinyin/include/rospinyin/umode_index.hpp` + `pinyin/src/umode_index.cpp`（键表二分前缀查询、内建 SHA-256 + size 双校验、坏文件静默降级）；`Candidate` 新增向后兼容 `annotation`；`CodeTable` 新增只读 `find_codepoint()` 复用主表读音/tier；`Settings::u_mode_enabled`（默认开，旧设置 blob 无键也升级即开）；设置框该占位解禁为真复选框。
- **红绿**：弱符号桩缺 `#if !defined(ROSPINYIN_REQUIRE_SYSTEM_TABLE)` → Release 下 Win32 强实现不链入（6081 首测 `uriyue` 落回「日月」）；修复后补 `UMODE-B5` 静态断言 + 探针查 `.ime` 含 `rospinyin-umode.dat` 字符串。门禁：`ctest` **36/36**（新增 `umode` AC1–AC6）、`check_m1` **231/231**（+UMODE-B1..B5）、`check_docs` **7/7**、`check_core` **23/23**；`win32-mingw` 构建 `rospinyin.ime` 1,267,164 B / `36124469…`。
- **实机验收**：6081 nightly + 6082 stable 成对通过（`uriyue`→明、`umumu`→相/林、`nihao`→你好，退格/Enter/Esc/`usb` 全过）；证据 `m0/vm/evidence/umode-6081/`、`umode-6082/`，过程报告 `.devloop/rounds/U1-U模式部件拆字/S8-实机验收.md`。
- **伴随登记**：6082 暴露的 `Ctrl+Shift+G` 与系统 `Ctrl+Shift` 布局切换热键冲突 → **DEF-034**（L2 跨模块，未修待排期；同族 `Ctrl+Shift+S`/`Ctrl+Shift+Space` 同险）。
- **待做**：① ✅ 已销项（第 22 轮 P1 小轮次完成第 5 payload 与重打，`check_gui_payload.py` 双段转绿，见下节）；② 助记音表抽样校对（仍开放）；③ 观察项处置：O1/O3/O4/O5/O6/O8 已随第 22 轮 P1 收口，O7 已在 U1 S4 按 `.gitignore` 惯例忽略，O2 并入 DEF-033 companion 索引轮。

### P1 安装器第 5 payload：U 模式数据随包分发 + U1 观察项收口（2027-01-01，第 22 轮 S0–S4）

- **背景**：U1 落地后 `rospinyin-umode.dat` 只存在于构建产物，安装器（GUI/CLI）与 CI 发布 zip 都不携带，实机只能手工拷贝；同时 U1 留下观察项 O1/O3/O4/O5/O6/O8 待收口。S0 裁决：Q1=A 全链（打包+安装器+CI 发布链一起改）、Q2=A 硬校验（`/step1` size+SHA-256 钉死）、Q3=CI 权威产物重打、Q4=6081/6082 成对实机。
- **改法**：`pack_payload.py` 新增 `--umode`（资源 ID **115**，避开既有 101–114），`payload_base64.hpp` 重打为 5 段；GUI 安装器完成判定从 3 文件改 **4 文件**（缺 `rospinyin-umode.dat` 的旧装被引导覆盖升级），解包链在 LEX 后追解 UMODE 段，临时目录清理加第 5 名；CLI `/step1` 对 umode 做钉死校验（602,651 B / `4e7fbf7e…`，失败即硬失败）、`/status` 增 `umode sha` 行、`/u` `/tsf` `/tsfu` 同步覆盖第 4 名；CI 新 `tools/umode/extract_umode_dat.py`（pin 从 guard 头读取，单一真源）给 `ros-cli` 与 `libernt` 两个 zip 补文件；`check_gui_payload.py` 扩为 IME+UMODE 双段校验。
- **观察项收口**：O1 删 `u_pending_raw_` 死字段；O3 guard 迁 `pinyin/include/rospinyin/umode_guard.hpp`（含 SPDX 头），引擎 include 改 `<rospinyin/umode_guard.hpp>`、移除仓库根 `BUILD_INTERFACE`；O4 分段上限 `kUmodeMaxComponents=4`/`kUmodeMaxKeyBytes=24` 写进 guard 由引擎引用；O5 设置框枚举删错位名 `ID_DEF_U_MODE`；O6 pending 态 `'` 改为整串普通拼音回放（`umode_test` 断言）；O8 `umode_index.hpp` 加 `status: candidate` 行并入 `INTERFACE-STATUS.md`。O2 仍并入 DEF-033 轮。
- **门禁**：`ctest` **36/36**、`check_m1` **236/236**（+UMODE-B6 五段链路锚点、+UMODE-B7 O 项收口锚点）、`check_core` **23/23**、`check_docs` **7/7**；`win32-mingw` 构建 windres 编 5 段 RCDATA 实测 28.5 s；`check_gui_payload.py` 双段 **PASS**（IME `9c20c802…` 1,273,850 B、UMODE `4e7fbf7e…`）。产物：CLI `159e3cf4…` 1,119,574 B、GUI `5a885e8e…` 4,161,285 B；UMODE 压缩段 187,763 B。CI 往返 run `53073183037`、`53074014069` 全绿（Q3=A：先 push 代码取 CI 权威 IME/CLI 重打，再 push 转绿）。
- **实机验收**：6081 nightly + 6082 stable 成对通过——GUI 覆盖安装 → `/status`+`rhash` 双证 `rospinyin-umode.dat` 落盘 602,651 B / `4e7fbf7e…` → `uriyue`→明、`nihao`→你好 → `/u` 后 `dir` 报 File not found。6081 首次覆盖命中既有已知坑（`/step2` `ImmInstallIMEW` 错误码 3，M4 §9.1），按 §9.1 流程后一次通过，非 P1 引入；6082 一次通过。
- **伴随登记**：**O9**（安装器覆盖安装遇已加载 IME，待裁决）与 **O10**（旧装升级路径叠加 O9）、**O11**（UMODE header 正则双份）均记 `docs/plan/DEFERRED-BACKLOG.md` §5.2；过程报告 `.devloop/rounds/P1-U模式安装器打包/`，证据 `m0/vm/evidence/p1-6081/`、`p1-6082/`。
- **待做**：① ✅ 已销项（第 23 轮 P2 R3 实现安装前自动关闭已加载布局，S8 实机闭环，见下节）；② O11 正则合并留待下次安装器收口；③ 助记音表抽样校对（自 U1 延续）。

### P2 安装器三改：CLI 装软键盘字体 + 卸载不动文津 + 安装前关闭已加载布局（2027-01-01，第 23 轮 S0–S8）

- **背景**：第 22 轮 P1 S8 收尾在 6082 暴露两件事：`/u` 把 RoseSymbol 软键盘字体连同文津三面一起删了，而 CLI `/step1` 重装不装字体 → 软键盘键面大面积空白；同轮 S8 又复证 O9（IME 已加载时覆盖安装 `/step2` 错误码 3）。owner 裁决：Q1=A CLI `/step1` 随批装 RoseSymbol；Q2=**卸载永不删文津**（一律保留）；追加 R3=安装前自动关闭已加载的本输入法布局（把 M4 §9.1 手工流程自动化）。
- **改法**：R1——`install.cpp` `step1_copy_payload()` 末尾随 payload 批次装字体（`FontState::System` 外来字体不动；自有态幂等重装；失败 **kVerifyFailed 硬失败**与 payload 校验同级）；R2——`/u` 删除文津的谓词与删除体退役（`should_remove_wenjin_plane` 删除），逐面打印 `left untouched (uninstall never removes WenJin fonts)`，所有权簿记保留供 `/fontinstall` 与 `/status`；R3——新 header-only `ime_prep.hpp`（`GetKeyboardLayoutList`+`ImmGetIMEFileNameW` 探测本输入法已加载布局 → `LoadKeyboardLayoutW("00000409", KLF_ACTIVATE|KLF_REORDER)` 换走 win32k base layout（唯一卸载守卫，0.4.16-release 源码核对）→ `UnloadKeyboardLayout`）挂 `/step2` 开头，失败打印 §9.1 指引并中止；`/status` 增 `ime layout : loaded (%08X)/not loaded` 行。GUI 委托内嵌 CLI，三改单点覆盖双通道；`payload_base64.hpp` 仅 CLI 段按 CI 权威重打。
- **门禁**：`ctest` **36/36**、`check_m1` **239/239**（+P2 三条锚点、P10(b) 改写为「谓词不得回来」）、`check_core` **23/23**、`check_docs` **7/7**；`check_gui_payload.py` 双段 **PASS**。CI 往返 run `53102805154`（失败：Linux 语法 stub 缺布局 API 声明）→ `9987a76` 补 stub → `53103866083` → `53104961794` 全绿（Q3=A：用 CI 权威产物重打 CLI 段再 push）。产物：CLI `c54943a9…` **1,124,054 B**（+4,480）、GUI `9c066f11…` 4,162,309 B；payload 段级哈希复核 **IME/DAT/LEX/UMODE 四段逐字节不变**。
- **实机验收**：6082 stable 单机 **7/7 PASS**（`S8-实机验收.md`）——R1 字体行逐字锚点 + 重启后软键盘符号全渲染；R3 幂等（未加载无 `[prep]`）；**R3 正面 O9 闭环**：激活态打字中直接覆盖安装 → `[prep] existing RosPinyin layout unloaded (was E0210804)` → `ImmInstallIMEW` 成功；R2 文津 3/3 保留（文件+注册双证）+ RoseSymbol 自有份照删；`ime layout` 行两态实证；GUI 回归成功（loaded 态下 prep 兜住）。
- **伴随登记**：**O9/O10 销项**（BACKLOG §5.2 回写「已实现并收口」，§9.1 手工流程降级为失败兜底）；O-S8-1（`FontState::System`=外来字体语义，设计使然）随 S3 澄清归档；新候选「GUI 文津提示按态显示」（O-S8-2）记 BACKLOG §5.2。证据 `m0/vm/evidence/p1-6082/steps/`（本轮沿用 P1 证据目录），过程报告 `.devloop/rounds/P2-CLI字体安装与卸载清理/`。
- **待做**：① O11 UMODE header 正则合并（自 P1 延续，留待下次安装器收口）；② ~~「GUI 文津提示按态显示」候选排期~~ ✅ 已销项——第 24 轮 P3 立轮落地（见上方 P3 条目）；③ 助记音表抽样校对（自 U1 延续）。

### P3 安装器 GUI：文津提示按态显示（2027-01-01，第 24 轮 S0–S3）

- **背景**：P2 S8 观察项 O-S8-2——GUI「安装完成」弹窗与主窗 banner 的文津指引为固定 15 行下载文案，文津已 3/3 在盘时仍提示「请从 HTTP 下载」，信息噪音且不反映实况。owner 裁决（S0 推荐组全 A）：弹窗 + banner 双表面按态；齐备态一行确认；缺失态列缺片清单；探测挪共享头单点实现（Q4=A，双 CI 往返）；6082 三轮回归（Q5=A）。
- **改法**：探测两函数（`wenjin_font_path`/`wenjin_present_mask`，纯 Win32）从 install.cpp 拆至新独立头 `wenjin_probe.hpp`（自带 windows.h；OS-free 的 `wenjin_font.hpp` 保持不拖 windows.h——C1 `cea49b7` 曾把探测连 windows.h 直接挪进 font.hpp，Linux host tests include 链无 stub 路径而 build 失败，C1-fix `a150f2e` 以拆头方式修复，CMake 零改动）；`font_hint_message(present_mask)`/`font_hint_banner(present_mask)` 按态化：齐备态弹窗一行确认、banner 两行确认（保持 STATIC 双行布局防跳动）；缺失态保留下载指引并在首行插「尚缺：<wenjin_missing_list 清单>」；GUI 弹窗 + banner 两表面接入；`test_font_hint` 改三态断言（缺失/部分/齐备，部分态断言精确列缺与反向断言）；`check_m1` 新增 P3 区 3 条锚点。
- **S3 审计修复**：段级哈希审计抓出 C2 重打把本地构建 IME（`32df1509`）嵌入 payload、顶掉 CI 权威 `9c20c802`（`pack_payload.py --cli` 仅覆盖 CLI 段，其余四段走 `m0/share/` 根默认路径；DAT/LEX/UMODE 因数据文件本地==CI 侥幸 SAME）——S3-fix `c741ce3` 用 CI IME 重打，复验**仅 CLI 段变化**（`d3d230f7`）；新增工作区版段级审计脚本防复发。教训登记：重打必须显式传齐五段或先核根目录哈希；段级审计基准硬编码跨轮复用必须先改区间。
- **门禁**：`ctest` **36/36**、`check_m1` **242/242**（+P3 三条锚点）、`check_core` **23/23**、`check_docs` **7/7**；`check_gui_payload` IME 段本地 PASS + UMODE pin PASS。CI：run `53127899974`（失败）→ `53128782606` → `53129863930` → `53131587303` 全绿。产物：CLI `883f66b6…` **1,124,099 B**、GUI `c84f08e8…` 4,167,852 B（内嵌 P3 header：P3 CLI + CI IME）。
- **实机验收**：6082 stable 三轮回归 **3/3 PASS**（`S8-实机验收.md`）——R-1 齐备态：banner 两行确认 + 弹窗一行确认（旧 15 行指引不再出现）；R-2 缺失态（备份三件 ttf 后删除，`/status` MISSING + reg 3/3 真实故障态）：banner 回缺失三行、弹窗出完整指引且首行精确列「尚缺：P0, P2, P3」；R-3 闭环：`/fontinstall c:\wenjin-bak` 装回 3/3（自有份），banner 回齐备确认。guest 内 rhash 逐字节核对 CLI `883f66b6` / GUI `c84f08e8`。
- **待做**：O11 UMODE header 正则合并留待下次安装器收口；助记音表抽样校对（自 U1 延续）。

### P10 实机验收通过：6081 nightly 10/10（2026-12-13）

- 判据全过：装前 `MISSING / 0‥3` → 装后 `present 3/3` + `reg: 3/3` → **重启后不变** →
  `%SystemRoot%\Fonts` 三件合计 57,009,988 B → GDI 列表出现三个族名（`Font:` 读全名时
  `Script` 自动切 `CHINESE_GB2312`）→ **逐平面出字形**（P0 下 `你好世界`/`㐀㐁` 成立、
  Plane2/3 方框；P2 下 `𠀀𠀁` 成立、Plane3 方框）→ `/u` 三行 `removed` 且
  `RoseSymbol`/`Droid font` 均 `left untouched` → 卸载重启后族名从列表消失 →
  缺 P3 时 `[error] WenJin P3 not found`、退出码**恰为 4**、`Fonts` 目录零落盘。
- 取证：`m0/vm/evidence/p18-6081/REPORT.md`（72 帧，关键帧入库）+ 驱动 `m0/vm/p18_step.py`。
- 风险销项：S1 登记的「25 字符族名作 `Fonts` 值名能否成立」未发生，重启后仍可枚举。
- **运维提示**：`/u` 是整机卸载，会连 RosPinyin 本体（IME/dat/lexicon）一起卸；
  验收盘做完字体判据后若还需要 IME，须按 `/step1→重启→/step2→重启→/step3→/step4` 重装。

### P10 字体包集成：`/fontinstall` 认识文津三件套了（2026-12-13）

- **背景**：文津 P0/P2/P3 三件套（57,009,988 B，覆盖 dat 44,683/44,683 = 100%）早已做好并校验，
  但安装器只认单个 `DROID.TTF`——用户装完还得手工复制三个文件、自己确保「三件齐、缺一有方框」。
- **改法**（两条通道各自独立）：
  - 新增 `tools/install-rospinyin/wenjin_font.hpp`：三平面表（文件名 / GDI 族名 / 精确尺寸 /
    **全 64 位 SHA-256**）+ `WenJinFontOwned` 逐平面所有权位图 + 全部用户可见文案，OS-free、纯函数，宿主可测；
  - `/fontinstall <目录>`：**全有或全无**——三件都过「可读 + 尺寸 + SHA-256」才开始写；缺一件或哈希不符
    退出码 4，**一个文件都不落盘**，并指名缺哪个平面；
  - 同一条命令按入参类型分流：目录 = 文津三件套，文件 = 原 `DROID.TTF` 通道（实现一字未改）；
  - `/status` 新增 `wenjin font` 与 `wenjin font reg` 两行：**文件在不在**与 **HKLM 值在不在**分开报，
    因为「文件在但值缺」是 ReactOS 上字体只对本次会话生效的真实故障态，合并会把它藏起来；
  - `/u` 按平面位图清理，且位图**在删 HKCU 键之前采样**（DEF-011 同型陷阱）；用户自装的平面保留并打印
    `left untouched`，不静默存活；
  - GUI 只做只读提示（补一行 `/fontinstall <解包目录>`），不加按钮——57 MB 的来源问题归 M8 发行工程。
- **红绿**：P0 哈希改一位 → `installer-logic` 报 `WenJin P0 SHA-256 is the full 64-hex value` 1 项失败、
  `check_m1` P10 第一条 FAIL（176/177）；把采样行挪到删键之后 → 顺序断言求值 False。
  恢复后 `all checks passed`、**177/177**。
- 门禁：`ctest` **33/33**、`check_m1` **177/177**（+3）、`check_core` 10/10、`check_docs` 7/7；
  CLI 765,671 B / GUI 3,730,370 B（IME 1,183,205 B 与 dat `a89ec5e5…` 均未变）。
- payload 重打并反向校验：`zlib.compress(raw,9)` 后在镜像里 `find()` —— IME `0xA2310`、DAT `0xFFBA8`、
  CLI `0x133FD0`（== 新构建）、LEX **8/8 段**全命中。首轮「LEX 连续 find 报 MISS」是校验方法错
  （LEX 是 8 段 RCDATA，windres O(n²) 绕行），不是数据错。
- **待**：6081 nightly 实机（装前 `MISSING` → 装后 `3/3` → 重启渲染扩展区字 → `/u` 走干净 → 不误删 DROID），
  步骤卡 `m0/vm/evidence/M4-GUEST-VERIFY-STEPS.md` §10。

### K0 收尾：6082 stable 对照通过，M4 部署链三档闭环（2026-12-13）

- **背景**：`m0/vm/evidence/m4-6082/REPORT.md`（12-12）只做了词组对照（`cizu`/`zhongwen`/`jisuanji`），
  K0 判据原文里的 `guest nihao→你好` 与 `/status` 防护未覆盖；该盘随后又被第 16/17 轮改动过。
  本轮用 13:39 重打的发布包重走一遍正链。
- **结果**：`/status` 四条全绿（ime `1,183,205` B / dat `1,088,122` B /
  lexicon `6,530,601` B + `sha a89ec5e5…(OK)` / `HKL E0210804` + layout key present）；
  `nihao` → 候选 `1.你好` → 正文「你好」（`column 3`）；
  `jisuanji` → 候选 `1.计算机 2.机` → 正文「计算机」（`Line 2, column 4`，顺带复核 DEF-013 去重）；
  stale `rospinyin.ime.old` 已清零。
- **核心发现**：覆盖安装报「输入法注册失败…错误码 3」，定位到
  `tools/install-rospinyin/install.cpp:358` 的 `ImmInstallIMEW()` 需 `LoadLibrary` 目标 `.ime`，
  而该文件正被运行中的输入法映射。**文件层面已写入成功，仅注册失败，单纯重启无效**。
  有效流程：`Preload` 全改 `00000409` → 重启（托盘仅 `EN`，IME 不加载）→ GUI 装成 →
  安装器写回 `E0210804`，设为第 1 项 + 重启 → 工具条出现。
- **另两条坑**：`Preload` 原有两条重复 `E0210804`（建议安装器去重）；
  手动跑 CLI `/step1` 会因旁缺 payload 把 IME 写成 `917,979` B（已 `copy /y` 恢复）。
- **文档**：`m0/vm/evidence/M4-GUEST-VERIFY-STEPS.md` 新增 §9「已知坑」四条；
  排期表 K0 行 `⏳ 仅 6082 对照待补` → `✅ 三档实机闭环`。
- **证据**：`m0/vm/evidence/k0-6082/REPORT.md` + `steps/`（160 帧）。
- **边界**：判据 3（缺失/损坏拒绝加载）仍未在 stable 做破坏性负向，由宿主四类硬失败用例覆盖；
  `/status` 报 `Droid font : MISSING` 但正文渲染正常（系统回退其它 CJK 字体），字体交付属 P10。

### 发布包 payload 重打：安装器内嵌新 IME（2026-12-13）

- **动机**：GUI 安装器的四份 RCDATA 仍内嵌 12-12 的旧 IME（1,176,967 B）。不重打就等于
  用新装的方式把 DEF-014 / P2 两个修复装回旧件。
- **流程**（`pack_payload.py` 默认从 `m0/share/` 取件）：重建 CLI（源码无变更，ninja 报 no work）
  → 覆盖 `m0/share/rospinyin.ime`（1,183,205 B / `fc4f1d07…`）与 `install-rospinyin.exe`
  → `python tools/install-rospinyin/pack_payload.py` → 重建 `install-rospinyin-gui`。
- **结果**：GUI **3,722,178 B**（旧 3,720,642，+1,536）。payload：IME 1,183,205 → 383,124
  （crc32 `5C298536`）、DAT 1,088,122 → 214,053、CLI 751,816 → 214,597、LEX 6,530,601 → 1,869,010
  （`a89ec5e5…` 未变）。
- **校验**：直接在 exe 镜像里按字节定位压缩流——IME/DAT/CLI 连续命中（偏移 `0xA1B10` / `0xFF3A8` /
  `0x1337D0`），LEX 八个 RCDATA 段全部命中；宿主 `installer-logic` 解压四份 blob 与常量逐个对齐，
  `ctest` 33/33、`check_m1` 174/174（LEX 未压缩大小断言仍 6,530,601）、`check_core` 10/10、
  `check_docs` 7/7、`check_icons` 33/33。
- **产物**：`m0/share/INSTALL-ROSPINYIN-GUI.EXE` 与 `INSTALL-ROSPINYIN-GUI-P16P17.EXE`（同一份）。
  实机那个 `system32\rospinyin.ime` 与本 payload 内的 IME 是同一 SHA-256，**验过的就是发出去的**。
- `tools/install-rospinyin/payload_base64.hpp` 是生成文本，照惯例入库；只改这份头文件与文档。

### DEF-014 轻声词条可达 + DEF-013 候选去重（2026-12-13）

- **DEF-014**：`syllable_of()` 只剥调号 `1-4`，CC-CEDICT 的轻声音节 `5`（`wo3men5`）留在键里，
  4,151 条含轻声词条（占常用词样本 11.2%）永远无法被 `women` / `yige` / `shenme` 命中。
  新增 `is_tone_marker('1'..'5')` 只供 `syllable_of` 使用，`is_tone_digit`/`tone_of`/`is_canonical`
  语义不动（「5 不是调号」的既有契约保持）。
- **DEF-013**：M5 整句段（3,000,000）与 M4 词带段对同一文本各出一条（`jisuanji` 双「计算机」）。
  `recompute()` 装配末尾按 `text` 去重、保留首条（=最高分），`candidate_syllable_counts_` 同步过滤。
- **评估**（500 常用词，同命令同样本）：首选 58.20% → **65.20%**，首页 88.60% → **99.60%**，
  未出现 55 → **0**，含轻声组首选 1.8% → **69.6%**；无轻声组 65.3% → 64.6%（-3 条，入池竞争，
  总数 +35 净增，不调分数凑数）。`--probe jisuanji` 只剩一条 3,000,000。
- **实机（6082 stable）**：候选 1 分别为 我们/一个/什么，`jisuanji` 第 2 位是「机」，三词均提交成功；
  证据 `m0/vm/evidence/p17/`。部署只换 `system32\rospinyin.ime`（1,183,205 B，旧件留 `.old`），
  发布包 payload 已于同日重打（见上节），安装器内嵌件与实机件同 SHA-256。
- 门禁：`ctest` 33/33、`check_m1` 174/174、`check_core` 10/10、`check_docs` 7/7、`win32-mingw` 通过；
  dat 仍 6,530,601 B / `a89ec5e5…`。

### P2 中文态全角：数字/空格/符号真的上屏全角（2026-12-13）

- **症状**：工具栏（或 Ctrl+Shift+Space）切到全角后，**中文态**的数字、空格、`/` `{` `@` 一类
  无中文标点形的符号仍以半角进应用；英文态正常。取证 `m0/vm/evidence/p2width/cn_digits.png`
  （Run 框 `123`）、`cn_letters.png`（Notepad `123` + 拼音候选）。
- **根因**：`host_key.cpp` 唯一的全角分支条件是 `!host.is_open()`，中文态落到「选择键」分支后
  `return session.composing && !pager.empty()`，空组合恒 false → 键交系统布局半角。`session.fullwidth`
  在中文态没有任何分支读取。
- **修复**：新增 `chinese_idle_fullwidth_unit()`（排除 `is_input_char` 字母与 `punctuation()` 已映射
  的中文标点），`wants_key()` 在选字/翻页分支**之前**认领、`handle_key()` 用同一判据
  `apply_character_width(..., true)` 上屏。组合中 `1`-`9`/空格仍选字、`-` `=` `,` `.` 仍翻页；
  `.` 仍出 `。`，不会变 `．`。`english_fullwidth_char` 更名 `printable_ascii_unit`（行为不变）。
- **配额**：`tools/seams.py` 的 `scheme-policy` 16 → 18（同一 resolver 里多问 scheme 两件事，已登记）。
- **验证**：`ctest` 33/33、`check_m1` 174/174、`win32-mingw` 重建 `rospinyin.ime`；
  6082 实机通过 ✅（中文态 `123`+空格+`/`+`.` 出六个等宽全角码点，切半角后同一三键出可读 ASCII
  `123`，见 `m0/vm/evidence/p17/27_halfwidth_ab.png`）。
- **码点级复核（2026-12-13，字体装好后重测）**：记事本另存 → `ftpput` 回传，57 B 原始文件
  `m0/vm/evidence/p17/19.txt`：中文态半角 `123` = U+0031..33；切全角后同一三键 + 空格 + `/` + `.`
  = U+FF11..13 + **U+3000** + U+FF0F + U+FF0E；切回半角又回到 U+0031..33 + U+0020。
  另测得**标点开关优先**：中文标点下 `,.?!;789` = **U+FF0C U+3002** U+FF1F U+FF01 U+FF1B
  U+FF17..19（`. `→ 表意句号 U+3002，而非全角句点 U+FF0E）。方法与本轮踩到的坑见
  `m0/vm/evidence/p17/BYTES.md`；这是项目里第一次拿到逐字节全角证据（此前只到候选窗 + 列号）。

### M4 6082 stable 词组对照通过 + DEF-013 立项（2026-12-12）

- 环境：从 `reactos-stable.qcow2` 克隆的 `m4-6082.qcow2`（不破坏 12-07 的 M6 验收现场），ReactOS **0.4.16 stable**，QMP `:6613`。
- **安装态**：IME 1,176,967 B / DAT 1,088,122 B / 词典 6,530,601 B（`a89ec5e5…`）/ HKL `E0210804`，`/status` 五行齐备。
- **词组判据**：`cizu` → 1 磁阻 2 词族 3 **词组**（词带候选存在即证明词库加载成功，若未加载只会剩单字）；选 3 后正文「词组」、`column 3`，整词上屏成立。与 6081 的「候选含词组」口径一致。
- **权重词对照**：`zhongwen` → 1 中文；`jisuanji` → 1 计算机。三档 guest（6080 开发 / 6081 nightly / 6082 stable）至此齐备，**M4 实机验收欠账清零**。
- **新缺陷 DEF-013**：`jisuanji` 候选第 1、2 项都是「计算机」。M5 整句段 push `score=3,000,000` 的同名候选，M4 词带段又 push 词典词，两段均未按文本去重；因整句段有 `>=3` 音节门槛，`zhongwen`/`cizu` 不受影响。已登记（L1，低优先），待与 DEF-012 同批处理。
- 证据：`m0/vm/evidence/m4-6082/`（`REPORT.md` + `steps/`）。

### M3 100 字段落 + M5 整句/用户词典实机验收通过（2026-12-12）

- 环境：`fonttest-def011.qcow2`（已装 `c3c056b6…` 包），ReactOS 0.4.16-x86，布局 `e0210804` 经 `SWITCH.EXE` 激活到记事本线程。
- **M5 整句 PASS**：`zhongwenshurufa` 首候选「中文输入法」（整句带 `score=3,000,000` 进窗），空格提交后状态栏 `column 6`（5 字精确）。长串 `womenyiqiqugongyuansanbu`（9 音节）同样产出词支撑的整句候选。
- **M5 用户词典 PASS**：基线 `rospinyin-user.dat` 不存在；`jinxiedai` 拆「金」+「懈怠」连学三轮（`lookup()` 只返回 `count>=3`，故前三轮该词不可见），第 4 次输入「金懈怠」直接置顶（原首位「进懈怠」退位）；文件落盘后 `system_reset` 重启仍置顶。
- **M3 100 字段落 PASS（稳定性）**：58 次「拼音→空格」连续提交，`Line 1, column 105` 即连续 104 字，无崩溃、无卡死、无残留候选窗与未闭合组合串。判据取自 `CROSSCUTTING-SCHEDULE.md` P3。
- **新发现（词库排序）**：`feichang` 候选为「1 肥肠 2 肺腑 3 非常」，同类还有 造上<早上、隐约<音乐、叔父<舒服、公元<公园。根因已定位到数据层——`tools/mklex/data/weights.txt` 只给 6 个词显式权重，`build_lexicon_dat.py:119` 对其余 CC-CEDICT 词条按**首次出现行序**赋权（`rank = 1000 + order`）。影响 M4 词带与 M5 路径打分；因会动到已验收的 M4 排序，未在验收轮内顺手改，待单独立项。
- 证据：`m0/vm/evidence/m3m5/`（45 个文件 + `REPORT.md`）；`check_docs` 7/7。

### 姓名生僻字数据层落地 + 安装器重打包（2026-12-12）

- **数据层**：`rospinyin.dat` 首次带姓名生僻字数据——`fill_chars.csv` 补入 **328** 个 Unihan 无 `kMandarin` 的读音（来源 alipay Z 37 / vurls 5 / 汉典直查 226 / 类推简化源字链 60），`name_freq_override.csv` 给 **1,014** 个字赋中间权重 `rank=500000`。产物 **1,088,122 B**、44,683 字 / 419 音节、`ranked=18,291 / unknown=26,392`、`tier0=16,500 / tier1=28,183`，指纹 `29cb53b8…`；GB18030-2022 扩展 I 覆盖 386/622（62.1%，此前 52.4%）。
- **构建期**：`mkdat` 新增 `--extra-reading` / `--name-freq`（排序、去重、`name_rank ∈ (9900,1000000)` 校验，Unihan 有音不覆盖）；两份 CSV 收进 `tools/mkdat/data/` 并在 `build_dat.sh` 钉死 sha256（按 LF 归一化，避开 `core.autocrlf` 造成的假变更）。不带新参数时 mkdat 仍逐字节产出旧表 `db0c7bcf…`，回归可验。
- **安装器重打包**：`m0/share` 的 IME/CLI/DAT 与当前构建产物对齐（IME `2a63a244…` 1,176,967 B、CLI `2817fded…` 751,816 B），`pack_payload.py` 重新生成 `payload_base64.hpp`——内嵌 DAT `29cb53b8…`、IME `2a63a244…`、CLI `2817fded…`、LEX `a89ec5e5…` 未变；GUI 重建为 **3,720,642 B** / `c3c056b6…`。对成品 EXE 做字节级复核：四段压缩流均在文件内，解压后与 `m0/share` 逐字节相同。
- **同步与分发**：`m0/share/SHA256SUMS.TXT` 按当前产物重算；`tools.iso` 重建为 13,711,360 B。`make_tools_iso.py` 改为**默认只打 CD 清单里的 12 个文件**（`--all` 保留旧的全目录行为）——staging 目录已积累 M6U1–U6/FONTTEST 等快照，全量打包会把 13 MB 引导盘膨胀成 45 MB。
- **验证**：`ctest` 32/32、`check_m1` 140/140、`check_docs` 7/7、`check_core` 10/10、`check_icons` 33/33。
- **注意**：328 个补字全部 tier1（随包 Droid 画不出），`[快]` 下仍不可见，须 `[全]` + 外挂字体；其中约 30 条读音来自类推简化源字（结构对齐），其余为汉典自标"疑同"，多音字仍需人工定夺。

### DEF-011 修复：字体卸载残留（2026-12-12）

- **根因修正**：上条补验记录的"GDI 占用"只是次因。复核源码后确认主因是**所有权判定晚于删键**——Owned 标记存在 `HKCU\SOFTWARE\RosPinyin\Install`（形码为 `HKCU\SOFTWARE\RosXingMa`），而 GUI 先跑 CLI `/u`，CLI 把这个键连值删掉后才轮到 `rose::uninstall()` 读标记 → 判成 `System` → 清理被静默跳过且返回成功。同一函数里 Droid 字体一直是"先捕获再删键"的正确写法，RoseSymbol 落在了删键之后。
- **修复（S1 v2，owner 裁决含 CLI）**：清理下沉到 CLI，在删键**之前**捕获 `rose::owned()` 快照并显式传入；新增 `tools/shared/rose_symbol_cleanup.hpp`（只依赖字体元数据，不背 221 KB 字形数据），`rose_symbol_install.hpp` 瘦身为安装侧；两个 GUI 移除重复清理。删除动作补返回值检查，文件被 GDI 占用时用 `MOVEFILE_DELAY_UNTIL_REBOOT` 登记重启删除并明确提示，不再静默。
- **payload 外科式重打**：只用新 CLI 替换内嵌快照，IME/DAT/LEX 从原 header 原样解出复用（round-trip 校验压缩字节前后逐字节相同）；顺带把内嵌 NOTICE 文本更新到含 §6 RoseSymbol OFL 声明的当前版本。内嵌 CLI == 新构建（751,816 B，`2817fded…`）。
- **验证**：宿主先红（12 处编译错误）后绿；`ctest` 32/32、`check_m1` 140/140（新增 DEF-011 断言）、`check_docs` 7/7、`check_core` 10/10、`check_icons` 33/33；根工程与形码工程（86 目标 / 10 测试）交叉构建全通过。

### 软键盘键面实机回归：DEF-007 第二排页签 + DEF-010 反引号（2026-12-12）

- 同一克隆盘重装当前包（`c3c056b6…`），IME `1,176,967 B` / DAT `1,008,122 B` / HKL `E0210804`。
- **DEF-007 通过**：第二排「数学 / 音标 / 纸牌 / 麻将 / 其他」五个入口全部响应，标题栏跟随；「其他」下拉 8 项全渲染，末项「希伯来」可点并切页。
- **DEF-010 通过（直出判据）**：PC 页先敲 `abc`，按一次物理反引号，再敲 `xy`，实测行内容为「abc + 反引号 + xy」（反引号落在中间）——旧实现该键 `physical_from_vk(0x60)` 返回 None，根本不出字。
- **遗留观察（缺陷候选）**：软键盘不绘制物理按键按下态——按住反引号与按住字母 `q` 都没有高亮，逐像素差仅记事本字形与光标。DEF-010 文本里的「灰底高亮」子项因此无法在实机观测，记为候选，待 owner 定级。
- 环境坑：ReactOS 语言下拉菜单在 QMP 注入下会点错行、且旧输入法工具条不消失；本轮用 `m0/vm/switchlayout.c`（按窗口类 `FindWindow` + `WM_INPUTLANGCHANGEREQUEST`）绕行，不入库。证据 `m0/vm/evidence/font-def011/REPORT-SOFTKEY.md`。

### DEF-011 实机复验：干净 guest 卸载闭环（2026-12-12）

- 从 `reactos.qcow2` **全新克隆** `fonttest-def011.qcow2`（不污染主盘），先清掉基础镜像遗留的孤儿 HKLM `RoseSymbol (TrueType)`，确认起点为"文件无 / 值无 / Owned 无"。
- 被测包 `c3c056b6…`（3,720,642 B），由 HEAD `2b9572e` 重建；内嵌 CLI `2817fded…`（751,816 B）与同源码新建产物逐字节相同，GUI 二进制确认含该压缩载荷。
- **安装回归**：guest 内哈希一致 → GUI 覆盖安装 → 重启后字体 221,504 B、SHA-256 `bbb6c119…21618`、HKLM 值、HKCU Owned 0x1 四项齐备。
- **卸载闭环**：GUI 卸载后 `ROSESYM.TTF`、HKLM `RoseSymbol (TrueType)`、Owned（连同整个 `HKCU\SOFTWARE\RosPinyin\Install`）全部清除，`rospinyin.ime` 同步移除；再次重启三项仍全部缺席。
- 证据：`m0/vm/evidence/font-def011/`（63 图 + `REPORT.md`）。边界：`DeferredToReboot` 分支本轮未走到（ReactOS 上 `DeleteFileW` 对已加载字体直接成功），仅有宿主断言覆盖；形码线仍只做构建验证。

### 干净 guest 字体交付链实机补验（2026-12-12）

- owner 授权 QMP 注入，在 6080 克隆盘（`fonttest.qcow2`，`WINDIR=C:\ReactOS`）以新构建 GUI（`724afbc8…`，含字体自动安装）走完安装→重启→卸载全链；85 张截图与报告归档于 `m0/vm/evidence/font-install/REPORT.md`。
- **安装链路全通过**：干净起点（文件不存在 + 清理手工残留的孤儿注册表值）→ GUI 覆盖安装 → 字体写到 `C:\ReactOS\Fonts\ROSESYM.TTF`，221,504 B、SHA-256 `bbb6c119…21618` 与源头文件逐字节一致；HKLM `RoseSymbol (TrueType)` 值与 HKCU Owned 标记均写入。字体交付链的"自动安装"环节至此闭环。
- **卸载链路发现 DEF-011**：重启后 GUI 卸载只删了 HKCU Owned，字体文件与 HKLM 值残留且重启后依旧，违反 `ROSE-SYMBOL-FONT.md` §5 判据。疑似 GDI 占用 + `uninstall()` 丢弃删除返回值；**本轮只记录不修码**，待开缺陷轮次由 owner 裁决。仅影响卸载清理，不影响输入功能。
- 文档：DEFECTS.md 登记 DEF-011；HANDOVER §3 状态同步。

### M6 软键盘符号字体交付链修复（2026-12-06）

- **问题**：U6 把 `RoseSymbol`（覆盖 25 页键面 1168 个码点）设为键面首选字体，
  但该字体此前只在测试 VM 里手工 `curl` + `copy` + `reg add` 安装过：
  `.gitignore` 排除 `*.ttf`、生成脚本未入仓、两个 release 资产清单不含字体、
  `NOTICE.txt §6` 写"不打包任何字体"。真实用户装完后 exotic 键面（卢恩/音标/
  纸牌/麻将/音乐等）回落 Droid Sans Fallback 显示空白。点击上屏走 `WM_CHAR`，
  与字体无关，故只影响显示、不影响输入功能。
- **落地（方案 A）**：`tools/fonts/build_rose_symbol.py` 把 216 KB 字体字节
  以文本数组生成入仓头 `framework/include/imfw/generated/rose_symbol_font_data.hpp`
  （pin 13 个上游 Noto 字体 SHA-256 + 产物 size/SHA-256，CI 无需联网）；
  `--emit-ttf` 从该头还原独立 release 资产。新增 `OFL.txt`（SIL OFL 1.1 全文）
  与 `NOTICE.txt §6.2`（字体为独立 OFL 授权单元、上游版权行、不并入 MIT）。
- **自动安装**：`tools/shared/rose_symbol_install.hpp` 由两个 GUI 共用，安装时
  写 `%SystemRoot%\Fonts\ROSESYM.TTF` + `HKLM\...\Fonts` 注册表值 + HKCU
  ownership；重启后生效（不用 `AddFontResource`，避开 ReactOS 未验证 API）；
  卸载按 `should_remove()` 只删 `Owned`，`System` 字体原样保留。字体失败不阻断
  IME 安装，只给可见警告。放在 GUI 而非 CLI 是因为拼音线 `payload_base64.hpp`
  是 28.9 MB 入库快照且内嵌旧 CLI——改 CLI 而不重生成快照不会生效。
- **分发与门禁**：两条 release job 产出 `RoseSymbol.ttf` + `OFL.txt` 并纳入
  `SHA256SUMS.txt`；`check_m1.py` 新增 `M6 字体交付链` 与缺失提示两项断言（139/139）；
  `installer_logic_test.cpp` 补常量与卸载三态单测（ctest 32/32）。
- **用户可见声明（2026-12-11）**：根 `README.md` 把字体依赖拆成两类——随包分发的
  `RoseSymbol`（OFL 1.1、GUI 自动注册、缺失时标题提示、卸载只清自有）与用户自行获取的
  文津明朝 / Droid；形码段补同一共享字体说明。两处都指向 `NOTICE.txt §6.2` 与交付设计文档。
  提交 `5c2b625`（`check_docs` 7/7、`check_m1` 139/139）。
- **边界**：干净 guest 实机复验未做（现有截图全部来自预装字体的 VM）；
  `pipa-v0.2.1` / `rubus-v0.2.1` 已发布且不含字体，owner 裁决存量版本暂不处理。
  详见 `docs/font/ROSE-SYMBOL-FONT.md`。

### M5 整句与自学习（2026-11-30，S2 宿主实现）

- 整句解码：音节全切分 lattice + 自写轻量 Viterbi（词频+字频打分），`zhongwenshurufa`→「中文输入法」；≥3 音节且词支撑时整句候选置顶，兼容既有 2 音节首选。
- 用户自学习词库：同一音节串连续 3 次逐字选择后固化为整词，第 4 次输入整词首选；损坏/截断文件静默弃用；支持导出（源文件不变）。
- Ctrl+Shift+S 最小开关：新装默认开，与 `[快]/[全]` 字形开关独立；开关与词库存于应用数据目录的独立文件，重启保留，不写注册表。
- 门禁：两配置 ctest 27/27、check_m1 120/120、check_docs 7/7、交叉编译通过；benchmark 最坏 0.098ms（阈值 50ms）。实机截图待 owner 6081/6082 复验（并入下一阶段）。
- dat v2 与 M4 lexicon.dat 未改；seams engine 调用点 5→6 登记新增合法调用点。

### 自包含 GUI 安装器（S1 v4 定稿 / S2 实现中）

- 新增路线 C：把 `rospinyin.ime` + `rospinyin.dat` 用 deflate 压缩后作为 GUI exe 的 RCDATA；运行时 inflate 到 `%TEMP%` 唯一子目录，CRC32/长度/尾随字节全校验，安装结束即清理。
- GUI 采用**严格平台白名单**：当前只放行 `ProductName == "ReactOS"`（大小写不敏感）；Windows、`libernt` 等未登记兼容分支拒绝安装，卸载不受限。Windows 真机安装只走 CLI `/step1../step4`。
- 平台白名单、step1..4 编排、payload 校验三块纯逻辑已落地宿主 TDD；GUI 只驱动既有 CLI 安装实现，不另写注册表逻辑；正式 `.ime` 的资源与 hash 不变。
- 杀毒误报说明与 hash 核验步骤进入 README 与 alpha0.0.4 发布说明；不承诺零误报、不引导关闭杀软。
- `[全]` 模式字体提示落地：GUI 主窗口常驻一行说明，安装成功弹窗追加 HTTP 下载地址、三个 TTF 分片与 `SHA256SUMS.txt` 校验指引（纯逻辑在 `install_steps.hpp`，宿主测试钉住文案）。字体仍只走 HTTP、不进 payload、不进 release。
- alpha0.0.4 发布说明如实披露两点：`[全]` 模式当前不支持按字体渲染扩展区字形，装了字体仍有很多豆腐块；stable(0.4.16)+nightly(0.4.17-dev) 双平台已实机验证，nightly 上游移除了 Droid 字体需用户自行补装，否则所有中文界面显示 `?`。README 同步该口径。

### M3 标点表收敛：真中文标点 + 引号交替 + 间隔号（2026-11-23）

- **标点表收敛到「只留真中文标点」**：owner 逐键核对后，`imfw::fullwidth_punctuation()`
  从 24 键机械全角映射收敛为 20 键，分三类：
  - **新增 4 个中文码点**：`shift+-`(`_`)→`——`（U+2014×2 破折号）、`$`→`￥`（U+FFE5）、
    `\`→`、`（U+3001 顿号）、`` ` ``→`·`（U+00B7 间隔号，GB 2312 A1A4）。
  - **引号改交替**：`"`→`“”`（U+201C/U+201D）、`'`→`‘’`（U+2018/U+2019）；
    parity 放 `ImeSessionState`（`dquote_open`/`squote_open`，per-HIMC、不持久化、各自独立
    支持嵌套），`handle_key` 的 Punctuation 分支按 `intent.ch` 选开/合码点并翻转。
  - **移除 6 个纯全角形态**：`{ } / - + =` 不再映射 → 中文态空组合不认领、系统给半角 ASCII；
    全角形态留给后续独立的全角/半角功能。`～`（U+FF5E）经确认是中文标点标准码点，保留。
- **判据防回归**：引号分支以 `intent.ch` 判别，而非 `text.size()==2`——`……`/`——` 同为双码点
  但必须整体提交、不得被 parity 截断；`punctuation_test` 逐条钉新增/移除/保留表值，
  `host_key_test` 覆盖两种引号 ≥3 次交替、嵌套、英文态不推进、组合中不推进、双码点不截断。
- **门禁**：ctest ON/OFF 各 20/20、check_m1 111/111、check_docs 7/7、seams 全在 cap、
  check_mkdat OK；dat 指纹 `db0c7bcf` 不变。`route_key` 三参数纯函数签名与 Scheme 接口不动。
- **guest 实机验收（2026-11-23）**：owner 在 guest 装文津宋体后手打 `"`×3 / `'`×3，
  **引号交替实机 PASS**——三对 `‘’` + 三对 `“”` parity 正确、U+2018/U+2019/U+201C/U+201D
  四码点渲染正常（截图 `m0/vm/evidence/now-font-tofu.png` + `now-font-quotes-zoom.png`）。
  此前 Droid 下画成斜纹系字形缺失、非上屏码点错，平台层盲区以实机反证闭合。
- **四键实机 PASS（2026-11-23 21:36）**：owner 在同一 Notepad 补打 `—— ￥ 、 ·`，agent 抓图
  `m0/vm/evidence/now-fourkeys-20261123.png` + 放大 `now-fourkeys-zoom.png`——五个字符逐字可辨
  （两横破折号 / 人民币 / 顿号 / 间隔号），状态栏 Line 5 column 9 与字符数吻合。此前 Droid 斜纹
  确系字形缺失、非码点错误。**整条 AC9（引号交替 + 四个新键）全项 PASS**，平台层盲区闭合。

### M3 标点 shift 修复：键码映射 + 多码点上屏 + 热键预留（2026-11-23）

- **根因收窄**：截图证据（Notepad 中/英态成对输入）表明 `punct_fullwidth` 中英门控正常；
  英文态下 shift 组合出半角 `^ ? ,` 是系统 US 布局的正确行为，不是 IME 缺陷。本轮只补
  **中文态**下的键码映射与多码点上屏，不改中英认领逻辑。
- **键码映射**：新增 Windows-free 纯函数 `imfw::key_char(vk, shift)`
  （`framework/include/imfw/key_char.hpp`），13 类 vk × shift 两态共 34 条宿主断言；
  `key_translate.cpp` 把 modifier 计算提前，平台层只调用纯函数，双路径天然一致。
- **多码点接口**：`imfw::fullwidth_punctuation()` 与 `Scheme::punctuation()` 返回类型
  `char32_t → std::u32string`，`Intent` 增加 `text` 字段承载完整上屏文本；`^` → `……`
  （U+2026 两个码点），`<` `>` → `《》`（U+300A/U+300B），其余 22 键保持单码点。
  形码将来复用同一张表，无需再改接口。
- **热键**：Ctrl+Shift+Space 不再切中英（与单 Shift 重复），改为**吞键 no-op**；
  保留 `KeyKind::LanguageToggle` 识别，预留给后续全角/半角切换专用。
- **门禁**：新增 `key-char` 测试，ctest ON/OFF 各 20/20、check_m1 111/111、
  check_docs 7/7、seams 全在 cap（scheme-policy 15/15、ui-exit 13/13）；
  dat 指纹 `db0c7bcf` 与 zhong 5/12 页不变。
- **guest 实机验收 PASS（2026-11-23）**：owner `/step1` 安装新 IME（`b7ac4454…` 三文件 hash
  逐字节核对）后重启 guest，六键全过——中文态 `shift+6→……`、`shift+/→？`、`shift+,→《`，
  英文态 `^`/`?`/`<`（US 布局下 shift+, 即 `<`，先前验收清单写 `,` 系笔误已纠正）。
  `？`/`?` 码点靠墨迹起点位移确证（全角 x=19 / 半角 x=12），非肉眼猜测。平台层盲区闭合：
  shift 组合确实进 IME 并完成全角转换，S1 预案的 trace 构建未触发。截图见
  `m0/vm/evidence/m3-punct-accept-20261123-1934.png`。

### M3 中文体验第一批：中文标点 + 中英态显示 + 备用热键（2026-11-23）

- **中文标点（共享表）**：空组合中文态下 `, . ? ! : ; ( ) [ ] { } < > / \ " ' ~ - _ + =` 共 23 键
  映射为全角/中文标点；字母数字空格保持半角。映射表是**唯一一份** `imfw::fullwidth_punctuation()`
  （`framework/include/imfw/punctuation.hpp`，无 Windows 头、Linux 可单测），PinyinScheme 只一行转发
  ——形码将来复用同一张表，不抄表、不反向依赖 pinyin 插件。
- **翻页共存**：`,` `.` `-` `=` 同时是标点键与翻页键——空组合出标点、组合中翻页，靠
  `route_key(scheme, event, composing)` 的 `!composing` 守卫分流；`wants_key` 双路径同步认领
  （避免重演 Ctrl+Shift+G 的 G 进串 bug）。`check_m1` X2-f scheme-policy cap 12→15、
  ui-exit cap 12→13（记录了新增的合法调用点，不是放宽）。
- **中英态显示**：工具栏从「拼:开/关」扩为「拼:开·中[快] / 拼:关·英[全]」；标点态跟随 fOpen
  （`punct_fullwidth` per-HIMC、不持久化），独立标点开关留下一轮。
- **备用热键**：Ctrl+Shift+Space 切中英（新增 `KeyKind::LanguageToggle`，与 Ctrl+Shift+G 不冲突），
  imm32 同键即时刷工具栏。主热键 Ctrl+Space 因 CORE-19455 在 ReactOS 不可靠，故加此备用并在文档注明。
- **门禁**：红→绿 TDD（punctuation_test 30 断言 + scheme 一致性 + key-route 双 composing + host-key
  语法为双路径 + toolbar 新格式）；ctest ON/OFF 各 19/19、check_m1 111/111、check_docs 7/7、
  check_mkdat 全绿；dat 指纹 `db0c7bcf` 与 zhong 5/12 页不回退。
- **产物**：release `.ime` `a2aa63f9…`（951,498 B，BUILTIN_TABLE=OFF/TRACE=OFF）已部署 HTTP。

### 取消 rare 概念：低权重入码表 + [快]/[全] 唯一由 tier 决定（2026-11-23）

- **决策**：按 owner 指令，不再在引擎里用 `show_rare` 藏无字频字，改为数据层直接分级——
  有字体覆盖（tier0）但无字频的字自动赋 rank `1,000,000`（低权重，真实 rank 上限 9,900），
  作为普通候选排在末尾；framework 与 pinyin 中 `show_rare`/rare 全部删除，
  `[快]/[全]` 是唯一展示策略，完全按 dat 的 tier 位判定。
- **根因回顾**：之前 zhong 段 108 条中 82 条无频序字被引擎 `show_rare_=false` 拦截，
  `[快]/[全]` 只在 ranked 26 条里过滤（22 vs 26，同为 3 页），所以页数与 Esc 重打都不变。
  这是独立于双路径 bug 的第三个缺陷。
- **数据层**：`tools/mkdat/mkdat.cpp` 给 tier0+无字频赋低权重；指纹
  `8f8cdb33…` → `db0c7bcf…`（1,080,224 B 不变，rank 槽改变；ranked 9,898→17,306，
  unknown 34,457→27,049，tier 分布 16,500/27,855 不变）。新表已用 `build_dat.sh --install` 装机。
- **引擎/框架**：删 `PinyinSession::show_rare_` 与 `set_show_rare()`，`recompute()` 不再分流；
  `renderable_candidates()` 的 fail-open 从「全不可见或过半被剔」收窄为「全不可见」——
  码表 tier1 本就占 27,855/44,355，过半规则会把豆腐块放回 `[快]`，使开关只剩标签差异。
- **验收数值**：zhong 段 `[快]`=40 条 5 页（原 3 页，因 18 个 tier0 无频序字进候选）、
  `[全]`=108 条 12 页；`Ctrl+Shift+G` 即时重算；G 不进拼音串。
- **产物**：`rospinyin.ime` = `ad9edb663ce167368d018034fd8d507092afe1425a06d9a6396a4840d897aa15`
  （950,668 B，BUILTIN_TABLE=OFF / TRACE=OFF）；`rospinyin.dat` 指纹见上（1,080,224 B）。
  两者均已部署到 HTTP 8000，下载校验 200。安装器的 size 校验是「源与目标比对」而非硬编码，
  故 ime 体积变化不需要重建安装器。
- **门禁**：红→绿 TDD（pinyin-session 2 断言 + host-key 2 断言 + host-smoke 2 断言）；
  ctest 双配置 18/18、check_m1 111/111、check_docs 7/7、check_mkdat 全绿后部署。

### 修复 Ctrl+Shift+G 双路径缺口：G 进拼音串 + 候选不即时重建（2026-11-23）

- **现象**：实机按 `Ctrl+Shift+G` 后状态条 `[快]→[全]` 正常翻转，但字母 `G` 被当成
  拼音输入（`zhong`→`zhongg`），候选列表与页数随之错乱（`- 3 /3`）。
- **根因**：IMM32 把一次按键走两遍——`ImeProcessKey → wants_key()` 认领 ModeToggle 并
  翻转模式；`ImeToAsciiEx → handle_key()` 没有 ModeToggle 分支，`route_key()` 把 `G` 当普通字母。
- **修复**：`handle_key()` 在 `route_key()` 前拦截 ModeToggle，不再 `feed('g')`；
  用 `ImeSessionState::raw_candidates`（新增，未过滤候选缓存）立即重建 pager 并刷新 UI，
  兑现 `FRAMEWORK-REQ.md` FR-5「切换后当前组合候选立即重建」。`finish_composition()` 清缓存。
- **验证**：`tests/host_key_test.cpp` 新增双路径断言（G 不进引擎、composition 不变、
  候选即时从 10 重建为 11、UI 即时刷新）；ctest 18/18、check_m1 111/111、check_docs 7/7 全绿。
- **附**：确认运行时字形探测链（`can_render`/`GlyphProbe`/`UiCanRender`/`GetGlyphIndicesW`）
  已全仓库零命中，本问题与探测残留无关。

### pinyin dat v2 分级落地 + framework 探测链移除（2026-11-20，已实现）

上一节留下的「tier 全 0」残留已关闭，并把 `FRAMEWORK-REQ.md` 的 FR-1~FR-6 一次落地：

- **数据层**：新增 `tools/mkdat/export_cmap.py` 与 `tools/mkdat/data/droid_cmap.txt`（29,622 码点，
  从 ReactOS 自带 `DroidSansFallback.ttf` 导出，源字体 sha256 写在文件头）。`mkdat` 新增必填
  `--cmap`，按码点集写 `CharEntry.flags` bit1；`build_dat.sh` 钉死 cmap sha256，产物指纹
  `3bf4d5fa…` → **`8f8cdb33…`**。44,355 字 / 418 音节不变，**tier0=16,500 / tier1=27,855**；
  有频序的 9,898 字里 9,092 是 tier0，首屏 500 字 96.8% 不变（tier 不进排序键）。
  用 `--install` 刷新了 `m0/share/rospinyin.dat`，避免两份副本分叉。
- **引擎**：`PinyinSession::recompute()` 从 `TableEntry.tier == 0` 填 `Candidate.glyph_visible`；
  rank 与 tier 是两个独立维度（常用字也可能需扩展字体，生僻字也可能可绘）。
- **framework**：`Host` 删 `can_render`、加 `show_all_glyphs`/`toggle_glyph_mode`；
  `renderable_candidates` 改按 `glyph_visible` 过滤（`[快]` 只留可见、`[全]` 原样放行、
  全组不可见或过半不可见时 fail-open）；`ImeSessionState.full_glyph` 为 per-HIMC 会话态，
  默认 `[快]`，不写注册表；`Ctrl+Shift+G` 翻转并即时刷新工具栏 `拼:开[快]` / `拼:开[全]`；
  彻底删除 `GlyphProbe` / `UiCanRender` / `GetGlyphIndicesW`（含语法桩声明）。
- **门禁**：ctest 18/18（`ROSPINYIN_BUILTIN_TABLE` ON/OFF 两配置各一遍）、
  check_m1 111/111、check_docs 7/7、mkdat-e2e（中= tier0 / 嗯= tier1 断言）、
  MinGW i686 交叉编译通过；全仓 `can_render|UiCanRender|GlyphProbe|GetGlyphIndicesW`
  grep 无代码残留。
- **边界**：FR-8「唯一可见候选自动上屏」的策略数据 `auto_commit` 属形码码表头，形码尚未开工、
  拼音头恒 0；本次只落实 framework 侧「判据必须作用在过滤后可见集」的契约，不新增上屏通道。

### dat v2 重做：单文件 + Header 80B + 不再兼容 v1（2026-11-20，已实现）

owner 三条指令（① 不考虑 v1 兼容 ② 调整 header ③ 补齐缺口、修正 bug）触发格式重做。
此前的 64B 两文件方案（`ROSPYLEX`）尚未落地过任何文件，因此原地替换，不另起版本号。

- **Header 52→80B**：新增 `entry_size`/`code_size` 自描述尺寸，以及词组两套表的
  `lex_entry_count`/`lex_code_count`/`lex_entry_table_off`/`lex_code_table_off`；
  四张定长表（字 / 音节段 / 词 / 词组键段）首尾相接。**词组并入同一文件，取消第三种 magic**。
- **v1 不再兼容**：`version != 2` 一律拒载，不做「按 tier 0 降级读」——v1 条目没有 tier 位，
  降级读等于骗用户。运行时后果是降级不是失败：外部表被拒即回退 `pinyin/src/scheme.cpp` 的
  内置数组（`kBuiltin[]` 是 C++ 数组，不经 dat）。**`.ime` 与 `.dat` 必须同源发布**。
- **补齐的校验**（每条都有对应用例）：音节/词组键段改为**前缀和 tiling** 并强制校验（原实现空音节
  `first_entry` 写 0，契约根本无法检查）；`rank == 0` 由静默接受改为拒载；`flags` 保留位由不查改为拒载；
  词组表「声明了就必须自洽」（无键、跳词、单音节词均拒）；偏移链改 **64 位算术**防回绕；
  `entry_size`/`code_size` 与记录宽度不符即拒（抓半升级文件）。
- **修正的 bug**：`tests/code_table_test.cpp` 原用 `kVersion + 1` 表示「未知版本」，而它就是下一个合法版本
  ——一旦该版本落地，用例会从「拒载」静默变成「解析」。改为 `0x7F7F`。
- **产物**：`rospinyin.dat` 902,776 → **1,080,224 B**（+177 KB），44,355 字 / 418 音节 / 118 多音 /
  首屏覆盖 96.8% 全部不变（容器变了、载荷没变）；`build_dat.sh` 指纹更新为 `3bf4d5fa…`，
  端到端重建（含原始输入 sha256）逐字节一致。
- **顺带修掉一个已被新格式放大的老坑**：`m0/share/rospinyin.dat` 与 `build/m2-data/` 两份副本一直靠手工
  `cp` 同步（M2-REMAINING / M2-REPORT 都登记过）。v2 落地当天它就真的发作了——`m0/share/` 还是 v1 表，
  v2-only 加载器会拒载并静默回退内置数组，VM 验收会看到"候选突然变少"却查不出原因。
  `build_dat.sh` 新增 `--install`（默认 `m0/share/`，只在指纹闸通过后拷贝），并已用它把该目录刷新为 v2。
- 影响面：`dat_format.hpp`（80B 契约、删 v1 结构与 `HeaderV2`）、`code_table.cpp`（v2-only 加载器）、
  `mkdat.cpp`（80B 头 + 前缀和段）、`code_table_test.cpp`、`check_mkdat.py`、`coverage_report.py`、
  `build_dat.sh`；文档 `DAT-FORMAT-V2.md` 全文重写，统一文本与 `XINGMA-PLAN.md` §4.1 同步为 80B。

### dat v2 七项裁决关闭 + 词组表同骨架方案（2026-11-20，规范 + 头文件契约，零行为变更）

> 本节记录当时的裁决过程；**Header 尺寸与词组承载方式已被上一节取代**，七项裁决结论仍有效。

- 上一版留下的 7 项待裁决**全部关闭**（`DAT-FORMAT-V2.md` §10 现为裁决记录表）：
  ① 共享校验按调用方传入的 magic 做白名单（拼音只认 `ROSPYDAT`，拒绝 `ROSSHDAT`）；
  ② `rank` 合法 = `≥ 1` 或 `== kUnknownRank`（34,457 条无频序字得以保留）；
  ③ 槽 4 归拼音 `alt_off`，不校验为 0（多音字 109 条次读音）；④ 拼音的形码专用 header 字段严格 0；
  ⑤ 词组沿用同一格式（见下）；⑥ v1 表全 `tier = 0` 的降级接受，发行包与 CI 同源换 v2；
  ⑦ 统一文本 §2.1 公式笔误改为 `64 + entry_count × 24`。
- 上位文本同步修订：`xingma/docs/glyph-tier/UNIFIED-DAT-FORMAT.md` §5 第 1/6/7 条按裁决改写、
  §2.1 第 28 行公式就地修正、§7 标注「已执行」、新增 §10「拼音侧裁决回执」与表族 magic 注册表。
- 第五项（词组）结论：**保持相同格式不等于扩 Entry**——24B 六槽已够表达词条
  （槽0 文本池偏移 / 槽1 rank / 槽2 音节数 / 槽3 读音 / 槽4 保留 / 槽5 flags），
  缺的是「表类型标签」和「第二套键空间」，故取**同骨架 + 第三种 magic `ROSPYLEX` + 独立文件**
  `rospinyin-lexicon.dat`；扩 Header 到 72B 的真单文件方案被否（会连带形码侧返工）。
  新增 `DAT-FORMAT-V2.md` §11：槽语义表、Code 键按字节序二分、校验补充、
  体积量级（10 万词 ≈ 4.5 MB）、M4 落地时序。
- `framework/include/imfw/dat_format.hpp` 增加 `kMagicLexicon`、`LexEntryV2`(24B)、`LexCodeV2`(16B)
  与 static_assert；v1/v2 结构与加载器行为一字未动（无读取方）。

### 码表 dat 统一格式 v2 冻结（2026-11-20，规范 + 头文件契约，零行为变更）

> 本节为首次冻结记录；布局细节已被上方两节迭代取代（Header 52→64→80、词组从独立文件到同文件）。

- owner 裁定：接收 `xingma/docs/glyph-tier/UNIFIED-DAT-FORMAT.md` 为**新版 dat 的唯一冻结版本**——
  拼音 `rospinyin.dat` 与形码 `shape.dat` 同骨架、分 magic（`ROSPYDAT` / `ROSSHDAT`）。
  拼音侧落地文本为新增的 `docs/plan/DAT-FORMAT-V2.md`：Header 64B、Entry 24B 六槽、
  `flags` bit1 = `tier`（**0 = Droid 保底可绘，1 = 需额外字体**）；两文冲突以统一文本为准。
- `framework/include/imfw/dat_format.hpp` 增加 v2 契约（`kVersionV2`、`HeaderV2` 64B、
  `CharEntryV2` 24B、`kFlagTier`），static_assert 钉住尺寸；**v1 结构与 `kVersion` 原样保留**，
  加载器行为不变（v2 读取随 F-T1 落地）。
- 拼音三条校验红线写入规范：① 拼音入口只认 `ROSPYDAT`（防止形码表被静默误读）；
  ② `rank == kUnknownRank` 合法（44,355 条里 34,457 条无频序）；③ 槽 4 是 `alt_off`，
  不得要求为 0（多音字次读音）。
- 文档口径同步：`PLAN.md` §12、`ROADMAP.md` §F、`M2-REMAINING.md` 的 tier 编号改为 0 = 保底可绘。
- 当时遗留待裁决 7 项，同日全部关闭，见上一节。

### F 里程碑计划变更：分级码表 + 全字形开关（2026-11-19，仅计划文档）

- owner 决策：摒弃「调用输入法时运行时字形探测」路线（原 F0 GDI 探针、F1 多字体探针、
  F4 过滤三态化、D-F1 风格决策），改为**构建期分级码表 + 用户全字形开关**：
  1. `.dat` 按 Droid Sans Fallback 的 cmap 覆盖分两级（tier 0 = 系统保底可绘；
     字段形态最终由 2026-11-20 统一格式冻结为 Entry `flags` bit1），
     mkdat 产出 dat v2；
  2. 输入法新增「全字形」开关：关闭态（默认）候选只含 tier 0、零方框由构建期保证；
     打开态显示全部（需字体支持）；工具栏 `拼:开/关` 旁新增 `快/全` 指示器；
     切换交互按实现难度先实现一种（首选 lone-Ctrl 热键），另一种归状态工具条；
  3. 安装器与发布说明提示「全字形模式需字体支持」；
  4. 开关不写注册表、不写文件、零持久化，IME 重选 / 切换输入法 / 切换上下文即重置回关闭态。
- 附带决策：`GlyphProbe`/`UiCanRender`/`renderable_candidates` 运行时探测链退役
  （X2-f 的 can-render seam 归零）；字体包（≈57 MB）保留但移出关键路径，服务打开开关的用户。
- 文档落地：`ROADMAP.md` §F 重写（F0→F-T1..T4）、`PLAN.md` §12 重写（8-12 → 5-7 人日）、
  `docs/font/` 五份评估文档加变更标注（选型结论仍指导字体包）、
  `M2-REPORT.md`/`M2-REMAINING.md` 的 P1-2 后续口径更新。
- 代码零改动；F0 不再是 M3 前置，M3 即刻解锁。

### X2 收口总验收

- 所有 X2 子项已合入 `main`，PLAN 清单无未勾选项；收口重跑 `ctest` 17/17、
  `check_m1` 109/109、`check_docs` 7/7、`git diff --check` 通过。
- `linux-ci` 与 `win32-cross` 两条 preset 路径均重建通过；两个独立交叉构建目录的
  `.ime` 逐字节相同（953,082 B，sha `f3e33b0a…`）。
- 对外面未变：16 导出名及顺序、5 个导入 DLL 及函数集逐条同序一致；w1/w2/w3 是行为变更，
  字节变化是预期，不是 ABI 回归。
- 真机观感三项（状态指示器、候选窗稳定性、翻页保持）仍待用户在 VM 中确认，不由绿灯代替。

### Seam 清单与调用点上限（X2-f）

- 新增 `tools/seams.py`：统计换前端时要动的 5 条 seam（`engine`、`scheme-policy`、`ui-exit`、
  `imm32-abi`、`can-render`），先剥注释再计数，避免把注释里的路径或名字当成调用点。
  当前计数全部等于上限：4/4、12/12、12/12、16/16、2/2。
- `check_m1.py` 直接 import `seams.py` 的 `over_cap()`，不再复述一套正则：任一 seam 越界即
  报错，数字只能随代码一起改。`check_m1` 108 → **109/109**，`ctest` 17/17、`check_docs` 7/7。
- 5 次变异（各 seam 制造一处越界）全部变红。只加工具与断言，不改运行时代码、不改导出/导入面、
  不改发布产物。

### 翻页状态合入 main（X2-w3）

- `CandidatePager::replace()` 与 `reset()` 分工：`Input/Absorb` 继续打字时用 `replace()` 保留
  当前页（页不存在时 clamp 到最后一页）；提交、Backspace、Esc 仍用 `reset()` 从第 1 页开始。
- `candidate_pager_test` 新增保留页 / clamp / 空候选三组；`host_smoke` 新增"翻到第 2 页后
  继续打字仍在第 2 页"的精确日志段。3 次变异全红。
- `ctest` 17/17、`check_m1` 107 → **108/108**、`check_docs` 7/7。
- 导出/导入面不变；`.ime` 952,485 → 953,082 B，sha `1ced1364…` → `f3e33b0a…`。真机待验。

### 候选窗稳定性合入 main（X2-w2）

- `PinyinSession::recompute()` 只给已完成音节发候选。新增 `completed_syllables()`：
  整串可切分照旧；尾随撇号保留前面的音节；否则取"最长可完整切分的头 + 尾部仍是合法前缀"。
  `nihao` 逐键候选数从 `0,4,0,4,4` 变为 `0,4,4,4,4`。
- **产品决策变更**：旧测试 `trailing separator has no candidates` 被改成"保留 `[xi]` 与「西」"，
  另加 `zhongguo` 无空档 / `zhongg` 保留「中」/ 上屏后尾巴 `g` 留下三组判据。
- 3 次行为变异全红；`ctest` 17/17、`check_m1` 107/107、`check_docs` 7/7。
- 导出/导入面不变；`.ime` 951,461 → 952,485 B，sha `0ac616f1…` → `1ced1364…`。真机待验。

### 状态指示器合入 main（X2-w1）

- 工具栏现在显示 `拼:开` / `拼:关`；托盘红底「中」跟 HKL 走，不随 Shift 变。首次绘制也带
  `fOpen`，键路径每键和 Shift 后各同步一次（`Ctrl+Space` 会绕过我们直接改 `fOpen`）。
- 与 X2-c/d/e 的冲突按"保留新架构、补新行为"解决：两条激活路径仍是 X2-d 的
  `activate_session()`；分支里 5 处 SDK 宏补丁不再带回（X2-e4 已归 stub）。
- `ctest` 16 → **17/17**（新增 `toolbar-text`）、`check_m1` 104 → **107/107**；3 次变异全红。
- 16 导出与 5 个 DLL 的导入函数集逐条同序不变；二进制大小 947,820 → 951,461 B，
  sha256 `b0529131…` → `0ac616f1…`——这是预期中的行为变更。真机同框待验。

### 时间戳格式器成为公共服务（X2-e6）

- `trace_stamp.h` 从 `framework/platform/win32/imm32/` 升格为
  `framework/include/imfw/trace_stamp.hpp`。`dllmain.cpp`、`trace_line.cpp` 与拼音数据源
  统一包含公共头；`kTracePath` 与 `put_uint` 仍只有一份实现，没有复制。
- `pinyin/CMakeLists.txt` 删掉指向宿主 imm32 目录的 include 路径。engine 通过
  `imfw-engine` 的 PUBLIC include 拿到公共头，跨层依赖归零。
- `check_m1` 100 → 104：公共头归属、engine 无平台 include、宿主调用者仍共享、
  私有头不复活。3 次变异全红；另做 1 次"写成注释"控制，确认断言匹配调用而非词。
- 对外面零改动：交叉构建 sha256 仍为 `b0529131…`；trace 版 971,833 B 且三条
  `dat ...` 诊断串仍在。

### 版本只有一个真值（X2-e5，达成 G7）

- `CMakeLists.txt` 不再写死 `project(VERSION 0.0.1)`：配置时从 `ime/version.h` 读取
  MAJOR/MINOR/PATCH 与版本字符串，`PROJECT_VERSION` 现在是 **0.0.2**。字符串与数字
  不一致直接 configure 失败，不再静默回退。
- `.ime` 资源原本就从 `version.h` 展开，未改；`check_release_version.py alpha0.0.2 --binary`
  解析出的 FILEVERSION 与字符串均与 tag 一致。
- `check_m1` 97 → 100：派生关系、禁止第二处 release tag / 裸 FILEVERSION、资源继续用宏。
  4 次变异全红。Markdown 历史叙述与两个发版脚本中的示例字面量是显式白名单，不是漏扫。
- 对外面零改动：交叉构建产物 sha256 仍为 `b0529131…`。

### 平台补丁归位：生产代码不再猜 Win32 常量（X2-e4）

- 五个 UI TU 中 **47 处** `#ifndef <Win32常量> / #define ... / #endif` 全部删除（审计只点名了
  其中 30 处）。真实 `<windows.h>` 一直提供这些宏，补丁在发布构建里从未生效；它们只是
  Linux 宿主语法检查的拐杖。
- `tools/syntax_stub/windows.h` 补齐 25 个窗口样式、消息与 GDI 度量宏。stub 的值仅用于
  语法检查，不进产品；真实值由 MinGW SDK 提供。
- `check_m1` 94 → 97：生产侧结构断言、stub 表面覆盖断言、CI syntax check 覆盖断言；
  3 次变异全红。
- 交叉构建前后 `.ime` 的 sha256 完全相同（`b0529131…`）——补丁本来就是死代码，这是最硬的
  "行为不变"证据。

### 构建配置收敛：presets 是唯一出处（X2-e3）

- **`CMakePresets.json`（新）**：把 CI 与本地反复复述的 `-D` 列表写成 6 个 configure preset、
  6 个 build preset 和 1 个 test preset。CI 现在只写 `cmake --preset linux-ci` /
  `cmake --preset win32-mingw` / `cmake --preset win32-intree` / `cmake --preset win32-toy`；
  `check_m1` 断言这些名字仍在，避免工作流改了 preset 却没人改断言、最后什么都没测。
- **缺目录改为硬失败**：根 `CMakeLists.txt` 的 5 处 `EXISTS` 守卫全部删掉。原来 `tools/rhash`
  目录消失也能 configure 成功，只是产物少一个 exe；现在 `add_subdirectory` 直接报 configure 错误。
  这与 X2-e2 把 weak 兜底编译掉是同一种修法：缺东西必须当场说。
- **统一根变量与 C 标准**：子目录一律 `PROJECT_SOURCE_DIR`；显式 `CMAKE_C_STANDARD 11` +
  `REQUIRED` + `EXTENSIONS OFF`，C 工具不再跟随编译器默认值漂移。
- **`cmake/StaticRuntime.cmake`（新）**：`rospinyin_static_runtime()` /
  `rospinyin_reproducible_pe()` 两个函数集中静态运行时与无 PE 时间戳策略。`.ime`、安装器、
  `rhash.exe`、`wget.exe`/`curl.exe` 全部按调用申请；此前只有 `.ime` 有可复现链接，
  而 `rhash.exe` 正是回答"装的是不是这一版"的工具，它自己却带时间戳。
- **`check_m1` 87 → 94 项**：7 条新断言全部按"匹配调用"写；7 次变异逐个变红。
- 判据：16 导出名及顺序、5 个 DLL、每 DLL 导入函数集逐条同序完全一致；toy/trace/in-tree
  三种形态构建通过；两个 Ninja 目录同源码产物逐字节相同。可复现性**不跨生成器**——
  Ninja 与 Makefiles 的链接命令行不同，同源码同大小但 sha 不同，这是边界不是缺陷。

### 数据源归位，缺席即链接错误（X2-e2）

- **`pinyin/host/dat_source_win.cpp` 归 `rospinyin-engine`**（Windows 分支），不再由 `ime/CMakeLists.txt`
  列出来编译。它是拼音方案自己的数据来源，不是装配层的细节。
- **weak 兜底在 Windows 上被编译掉**（`ROSPINYIN_REQUIRE_SYSTEM_TABLE`）：`pinyin/src/dat_source.cpp`
  里那个 `return nullptr` 的 `load_system_table()` 只保留给 Linux 与宿主测试。于是"忘了编真实数据源"
  从**静默降级**变成**链接失败**——实测改动前删掉那一行仍能编出 942,989 B 的 `.ime`（正常 948,481 B），
  装上去只是候选变少、多音字消失，没有任何提示。
- **`ime/CMakeLists.txt` 清理**：连同 X2-e1 留下的临时 include 路径、以及 `if(ROSPINYIN_TRACE)
  target_compile_definitions(rospinyin-ime …)` 一并删除——该目标里已没有读这个宏的 TU，
  留着就是"看起来生效、实际没改一个字节"的开关。
- **`check_m1` 83 → 87 项**：数据源归属（匹配 `target_sources(...)` 这个调用，不匹配路径词）/
  Windows 必须有 `ROSPINYIN_REQUIRE_SYSTEM_TABLE` / 守卫只包住兜底 / 装配目标不再声明 trace。
  变异 4 次全红（含"把宏改成注释"——词还在、调用没了）。
- 对外面：16 导出名及顺序、5 个 DLL、每 DLL 导入函数集逐条同序仍完全一致；函数符号 1386 个两边逐个相同。
  i686 拼音 `948,481 → 947,820 B`（−661，全在节对齐）、trace 版 `971,982 → 971,833 B`、玩具不变。
- 遗留：`dat_source_win.cpp` 仍引 `trace_stamp.h`，`rospinyin-engine` 因此带一条指向
  `framework/platform/win32/imm32` 的 include 路径；由 X2-e6 收掉。

### 平台层成为两个库（X2-e1）

- **`framework/platform/win32/CMakeLists.txt`（新）**：`imfw-win32-imm32`（宿主 7 个 TU）与
  `imfw-win32-ui`（窗口 5 个 TU）两个静态库。此前"什么属于宿主层"只存在于 `ime/CMakeLists.txt`
  那张 12 行源码清单里。
- **`ime/CMakeLists.txt` 只剩装配**：scheme 源码 + `rospinyin.def` + `rospinyin_res.rc`，
  一行平台源码都不写。拼音与玩具方案走同一份装配逻辑。
- **两个库互为依赖**（宿主调 `Ui*`，窗口层读 `imfw::g_hInst`）。CMake 允许 STATIC 成环，两条边都写出来；
  **没有**造第三个 "common" 库去把环藏起来。
- **`.def` 不会拉档案成员**：GNU ld 只为未定义引用拉静态库成员，而 16 个导出名是导出条目不是引用，
  首次链接直接 `cannot export ImeProcessKey: symbol not defined` × 16。给宿主库套
  `-Wl,--whole-archive` / `--no-whole-archive`，并写成断言（删掉即红）。
- **`option(ROSPINYIN_TRACE)` 上提到顶层 `CMakeLists.txt`**：读它的是平台库，而 `framework/`
  在 `ime/` 之前配置——留在原处会让 `-DROSPINYIN_TRACE=ON` 只影响装配件，且**无声**。
- **`.ime` 现在可复现**：加 `-Wl,--no-insert-timestamp`。在此之前 ld 把链接时刻写进 PE 头，
  两个构建目录编同一份源码得到**同为 948,481 B 但 sha256 不同**的产物（只差 6 字节：
  `TimeDateStamp`、`OptionalHeader.Checksum` 及 2 个镜像字节）。"同一个哈希"因此只能回答
  "是不是同一个文件"，回答不了"是不是同一次构建"——这正是 `artifact_hashes.py` / `rhash.exe` 要回答的。
  现在两个目录的产物逐字节相同（`134f7fd4…`）。
- **`check_m1` 78 → 83 项**：每个平台 TU 只属一个库（双向 + 先剥 CMake 注释）/ `ime/` 不许出现
  `../framework/platform/win32/` / whole-archive 紧贴宿主库 / trace 宏的声明位置 / 可复现链接。
  变异 4 次全红。
- 对外面：16 导出名及顺序、5 个 DLL 依赖、每 DLL 导入函数集**逐条同序**一致。
  i686 拼音 `947,969 → 948,481 B`（+512，一个文件对齐块）；trace 版 `971,982 B` 不变；玩具 `+1,333 B`。
- 顺带修 HANDOVER §4 目录树：`framework/host/`、`framework/ui/` 是 X1 之前的布局。

### 拆 god object（X2-d）

- **`imm_entry.cpp` 613 → 314 行**，按职责拆出三个 TU（`imfw` 宿主层现在是一张能一眼看完的地图）：
  - `key_translate.cpp`（103 行）：vk → `KeyEvent`（key-up 位）、`KeyResult` → `TRANSMSGLIST`
    （`WM_IME_CHAR` 容量与 `TRANSMSGLIST` 偏移规则）。**不再叫 `emit_text`**：它只发射 commit，
    与 `imfw::emit_text` 同名会让读者以为两者是一回事。
  - `win32_host.cpp`（92 行）：`Win32Host` —— 键策略的 Win32 半边，**整个平台层唯一实现 `imfw::Host` 的地方**。
  - `trace_line.cpp`（117 行）：`ROSPINYIN_TRACE` 通道。`#if` 开关换成 `IMFW_TRACE_ON`，
    插桩代码不再自己写 `#if defined(ROSPINYIN_TRACE)`。
- **两条激活路径合成 `activate_session(hIMC)`**：`ImeSelect(TRUE)` 与 `ImeSetActiveContext(TRUE)`
  原本做同样三步但**顺序相反**（U1"首次激活是关的"就是这么来的）。顺序固定为
  对齐 `fOpen` → `on_select(true)` → 工具条。**解除激活没有合并**（一个要销毁会话、一个只隐藏窗口，
  合并是改行为）。
- **trace 的两份手写十进制转换合并**到 `trace_stamp.h` 的 `put_uint()`，并给它补 `cap` 参数，
  让"截断而不是越界"可证。
- **`check_m1` 71 → 77 项**：拆 TU 让一多半 `... in entry` 断言失效（不是行为变了，是文件里没有了）。
  改法不是"拼 4 个 TU 继续匹配"，而是**按归属双向钉**：该有它的 TU 必须有，另一个必须没有。
- 平台层总数 **2511 → 2689 行（+178）**：四个文件各自的许可证头与 namespace 壳。
  `imm_entry.cpp` 少了 299 行，别只看这一个数字。
- 对外面：16 导出名及顺序、5 个 DLL 依赖、每个 DLL 的导入函数集**逐个一致**；i686 `+821 B`。
- **真机已验**（2026-11-19）：`dir` = 947,969 B，记事本 `nihao` → 9 条候选、页码 `1/4`、无残窗，
  选字 / 翻页 / Backspace / Esc / Shift 逐项正常。证据 `m0/vm/evidence/x2d/`。
- 注意：之后 X2-e1/e2 只动构建组织，尚未上机（共享目录备有 `rospinyin-e2.ime`）。

### 键路由提取为纯函数（X2-c）

- **新增 `framework/include/imfw/intent.hpp`（75 行）+ `framework/src/key_route.cpp`（70 行）**：
  `Intent route_key(const Scheme&, const KeyEvent&)` —— 一个键翻译成一个 `Intent`
  （`None / Input{ch} / Select{slot} / PagePrev / PageNext / Backspace / Escape`），
  不碰 session / engine / host，也不看 `key_up`/`ctrl`/`alt`/`fOpen`（那是归属判定，归 `wants_key`）。
- **`handle_key` 变成 `switch (intent.kind)`**，并且不再触碰 `scheme`：两个策略问题只问一次，在路由里问。
- **两处与计划不同**：`SelectDigit(n)` 改名 `Select{slot}`（空格不选数字却选第 1 个，旧名会让名字撒谎）；
  `ToggleLang` **删除**（Shift 那条路在 `wants_key`，是归属判定；一个只有"永不 dispatch 的那一层"
  才能产出的意图是陷阱）。
- **新增 `tests/key_route_test.cpp`（22 条断言，`ctest` 16/16）**：每个 Intent + payload、
  "键由方案决定"（`q`/`j`/`k` 的自定义方案，`1` 对它无意义）、分支顺序（同一键被两处声明时选择赢）。
- **判据没动**：`host_smoke` 的 13 条日志一行未改——搬判定时最容易顺手改的就是分支顺序。
- `check_m1` **71/71**（+3；G4 那条从 `host_key.cpp` 改指 `key_route.cpp`）；变异 6 次全红。
  其中一次暴露了我自己新断言的假绿（`"scheme."` 匹配不到 `scheme_instance().`），
  改成"不许有任何策略调用 + `scheme_instance()` 只许一次"。
- 对外面：16 导出 / 5 依赖 / 各自导入函数集**逐个一致**；i686 `946,299 → 947,148 B`（+849）。

### 状态指示器：Shift 切状态，不切布局（2026-11-19）— 已合入，见上方 X2-w1

> **状态：已实现并验证，`main` 上没有。** 在分支 `wip/status-indicator`；按用户"和候选窗补丁
> 一起排期、先把 X2 做完"的决定，排入 PLAN-MODULARIZATION §3「X2-w」，顺序 w1 → w2 → w3。
> 下面记的是那份改动的实测数字，不是 `main` 的。

- **语义澄清**：托盘红底「中」跟键盘布局（HKL）走，Shift 只改 `fOpen` → 它**不该变**，此前
  "托盘不跟随"的记录方向有误。状态由我们自己的工具栏显示：`拼:开` / `拼:关`。
- **`Scheme::toolbar_state_label(bool)`**（默认 `nullptr` = 无状态，四个假方案零改动）：
  拼音 `开/关`，玩具 `on/off`。
- **`framework/src/toolbar_text.cpp`（新，可移植）**：`拼` + `:` + 状态。提到可移植层是为了能测——
  窗口要 GDI，字符串不用。新增 `tests/toolbar_text_test.cpp`（`ctest` **16/16**）。
- **`toolbar.cpp`**：宽度改为实测（原来写死 44 px 会把 `拼:开` 裁掉），右边缘固定向左生长；
  文本相同且可见时直接返回，避免每键一次 `InvalidateRect`。
- **`imm_entry.cpp`**：每个键在 `ImeProcessKey` 里拉一次状态（bool 比较），Shift 手势后立刻再拉
  一次。用"拉"而不是给 `Host` 加钩子，是因为 imm32 的 Ctrl+Space 直接改 `fOpen`、根本不进我们 DLL。
- `check_m1` **71/71**（+3：标题必须由 `toolbar_text` 生成且旧直传必须消失、两处同步计数、
  布局切换函数全仓库 0 处）；变异 5 次全红；16 导出 / 5 依赖 / 各自导入函数集全部一致；
  i686 `949,940 B`（+3,641）。
- 真机待验：一次 Shift 后 `拼:开`→`拼:关` 与托盘「中」不变需同框确认。

### 宿主冒烟（X2-b）：一段固定键序 + 一列精确的宿主调用

- **新增 `tests/host_smoke_test.cpp`**（463 行，`ctest` 15/15）：`zhongguo` → `2` → `Backspace`×2 →
  `Esc` → 单独 `Shift`，断言 **13 条 host 调用逐字相等** + commit 序列 `["钟"]` + 引擎收到的操作序列。
- 假件：`ScriptedEngine`（固定返回队列，空了即失败）、`RecordingHost`（一次调用一行日志）、
  `SmokeScheme`（字母表 + 默认选字/翻页键）。驱动层复刻 IMM32 的门：`wants_key` 为真才调
  `handle_key`。
- 断言对象是**调用序列**而不是最终文本——X2-c/X2-d 的验收都是"序列不变"，只比文本查不出
  重排 `show`/`hide`、漏刷 UI、多调引擎这三类回归。
- `check_m1` 68/68：新增"冒烟文件必须存在**且**注册进 ctest"（只存在不注册的测试看起来像覆盖）。
- 真机 Shift 复测：`abc` 直接上屏、`ni` 候选回来 → 切换生效；托盘红底「中」是 ReactOS 通知区的
  布局指示器，不反映 `fOpen`，已记入待排期（让我们自己的工具栏显示 拼/En）。

### 键策略剥离（X2-a）：最忙的 90 行第一次有宿主测试

- **新增 `framework/src/host_key.cpp`（进 `imfw-engine`）**：`handle_key()` 与 `wants_key()`
  是原 `process_key()` / `should_consume_key()` 的逐条搬运。判定不再需要 `<windows.h>`。
- **新增 `framework/include/imfw/host.hpp`**：`KeyEvent`（vk / ch / kind / key_up / ctrl / alt）、
  `KeyResult`（commit）、`Host`（open 读写、show/hide、can_render、2 个默认空诊断钩子）。
  `KeyKind` 让策略里不出现任何 `VK_*` 常量。
- **`ImeSessionState` 搬到 `framework/include/imfw/session_state.hpp`**：它本来就全是可移植
  类型，之前只是和 IMM32 的 store 放在一起，那也是键路径无法脱离 windows.h 的原因之一。
- **`imm_entry.cpp` 只剩适配器**（783 → 609 行）：`key_event_from()` 做 vk→kind/字符翻译，
  `Win32Host` 实现 `Host`。
- **行为不变**：分支与副作用顺序逐条核对，无判定改动；判据换成"PE 对外面不变 + 宿主测试"，
  因为代码换 TU 后字节必然变（拼音版 946,299 B，+4,207 B；16 导出、导入函数表逐个一致）。
- **测试**：新增 `tests/host_key_test.cpp`（35 条断言，假 engine + 假 host），`ctest` **14/14**；
  `check_m1` **67/67**；两次踩到"关键词出现即通过"的假绿，断言改为钉完整调用形式。

### 注入缝（X2-a0）：scheme 可替换，框架不动

- **`imfw::SchemeRegistry`**（`framework/include/imfw/scheme_registry.hpp`）：把 `scheme_instance()`
  拆成"创建"（装配件提供 `scheme_factory()`）与"查询"（框架 `get()`，结果缓存一次）两半；
  `install(Scheme*)` 是测试/宿主的注入点。`scheme_instance()` 保留为别名，**10 处调用点零改动**。
  解决审计 A-P0-2：此前换一个方案只能换掉框架所依赖的那个符号再重编。
- **toy scheme**（`samples/toy-scheme/`）：字母表 `a-z`、每键两个候选、零数据纯 ASCII，
  作注入缝首个消费者；`-DROSPINYIN_SCHEME=toy` 编出玩具版 `rospinyin.ime`（870,475 B，
  不可发布，configure 时有明确警告）。该提交 `framework/` 零 diff——G4 判据提前达成，
  X3 只剩打包与文档。
- **门禁**：`check_m1` 65 项（装配件断言改为查定义形式，堵掉"注释里出现关键词即通过"的假绿）；
  CI 语法检查覆盖玩具路径，MinGW job 多一个 `build-toy` 并断言两个 `.ime` 不是同一份字节。
  `ctest` 13/13（新增 `scheme-registry`、`toy-scheme`）。

### 架构审计复核与 X 计划扩容

- **新增 `docs/reviews/ARCH-AUDIT-VERIFICATION.md`**：对一份外部架构审计（13 条问题结论）逐条回代码取证。
  结论：**11 条成立、1 条成立但证据过期、1 条已过时**；量化数字 12 项中 10 项精确。
  补了审计漏掉的 3 条（两条激活路径顺序相反、计划自身基线数字失真、`ime/version.h` 是第四处版本声明）。
- **X1–X4 计划扩容**（`docs/plan/PLAN-MODULARIZATION.md`）：
  - X2 从"剥键路由 + 冒烟"扩为"安全网 + 构建收敛"，工期 3-5 天 → **6-8 天**；
    新增注入缝（`SchemeRegistry` + toy scheme，原属 X3）、拆 god object、库目标、presets、版本收敛。
  - X3 从"造玩具方案"降级为"接入演练 + per-instance 隔离"。
  - ROADMAP 的 X 表与总工期同步：v0.1 推迟约 1 周 → **约 1.5 周**。
- **一处顺序修正（本次唯一改了审计建议顺序的地方）**：审计把"Win32 层独立成库 + presets"排在
  冒烟测试之后是正确的，原计划想放 X1 之后是错的——**X1 的验收判据是字节比对，拆库后字节必然变，
  判据当场失效**，无法区分"拆库导致的差异"和"拆错了导致的差异"。所以构建收敛必须在 `host_smoke`
  之后，用行为判据验收。

### 结构调整（X1 目录归位）

- **`framework/host/` → `framework/platform/win32/imm32/`（9 个文件）、`framework/ui/` →
  `framework/platform/win32/ui/`（10 个文件）**，全部 `git mv`，零逻辑变更。
  目录名陈述事实（这段代码就是 Win32 + IMM32），不用 `frontend/` 那种预设抽象的名字。
- **验收看字节而非测试**：同工具链干净构建前后各一次，`.ime` 940,888 B 完全一致，
  仅 3 个区域不同（`0x88` 时间戳、`0xD8` 校验和、`0x60A04` 导出表时间戳），全部是链接器戳。
- **新增 `tools/compare_ime.py`**：按 PE 结构（数据目录 #0 / #6）定位链接器戳字段，
  不硬编码偏移；判据本身做过 4 次变异验证（翻转代码字节、截断、交换源文件顺序、不动）。
- **修正计划中的技术错误**：`0x60A04` 不是"调试字段"——该镜像没有调试目录，
  它是 `IMAGE_EXPORT_DIRECTORY.TimeDateStamp`。
- **修复一处长期失效的 CI 门禁**：`IME source syntax check` 因 `tools/syntax_stub/imm.h`
  缺 `HIMC`/`ImmGetOpenStatus`/`ImmSetOpenStatus` 一直失败，挡住 engine-smoke 后续全部步骤，
  并使 `rospinyin-m2-data` artifact 从未上传、`publish-artifacts-branch` 永久连带失败。
  补全 stub 后恢复（`windows.h` 补 15 个符号），并做了 3 次变异验证。

### 仓库结构

- **文档全部收进 `docs/`，根目录只留 `README.md`（+ `LICENSE`、`NOTICE.txt`、`CMakeLists.txt`）**。
  16 个根目录 `.md` 按「谁在什么时候读」分为六类：`plan/`（每轮必读的活文档）、
  `handover/`（交接与变更登记）、`milestones/`（阶段报告，只读）、`font/`（字体与字形专题）、
  `reviews/`（跨切面评估）、`releases/`（发版说明，机器读取）。`docs/README.md` 是唯一索引。
- **新增门禁 `tools/check_docs.py`（7 项，已接入 CI）**：根目录不得有多余 markdown、
  `docs/` 下每个文档必须登记在索引里、相对链接必须可解析、链接不得闭合两次、
  `docs/releases/` 命名须匹配 tag、子系统文档须贴着代码。整理若没有门禁，
  下一份报告还会落在 `README.md` 旁边。
- 引用同步：14 条 markdown 链接按新位置重算、59 处行内路径加 `docs/` 前缀；
  `tools/check_release_version.py` 与 CI 的发布 job 改读 `docs/releases/<tag>.md`。

### 发版工程化

- **版本号收敛到单一真相源**：新增 `ime/version.h`，`rospinyin_res.rc` 从这里展开
  `FILEVERSION` / `FileVersion` / `ProductVersion`。此前资源里写死 `0, 0, 1, 0` 与
  `"alpha0.0.1"`，**`alpha0.0.2` 发布后仍如此**——文件属性显示的版本是错的，
  而"发布的二进制 = 该 tag 的构建"当时无法检验。
- **新增版本门禁** `tools/check_release_version.py <tag> [--binary X.ime]`：校验
  tag ↔ `ime/version.h` ↔ **产物 PE 里的 `FILEVERSION`**（自行解析 `.rsrc`，无第三方依赖），
  并要求 `docs/releases/<tag>.md` 已存在。反例实测可判红（拿 rc 仍是 0.0.1 的旧产物跑，
  输出 `binary=0.0.1.0`）。
- **CI 由 tag 触发发版**（P2-1）：`on.push.tags: ['alpha*','beta*']` → `release` job，
  `needs: [engine-smoke, windows-build]`，用**本次运行的产物**发布 `.ime` / `.dat` /
  `install-rospinyin.exe` / `INFO.txt` / `SHA256SUMS.txt`，发布后把资产下载回来
  `sha256sum -c`。手工上传不再是路径；`tools/make_release.py` 降为兜底。
- 顺带核实：按 CI 步骤本地装配一遍，`.dat` 的 sha256 与 `alpha0.0.2` 已发布资产一致，
  说明 CI 从固定源编译的数据表可重现发布物。

### 门禁

- **契约断言从「黑名单扫词」改为「调用白名单」**（`tools/check_m1.py`，59 → 63 项）：
  旧的 `installer never writes Preload` 扫的是源码里的 `"Preload"` 一词，
  而写注册表的是平台；把写入写成 `L"Keyboard Layout\\Pre" L"load"` 即可绕过（实测旧断言 0 命中）。
  现改为 5 条结构断言：`DLL_PROCESS_ATTACH` 调用名白名单、类注册只调 `RegisterClassExW`、
  `ImeInquire` 有拒绝分支、安装器注册表写入限于两键白名单、注册表路径必须由
  `kKeyboardLayouts` 拼出。每条都做过反向验证（改坏必 FAIL）。

### 前提变更（文档层面，不改运行时代码）

- **M0 那次 `0xF4` 的归因被推翻，红线 #2 降级为部署偏好**。立项时把崩溃归因为
  「`Preload` 预载第三方 IME ⇒ 确定性蓝屏」，并据此立下「绝不写 `Preload` / 绝不注册为默认 IME」。
  2026-11-18 的取证否掉了这个归因：
  - 写 `Preload` 的是平台 `ImmInstallIMEW` 内部的 `Imm32WriteImeLayout()`（ReactOS 0.4.16
    `win32ss/user/imm32/install.c`），**没有 opt-out**，我们写不写不由自己决定；
  - 登录路径的加载者是 `userinit.exe`（`SetUserSettings → UpdatePerUserSystemParameters →
    IntLoadPreloadKeyboardLayouts → LoadKeyboardLayoutW`），不是 csrss；
  - 两组对照（各 3 次启动，均用本版发布的 940,601 二进制）：**N 组**（在 `Preload` 里但非首项）3/3 活、
    **N′ 组**（首项 = 默认输入语言，走 `KLF_ACTIVATE → ImeSelect`）3/3 活。
  → 风险在「登录路径上执行可能失败的初始化」，不在「被 `Preload` 载入」。`DllMain` 零工作与
  `ImeInquire` 可拒绝两条**保留**，理由改为健壮性（对 liberNT / x64 / 别的 imm32 实现仍必要）。
- 受影响文档：`README.md`、`M0-REPORT.md`、`M1-REPORT.md`、`HANDOVER.md`（新增 §11.18）、
  `ROADMAP.md`、`PLAN.md`、`libernt/PORTABILITY-ASSESSMENT.md`、
  `PORTABILITY-UPSTREAM-64BIT-ARM64.md`（P1-D → P2-D）、`m0/vm/PRELOAD-PROBE.md`。
  全部为**事实与理由的修订**，不涉及二进制行为；`alpha0.0.2` 发布物不受影响。

### 修复

- **首次切到本 IME 是「关闭」态**（真机反馈 U1）：`AlignOpenStatus` 原先只挂在
  `ImeSetActiveContext` 上，而 ReactOS 首次切到一个布局时可能只调 `ImeSelect`，
  于是 `ImmGetOpenStatus()` 停在 `IntCreateInputContext` 设的 `FALSE`——托盘显示 `EN`，
  用户按第一下 Shift 是「打开输入法」而不是「切中英」。现在两个入口都对齐，
  仍由 `open_initialized` 保证整会话只对齐一次（否则会覆盖用户自己按过的 Shift）。
- **工具条被任务栏挡住**（真机反馈 U3）：`dock_bottom_right()` 用 `SM_CYSCREEN` 全屏高定位，
  600 高的屏上算出 `y=570`，而任务栏顶边约 572，22px 的工具条有 20px 落在任务栏之下。
  改用 `SPI_GETWORKAREA` 的工作区矩形；任务栏在侧边或自动隐藏时也随之正确。
  附带一条实测结论：**ReactOS 上 `HWND_TOPMOST` 不保证压过任务栏**（任务栏同为 topmost
  且 z 序更高），所以只能靠避让，不能靠层级。

### 工程

- `tools/check_m1.py` 新增 2 条契约断言（57 → 59）：`AlignOpenStatus` 必须同时挂在
  `ImeSelect` 与 `ImeSetActiveContext`；工具条必须用 `SPI_GETWORKAREA` 而非 `SM_CYSCREEN` 定位。
- `m0/vm/probe-n.sh` 补上文档承诺却一直没实现的 `stop` 子命令（走 HMP `quit` 优雅退出，
  不 `kill`，保证覆盖层 flush），并把 `clean` 作为 `rollback` 的别名。

---

## alpha0.0.2 — 2026-11-18

第二个公开版本。M2 验收单 **15/15 通过**；真机三轮反馈（多音节只转首字、Shift 不切中英、
候选窗跟着上屏的字往右爬、汉字字距重叠）全部修掉。

### 下载

| 文件 | 大小 | sha256 |
|---|---|---|
| `rospinyin.ime` | 940,601 B | `c9dc17c037be05e6c4af62eb8b37b6e4ae72dedbe6ced5f9e0f116c23e25feaa` |
| `rospinyin.dat` | 902,776 B | `f28b2606338431d2e7a9adc089f8f053728c2be18061bc066d8fdaba23e9b921` |
| `SHA256SUMS.txt` | 160 B | — |

> `rospinyin.ime` 由本 tag 的源码以 `ROSPINYIN_TRACE=OFF` 构建（MinGW i686，Release）。
> 真机验收用的是同源码的 `ROSPINYIN_TRACE=ON` 构建（967,775 B）——两者导出表（16 个 IMM32 接口）、
> 导入 DLL、功能路径都相同，只差一份写到 `C:\rospinyin-trace.log` 的诊断日志。

### 新增

- **`tools/coverage_report.py`**：算出 ROADMAP 里那条一直没人算的 M2 退出标准——
  **前 500 高频字首页覆盖率**。直接读 `.dat`，按引擎真实排序（`1000000 - rank`，
  同音节内 rank 升序）计算，不重新实现排序。实测 **96.8%（484/500，达标 ≥95%）**，
  但**首选率仅 46.2%**（前 100 是 83%、前 1000 首页 93.5%）——"空格即出"只对最常用的一百来字成立。
  已接进 CI 作回归门限（`--fail-under 95`）。
- **`docs/milestones/m2/M2-EXIT-GAP.md`**：M2 距离准出的逐条对照。结论是**准出成立**，
  另列 4 条记录缺口（验收截图未归档、3.9–3.11 无逐页图、版本号漂移、dat 两套数字）与 3 条已知限制。
- **`FONT-PLAN-REVIEW.md`**：两份字形方案的评估。`MINIMAL-FONT-SET-PLAN.md`（实测 100%）
  取代 `FULL-GLYPH-COVERAGE-PLAN.md`（推算 ≥99%）作为实施依据，后者的"非 BMP 退路"与
  "字形风格论证"被吸收。新增里程碑 **F 字形与字体**（F0 GDI 探针 → D-F1 风格决策 →
  F1/F2 绘制改造 → F3 字体包 → F4 过滤三态化），已进 `ROADMAP.md` / `PLAN.md`。

- **Shift 切中英**：单独按一下 Shift（不夹带其它键）在中/英之间切换；英文态下所有键归应用。
  `Shift+A` 仍是大写 A，不会切成英文（lone-Shift 锁存）。
- `uigeom` 诊断行：`comp=/cand=` 实际几何 + `anchor=` + `caret=0/1`（锚点是否退化成鼠标位置）。

### 修复

- **`zhongguo` 只剩 guo 的候选**：候选取 `syllables_.back()`（从右往左），且上屏后清空整个组合串，
  等于把前面打的丢掉。改为**左到右逐音节上屏**：候选给第一个未转换音节，选中后只吃掉首音节，
  余下（`guo`）留在组合串里继续转 → 连按空格得到「中国」。
- **组合窗被裁到第一个音节的宽度**：`CompositionWindow::update()` 量了文本、写了缓存的宽高，
  却从不 `SetWindowPos`。几何收敛到唯一出口 `place_windows()` → `UiWindow::apply_geometry()`，
  位置尺寸一起下发、无变化整条跳过；组合窗首音节黑体+黑下划线、余下音节灰体+浅灰下划线。
- **中英状态被焦点切换重置**：`AlignOpenStatus()` 从"每次激活"改成"每会话一次"。
- **候选窗跟着上屏的字往右爬**：锚点原来每次 `UiShow` 都重取插入符，上屏一个字插入符就右移。
  改为**一次组合只取一次锚点**；x 的右边界收口也从"按实测宽度"改成固定预留 300，
  公式不再含任何窗口宽度，打字和翻页都不会再改 x。
- imhost 编译缺 `-static` 导致 guest 端缺 `libgcc_s_dw2-1.dll` 起不来（工具侧，不在发布物内）。
- imhost 输入框汉字重叠（字距"过窄"）：真因是选到的字体没有中文字形、步进仍按拉丁宽度算
  （`adv≈0.5em`，字压字），不是字号问题；EDIT 也没有字间距 API。
  改为**按实测步进选字体**（`adv >= height*0.85`，候选逐个量）→ 命中 `Droid Sans Fallback`，
  `adv=17=1em`；输入框字号 19→17、label 12→14；找不到时打 `font FAILED` 而不是静默退化。
  另留兜底开关 `imhost.exe font:<face> size:<10–40>`（工具侧，不在发布物内）。

### 验收

- **M2 验收单 15/15 通过（2026-11-18）**：真机手打一轮 433 键，入口层与窗口层逐条对齐、程序注入 0 次；
  `nv/lv/lve/nve`、跨页选字、Backspace/Esc、100+ 字连打、lone-Shift 中英往返均有日志实据。
  逐项实测见 `docs/milestones/m2/M2-ACCEPTANCE.md` §3，还原方法见 `HANDOVER.md` §11.16。

---

## alpha0.0.1 — 2026-11-17

首个公开版本。M2「单字拼音引擎」在 ReactOS 0.4.16 i386 上以**真实键盘手打**（非程序注入）端到端通过。

### 可用能力

- `ImmInstallIMEW` 安装为独立布局「中文(简体) - RosPinyin」，`Alt+Shift` 可切换，托盘显示「中」图标
- 组合串输入：连续音节、音节下划线、`'` 硬分隔（`xi'an` → `[xi][an]`）
- 候选窗：每页 9 条，`-`/`,` 上一页、`=`/`.` 下一页、页码 `n/m`
- 选字上屏：空格选首选，`1`–`9` 选当前页候选，翻页后数字按当前页解释
- 编辑键：Backspace 回退组合串，Esc 取消不上屏
- `v` 键输入 ü：`nv`→女、`lv`→律、`lve`→略、`nve`→虐
- 数据表 44,355 字 / 419 音节（hanziDB MIT 主源 + Unicode Unihan 辅源，字节级可复现）；候选默认只呈现有字频的 9,898 字

### 修复

- **IME 从不被加载**（致命）：UI 服务窗口类名 `RosPinyinUIServer` 长 17 字符，被 `imm32` 的 `szUIClass[16]` 静默截断成 `RosPinyinUIServe`，随后按截断名 `GetClassInfoW` 失败 → 卸载 DLL 并置 `fLoadFlag=1`。类名收敛为 `RosPinyinUISrv`（≤15 字符，附 `static_assert` 与门禁检查）。
- **多字 / 丢字**：`co_IntProcessKeyboardMessage` 对 `WM_KEYUP` 也置 `bKeyUpDown`，而 `ImmProcessKey` 不看 transition 位、`ImeToAsciiEx` 又拿不到 lParam，导致每个键被喂两次。`ImeProcessKey` 现在对 key-up 一律返回 `FALSE`。
- **简体「谁」打不出来**：Unihan 里 U+8C01 `kMandarin` 只有 `shéi`，语料高频的 `shuí` 不在全集内被丢弃，`shui` 音节被繁体「誰」占据。`mkdat` 改为把 `kHanyuPinlu` 的音作为**次读音**保留；`CodeTable::load_dat` 增加可选回调，为次读音建别名索引（同一字可回答多个音节且不重复出字）。
- **候选窗出现空心方框**：44,355 条数据中 34,457 条是 Unihan 独有生僻字，其中 68% 在随包字体子集（`U+4E00–U+9FA5`）之外。`PinyinSession` 默认过滤无字频字（该音节过滤后为空则回退全表），可用 `set_show_rare(true)` 恢复。
- 修正 `rospinyin_res.rc` 版本资源与实际版本不符的问题，版本号统一为 `alpha0.0.1`。

### 效果对比（真实引擎 + 真实数据）

| 输入 | 修复前 | 修复后 |
|---|---|---|
| `shui` | 34 条，首选「水」，简体「谁」不存在，20 个空心框 | **7 条**：水 谁 税 睡 稅 誰 脽，简体「谁」第 2 位，0 个空心框 |
| `zhong` | 108 条 | 26 条 |
| `shi` | 340 条 | 95 条 |

### 已知限制

- 只支持**单字**上屏，没有词组与词频（M4）；`zhongguo` 目前只能逐字选
- 没有中文标点、全角/半角转换、Shift 临时英文（M3）
- 语言栏菜单项（属性 / 关于）为空（M6）
- `ImmGetOpenStatus` 在 ReactOS 上的读数异常（`-1` / `0` 混杂），Shift 切英文后的按键行为尚未验证
- 组合串窗口位置在每次 `feed` 都会重置一次（`ImmSetCompositionWindow` 调用偏多），快速输入时可能看到轻微跳动
- 无安装器，当前需手工复制 `.ime` / `.dat` 到 `C:\ReactOS\system32\` 并用 `ImmInstallIMEW` 注册
- 仅在 ReactOS 0.4.16 i386（QEMU）上验证；未在真实硬件、Windows、x64 上测试

### 回归基线

`ctest` 11/11、`tools/check_m1.py` 53/53、`xingma/`（形码产品线）零改动。

---

## 未发布（`alpha0.0.2` 候选）— 2026-11-17

M2 收口改动。**不改数据格式、不改 IMM32 ABI**，`alpha0.0.1` 的数据表可直接沿用。

### 修复

- **`ImmGetOpenStatus` 读数"异常"**：`-1` 是宿主程序的 `g_himc == NULL` 哨兵（恰等于 `TRUE`），
  `0` 是 ReactOS 建输入上下文时的出厂值（`imm32_imm.c` `pIC->fOpen = FALSE`，激活路径从不回置）。
  现在 `ImeSetActiveContext` 激活时把 OS 侧状态对齐为 `TRUE`，trace 记录 `openalign before=/after=`；
  键路由仍不依赖该值（契约闸门已加：`should_consume_key` 内不得出现 `OpenStatus`）。
- **组合串窗口被裁切**：窗口量完文本只更新了缓存宽高，从未 `SetWindowPos`，
  `zhongguo` 仍按 `zhong` 的宽度绘制。几何改为单一 owner（`place_windows()` → `apply_geometry()`）。
- **快速输入时窗口跳动**：每次引擎更新都 `InvalidateRect + ShowWindow + SetWindowPos`。
  现在只有几何真正变化才下发、只有窗口隐藏时才 `ShowWindow`、只有内容变化才重绘。
  顺带查清：`IMN_SETCOMPOSITIONWINDOW` 每键 1–3 次是 ReactOS 的 `EDIT_SetCaretPos` 发的
  （`edit.c`，仅 `__REACTOS__` 分支），不是引擎行为，IME 侧无法减少。
- **安装器只拷贝 `.ime`**：装完缺 `rospinyin.dat` → 候选窗空白。`/step1` 现在两份都拷并校验字节数；
  文件被映射（`ERROR_SHARING_VIOLATION`）时先改名 `.old` 再写，`/status` 报告两份，`/u` 两份都删。
- **扩展 A 区字符显示为方框**：随包字体子集到 `U+9FA5` 为止，`shi` 里有一个**有字频**的扩展 A 字。
  候选进分页器前按 `GetGlyphIndicesW` 过滤（按码点缓存）；探针不可用或过半被剔时整体放行，
  避免字体异常时把候选清空。

### 工程

- `tools/check_m1.py`：53 → **57** 项，新增 4 条 M2 不变量（组合窗几何 owner、重绘条件化、
  安装器两份 payload、open 状态不得作为门禁）。
- 新增 `docs/milestones/m2/M2-REPORT.md`；`docs/milestones/m2/M2-REMAINING.md` 更新为"仅剩真机验收单"。
- trace 新增 `wmove=`（真正改变窗口几何的次数）与 `wrep=`（重绘请求次数）、
  `cand-filter`（字形过滤剔除数）。

### 已知限制（未变）

- 单字上屏；无中文标点/全半角/Shift 临时英文（M3）
- 字体子集不含扩展 A 区，该区候选被过滤（不出现，而不是显示方框）
- 安装器仍是命令行工具，ReactOS 上需 `/step1`…`/step4` 分步 + 重启

### 回归基线

`ctest` 11/11、`tools/check_m1.py` 57/57、`xingma/` 零改动。

---

## 版本号约定

- `alpha0.0.x`：M2 阶段，单字可用，数据与接口可能随时调整
- `0.1.0`：M3 完成（标点、全半角、临时英文）
- `0.2.0`：M4 完成（词组与词频）
- `1.0.0`：达到 README §3 的 v0.1 Definition of Done

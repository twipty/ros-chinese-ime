# RosPinyin v0.1.2「墨」— 正式版

RosPinyin 是 ReactOS 平台的独立第三方中文输入法软件包。本文只说明下载、安装、使用与字体依赖。

相对 v0.1.0 的更新：

- **词组输入（M4）**：内嵌 CC-CEDICT 词组库（109,428 词），安装时写入 `system32\` 并做 size + SHA-256 双校验；词库损坏/截断/哈希不符时拒绝加载，不静默降级。单字输入不受词库影响。
- **整句输入（M5）**：多字拼音一次解码为整句候选，例如 `zhongwenshurufa` → 「中文输入法」；音节数 ≥ 3 且路径有词支撑时整句候选置顶，两音节输入保持原有首选行为。
- **用户自学习词库（M5）**：同一拼音串连续 3 次逐字选择后固化为整词，第 4 次输入整词首选；配置文件与词库存于独立文件、重启保留、不写注册表；损坏文件静默弃用。
- **整句开关**：`Ctrl+Shift+S` 切换，新装默认开启；与 `[快]/[全]` 字形开关（会话级）相互独立。

## 下载与校验

| 文件 | 用途 |
|---|---|
| `install-rospinyin-gui.exe` | 首选：自包含 GUI 安装器，双击安装/卸载 |
| `install-rospinyin.exe` | 诊断 CLI：`/step1..4`、`/status`、`/u`、`/fontinstall <DROID.TTF>` |
| `rospinyin.ime` / `rospinyin.dat` | 输入法主体与 v2 单字码表，必须同源同版 |
| `rospinyin-lexicon.dat` | CC-CEDICT 词组库，随安装器内嵌必装（单独提供仅作校验/离线用途） |
| `rhash.exe` / `SHA256SUMS.txt` | 校验工具与本次 tag 的实际资产哈希 |
| `LICENSE` | MIT 许可正文； NOTICE 第 1/5 条「见 LICENSE」所指文件，随包发布 |

下载后先用 `SHA256SUMS.txt` 核对资产。GUI 安装器只在 ReactOS 上放行；Windows 真机请用 CLI `/step1..4`。

**本 release 不包含字体**：文津三片字体、nightly Droid 字体包均按下方提示另行获取。

## 安装与升级

1. 运行 `install-rospinyin-gui.exe`，按提示安装；或在命令行按 `tools/install-rospinyin/README.md` 走 CLI 分步安装。
2. 安装完成后**重启系统**，用 `Alt+Shift` 切到「中文(简体) - RosPinyin」。
3. 词组库由安装器内嵌必装，无需手动放置；`/status` 会显示词库的 SHA-256 核验结果。
4. 卸载用 GUI「卸载」按钮或 `install-rospinyin.exe /u`。安装器只清理自己登记的内容，系统自带字体不会被删除；用户自学习词库与开关配置由安装器一并清理。

## 字体依赖（重要）

`[全]` 模式按码点平面使用文津明朝三片字体（P0/P2/P3）。**必须三字体齐备才能正常显示，缺少任意一个的后果不可预知。**

- 字体不在本 release 资产内，请从[文津官方发布页](https://github.com/takushun-wu/WenJinMincho/releases/tag/v2.100)自行下载并校验后安装。
- ReactOS 0.4.17-dev nightly 缺少 `DroidSansFallback.ttf`，中文会显示为 `?`。可选 Droid 字体包的制作、安装与清理见 `tools/droid-font-pack/README.md`；原版字体 SHA-256 为 `82a74d0ef369ec7979172023cfff87f04f0a617a2871c39ef6aeb0f399c5cdaf`。stable 0.4.16 无需处理。
- 字体包不入库、不随安装器或 release 分发，也不替换系统已有字体。安装后用 `install-rospinyin.exe /status` 可查看字体与注册状态。
- `Ctrl+Shift+G` 切换 `[快]/[全]`，仅当前会话有效。

## 验证状态

- 门禁：两配置 ctest 27/27、`check_m1` 120/120、`check_docs` 7/7、`check_core` 8/8、交叉编译通过。
- 实机：整句输入与用户自学习在 6081 nightly（0.4.17-dev）与 6082 stable（0.4.16）双机截图验收通过；词组输入在 6080/6081 已闭环。

## 注意事项

- GUI 安装器弹窗中的 `http://10.0.2.2:8000/...` 是 guest 测试地址，不是公网下载地址。
- 杀毒软件或 SmartScreen 误报时，先按 `SHA256SUMS.txt` 核验哈希再放行。
- 可选字体不随 release 分发，离线安装请提前准备。

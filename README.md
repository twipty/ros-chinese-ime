# RosChineseIME

ReactOS 中文输入法项目 · 单仓库双产品 · [文档地图](docs/README.md) · [项目总览](docs/projectoverall.md)

本仓库同时维护两条**独立发布**的产品线：**枇杷（pipa）** 全拼输入法与 **悬钩子（rubus）** 形码输入法。两者共用 `framework/` 的 IMM32 输入法框架，但各自拥有独立的引擎、码表、安装器、版本真值与发布通道。代码采用 MIT 许可证，数据与第三方组件授权见 `NOTICE.txt`。

## 产品一览

| | 枇杷 RosPinyin | 悬钩子 RosXingMa |
| --- | --- | --- |
| 输入方式 | 全拼（连续拼音、最长匹配回溯） | 形码（86 / 98 键，可选第三方码表包） |
| 源码目录 | `pinyin/` + 装配层 `ime/` | `xingma/`（独立顶层 CMake 工程） |
| IMM32 模块 | `rospinyin.ime` | `rosxingma.ime` |
| 自包含 GUI 安装器 | `install-rospinyin-gui.exe` | `setup-rosxingma.exe` |
| tag 前缀 | `pipa-` | `rubus-` |
| 版本真值 | `ime/version.h` | `xingma/ime/version.h` |
| 线上最新 release | `v0.1.0`（正式） | `Rubus-v0.1.0`（正式） |

## 仓库结构

| 路径 | 用途 |
| --- | --- |
| `framework/` | 共享 IMM32 框架（imfw）：引擎宿主、候选窗、工具条、Scheme 插件接口；**不含任何输入法知识** |
| `pinyin/` | 枇杷拼音引擎插件：读音归一化、拼音切分、码表读取与 Scheme 实现 |
| `ime/` | 枇杷装配层：`rospinyin.ime`、GUI/CLI 安装器、资源与版本头 |
| `xingma/` | 悬钩子完整产品线：引擎、安装器、码表工具、数据包、独立文档与构建 |
| `tools/` | 码表构建（`mkdat`、`mklex`）、发布门禁、API 推送等脚本 |
| `ico/` | 两款输入法的图标资源（ICO 与 16/24/32/48/512 PNG），规格见 [图标说明](docs/icos/README.md) |
| `docs/` | 唯一工程文档库：计划、交接、里程碑、评估与发版说明；索引见 [文档地图](docs/README.md) |
| `tests/`、`samples/`、`vendor/`、`libernt/`、`m0/` | 宿主测试、示例、第三方参考、LiberNT 移植评估、VM 测试环境 |

---

## 枇杷 RosPinyin（拼音）

ReactOS 0.4.16+（i386）上开箱即用的全拼中文输入，填补 CORE-19268 的「Chinese IME」缺口。0.4.16 i386 真机基础验收 15/15 通过，GUI 安装器在 stable + nightly 双平台完成安装/卸载验收。

**能力**：连续拼音输入、候选窗与翻页、空格/数字选字、`v` 键输入 `ü`、退格与 Esc 编辑、单独按 Shift 切换中英文、中文标点、`[快]/[全]` 字形模式，以及可选的 CC-CEDICT 词组库。词组库构建与许可见 [tools/mklex/README.md](tools/mklex/README.md)。另支持连续拼音整句输入（`zhongwenshurufa` → 「中文输入法」）与用户自学习词库：同一音节串连续 3 次逐字选择后固化为整词候选，词库与整句开关存于独立文件、重启保留。

**安装**：下载 `install-rospinyin-gui.exe` 双击安装/卸载，自包含 IME 与码表；诊断可用 `install-rospinyin.exe /step1..4`、`/status`。GUI 安装器只在 `ProductName == "ReactOS"` 时放行。手工路径为 `C:\ReactOS\system32`，放好 `rospinyin.ime` 与 `rospinyin.dat` 后重启，用 `Alt+Shift` 切到「中文(简体) - RosPinyin」。

**输入**：空格/数字选字，`=`/`.` 下一页、`-`/`,` 上一页，`v` 代替 `ü`，Backspace 回退，Esc 取消；单独按一下 `Shift` 切换中英文（`Shift+A` 仍是大写 A）；`Ctrl+Shift+G` 切换 `[快]/[全]`；`Ctrl+Shift+S` 切换整句开/关（新装默认开，与 `[快]/[全]` 字形开关相互独立）。

**字体依赖**分两类，授权与分发方式不同：

- **随包分发 —— RoseSymbol（软键盘符号）**：覆盖软键盘 25 页键面的 1168 个码点（卢恩、音标、纸牌、麻将、音乐、希腊、希伯来等），约 216 KB，由 13 个 Noto 字体合并子集化而来，以 **SIL OFL 1.1 独立授权**——不并入本项目的 MIT 授权单元，也不单独售卖。GUI 安装器会自动注册到 `%SystemRoot%\Fonts\ROSESYM.TTF` 并写 `HKLM\...\Fonts`，重启后生效；卸载只清理自己登记的那一份，不动系统已有字体。若字体缺失，软键盘标题会追加「符号字体缺失·请重新安装」提示——上屏功能不受影响，只是 exotic 键面显示空白。发行包随附 `OFL.txt` 许可全文，生成配方与逐项哈希见 [ROSE-SYMBOL-FONT.md](docs/font/ROSE-SYMBOL-FONT.md)，上游版权行见 [NOTICE.txt §6.2](NOTICE.txt)。
- **自行获取 —— 文津明朝 / Droid Sans Fallback（汉字）**：`[全]` 模式按码点平面使用文津明朝 P0/P2/P3 三片字体，**必须三片齐备**，缺少任意一个的显示后果不可预知；请从[文津官方发布页](https://github.com/takushun-wu/WenJinMincho/releases/tag/v2.100)下载并校验后安装，该字体不随安装包分发。nightly（0.4.17-dev）移除了 `DroidSansFallback.ttf`，可选字体包见 [tools/droid-font-pack/README.md](tools/droid-font-pack/README.md)；stable 0.4.16 不需要。

> 未签名安装器可能被 SmartScreen/杀软提示「未知发布者」。请用 `SHA256SUMS.txt` 核对下载文件，不要关闭杀软；详见 [alpha0.0.4 发布说明](docs/releases/pipa/alpha0.0.4.md)。

### 最新 Release

- **正式版 [v0.1.0](https://github.com/twipty/ros-chinese-ime/releases/tag/v0.1.0)**（2026-11-26，7 个资产）— [发布说明](docs/releases/pipa/v0.1.0.md)
- 预发布 [alpha0.1.1](https://github.com/twipty/ros-chinese-ime/releases/tag/alpha0.1.1)（2026-11-26，8 个资产，词组库内嵌必装）— [发布说明](docs/releases/pipa/alpha0.1.1.md)
- 历史：[alpha0.0.4](docs/releases/pipa/alpha0.0.4.md) · [alpha0.0.3](docs/releases/pipa/alpha0.0.3.md) · [alpha0.0.2](docs/releases/pipa/alpha0.0.2.md) · [全部版本](https://github.com/twipty/ros-chinese-ime/releases)


---

## 悬钩子 RosXingMa（形码）

形码家族的首个里程碑（0.1.0，2026-11-29 P3 VM 验收完成）。`xingma/` 是独立顶层 CMake 工程，可直接 `cmake -S xingma -B build-xingma` 构建，不进根构建图；整目录可删除且不牵动拼音。实施依据见 [xingma/README.md](xingma/README.md) 与 `xingma/XINGMA-PLAN.md`。

**能力**：自定义导入字形输入法码表，可选第三方 86/98 键码表包（`RosXingMa-Pack-Shape86/98`）按编译进白名单的 SHA-256 校验后导入；配套码表管理 CLI `rosxingma-table.exe`（list / import / pack install 等）与配置 GUI `rosxingma-config.exe`。可按以上示例码表包的结构自建码表。后续将推出适用于其他输入法码表转换本输入法码表包的工具。

**安装**：优先双击 `setup-rosxingma.exe`，安装包已内嵌 IME、两个 CLI 与配置 GUI。安装包先枚举同目录下的 `*.zip`，按白名单 SHA-256 校验后导入；未命中才回退发布页的固定 URL。CLI 路径见 [xingma/README.md](xingma/README.md)。

**字体**：形码线共用同一套软键盘 UI，因此 GUI 安装器同样随包注册 RoseSymbol 符号字体（约 216 KB，SIL OFL 1.1 独立授权，随附 `OFL.txt`），卸载时只清理自己登记的那一份；缺失时键面可能显示空白，但上屏功能不受影响。详见 [NOTICE.txt §6.2](NOTICE.txt) 与 [ROSE-SYMBOL-FONT.md](docs/font/ROSE-SYMBOL-FONT.md)。`[全]` 模式所需的文津明朝三片字体仍由用户自行获取，不随包分发。


### 最新 Release

- **正式版 [Rubus-v0.1.0](https://github.com/twipty/ros-chinese-ime/releases/tag/Rubus-v0.1.0)**（2026-11-29，11 个资产，首个里程碑）— [发布说明](docs/releases/rubus/rubus-v0.1.0.md)

> 该版本历史上以大写前缀 `Rubus-v0.1.0` 发布；自 2026-11-29 起形码通道统一使用小写 `rubus-`，后续 tag 形如 `rubus-v0.1.1`。

---

## 发版约定

单仓库、双产品通道，由 CI 与版本门禁强制：

| 家族 | 产品 | tag 格式 | 发布说明 |
| --- | --- | --- | --- |
| 枇杷 | RosPinyin | `pipa-<channel><X.Y.Z>` | `docs/releases/pipa/<tag>.md` |
| 悬钩子 | RosXingMa | `rubus-<channel><X.Y.Z>` | `docs/releases/rubus/<tag>.md` |

`<channel>` 取 `v`（正式）、`alpha` / `beta`（预发布）。先写发布说明并 bump 对应版本头，再打 tag；推送后由 CI 的 `release-pipa` / `release-rubus` 各自用同次构建的产物发布并回验 SHA-256。完整流程见 [HANDOVER §12](docs/handover/HANDOVER.md)。

## 构建

Windows 下以 MinGW-w64 i686 为主（避开 MSVC CRT 在 ReactOS 0.4.16 上的缺失符号）：

```bash
cmake --preset win32-mingw && cmake --build --preset win32-mingw --parallel
cmake -S xingma -B build-xingma -G Ninja && cmake --build build-xingma --parallel
```

宿主侧测试：`cmake -S . -B build-host -G Ninja -DROSPINYIN_BUILD_TESTS=ON` 后运行 `ctest --test-dir build-host`。

## 许可

MIT（见 [LICENSE](LICENSE)）；码表、字体与第三方组件的分发授权见 [NOTICE.txt](NOTICE.txt)。

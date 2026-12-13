# M4 词库部署链路 · guest 实机验收步骤（owner 操作）

> 生成：2026-11-26。本轮宿主全部完成（ctest 24/24×2、check_m1 120/120、交叉编译通过），
> 剩 AC3 实机输入验证。按分工：我不注入键鼠，以下步骤由 owner 手工执行，
> 截图回传本目录。
> **2026-12-08 口径更新**：模拟键鼠与 owner 手打等效，以下步骤可用 `guestctl.py` 执行并抓帧留痕；下文「我不注入键鼠」为当时分工的历史记录。
>
> **2026-11-26 21:00 更新（alpha0.1.1）**：`m0/share/` 里的安装器一度停留在旧 M4 构建
> （GUI `375e2fab…` / 3,441,886 B），6081 下载到的就是它——内嵌旧 IME+旧 CLI，
> 不含词库安装逻辑，故装完词组打不出来。现已从 alpha0.1.1 release 同步官方资产，
> 下方哈希表已改为发布版权威值。**装前务必先按 §1.1 核对下载文件哈希**，
> 哈希不符就别装（说明 HTTP 缓存了旧文件或下载中断）。
>
> **2026-11-27 更新（alpha0.1.2，安装器 UI 重打包）**：本轮再增安装器四项 UI（版本号 /
> 协议勾选与查看 / 升级叙述 / 完成重启选项），GUI 已重新打包部署到 `m0/share/`。
> 权威 GUI 哈希更新为 `dbd4de8f…` / 3,649,174 B；IME `87c8f3cc…` / 995,029 B 与
> dat / lex / CLI 均未变。旧 `6cb328e5…`（不含新 UI）与 `b8abfd3f…`（协议未拆分）都是
> 0.1.2 的中间构建，别再下载。**本次重打包把协议按产品拆分**：pinyin 安装器内嵌
> `NOTICE-pinyin.txt`（已删字体占位段与 xingma 段），xingma 产品用独立的
> `NOTICE-xingma.txt`；UI 上的字体依赖提示条保留不变。四项 UI 的实机步骤见 §8。

## 1. 部署产物（已就位）

- 服务根目录：`m0/share/`，guest 下载入口 `http://10.0.2.2:8000/`
- HTTP/FTP 幂等启动：`bash m0/vm/start-vm.sh start 6080`（另两台把 6080 换 6081/6082）
- 需要下载到 guest 的文件（SHA-256）：

| 文件 | 大小 | SHA-256 |
|---|---|---|
| `install-rospinyin-gui.exe` | 3,649,174 | `dbd4de8f65aa38885b3fe309012cfa380f56622a417ad89bd9447d99b8517928` |
| `install-rospinyin.exe` | 633,138 | `c070c197f0024d45022ae8c272e3dd9b9c1b51f9f36ce3700b11d983ba857a8e` |
| `rospinyin.ime` | 995,029 | `87c8f3cc32be59d6c27d3b109d9d923113c5d714325a8954319cfc00acba124e` |
| `rospinyin.dat` | 1,080,224 | `db0c7bcffc42345935a50e59c4046765b6e0766ead4e20c7be6a115785163eba` |
| `rospinyin-lexicon.dat` | 6,530,601 | `a89ec5e500c47c121687e9789fade9b8187c1ec2b69d25d5e82f1a680cfc1c6a` |

> 词库已内嵌 GUI（第 4 payload，拆 8 段 RCDATA，ID 104–111）；单独列出的
> `rospinyin-lexicon.dat` 仅供 wget+copy 诊断降级路径用，正常安装不需要单独下载。
>
> 以上为 [alpha0.1.1 release SHA256SUMS.txt](https://github.com/twipty/ros-chinese-ime/releases/download/alpha0.1.1/SHA256SUMS.txt)
> 的权威值；`m0/share/SHA256SUMS.txt` 是同一份副本。注意 GUI 内嵌的 IME/CLI 与单独上传的
> IME/CLI 来自 CI 两个不同 job（前者带词库安装逻辑、哈希不同），属已知正常差异，
> **按 GUI 装就对了**，不要用单独 IME/CLI 覆盖内嵌版本。

### 1.1 装前核对（必做，6081 词组打不出来的根因就在这里）

下载后在命令行执行（owner 手工）：

```
cd c:\test
wget http://10.0.2.2:8000/install-rospinyin-gui.exe
rhash install-rospinyin-gui.exe
```

期望第一行哈希必须是 `dbd4de8f65aa38885b3fe309012cfa380f56622a417ad89bd9447d99b8517928`、
大小 `3649174`（alpha0.1.2，含 Enter 原文上屏 + 安装器四项 UI）。若看到 `6cb328e5…` /
`3629278` 是同版本不含新 UI 的前一版，`e5854e93…` / `3506776`
是 0.1.1、`375e2fab…` / `3441886` 是更早的旧版（HTTP 缓存或下载残留），
删掉重下；哈希不符不要运行安装器。

## 2. 验收轮次

1. **6080（开发期）**：先试新 GUI，确认能装、能出词组。
2. **6081（nightly 0.4.17-dev）+ 6082（正式 0.4.16）**：milestone 成对对照，
   两台都要过；不拿 6080 充当验收证据。

## 3. GUI 安装流程（owner 手工）

1. 按 §1.1 下载并核对 `install-rospinyin-gui.exe` 哈希，不符不要装。
2. 双击运行 → 平台白名单检查（ReactOS 通过）→ 若提示「已安装，是否覆盖」选「是」
   （旧版存量安装是破坏性升级，必须覆盖；6081 已装过旧版，务必覆盖）。
   - **若出现 `stale payload : …rospinyin.ime.old exists`**：说明之前一次 step1 因 IME 被
     占用而把旧文件改名成 `.old`，本次覆盖没装完。**先重启，再重新运行一次 GUI**，
     让清理完的 step1 真正写进去。不要只重启了事。
3. 完成后按提示**重启**。
4. 重启后打开命令行，`C:\reactos\system32\install-rospinyin.exe /status`，
   期望输出含：
   - `rospinyin-lexicon.dat : present (6530601 bytes)`
   - `lexicon sha   : a89ec5e5...c1c6a (OK)`
   （若显示 `MISMATCH` 或 `MISSING`，即为失败，请截图反馈）
   截图存 `m0/vm/evidence/m4-status-6080.png`（6081/6082 换后缀）。

### 3.1 版本判据（重启后用 `/status` 自证装的是哪一版）

`/status` 第一行 `rospinyin.ime : present (<bytes>)` 的字节数可直接判版本：

| ime 字节数 | 来自 | 词库逻辑 | 结论 |
|---|---|---|---|
| 986,247 | 旧 M4 GUI（`375e2fab…`） | 内嵌 CLI 251,955 B，**无** | ❌ 装的是旧版，词组必然 missing |
| 913,849 | alpha0.1.1 单独上传的 IME | 独立 CLI 633,138 B，有 | ⚠️ 手工 CLI 路径；按 GUI 装不会出现 |
| 992,323 | alpha0.1.1 GUI 内嵌（`e5854e93…`） | 内嵌 CLI 805,820 B，有 | ⚠️ 0.1.1，无 Enter 原文上屏 |
| 995,029 | alpha0.1.2 GUI 内嵌（`dbd4de8f…`） | 内嵌 CLI 805,820 B，有 | ✅ 本轮正确，应出词组 + Enter 原文上屏 |

**只要看到 `986247`，无论下载时核对过什么，都是旧安装器在跑**；看到 `992323` 则是 0.1.1，
本轮 Enter 行为不会出现——两种都要删掉 `C:\test` 里的 `install-rospinyin-gui.exe` 重下，
哈希必须是 `dbd4de8f…`。词库行应显示 `present (6530601 bytes)` 且 `lexicon sha … (OK)`；
`MISSING` / `<unreadable>` 一律视为安装未完成。

## 4. 输入验证（AC3）

1. Alt+Shift 切到「中文(简体) - RosPinyin」，打开记事本。
2. 输入 `nihao` + 空格 → 期望首选上屏「你好」。
3. 输入 `jisuanji` + 空格 → 期望首选上屏「计算机」。
4. 截图存 `m0/vm/evidence/m4-nihao-6080.png`、`m4-jisuanji-6080.png`。
5. 另测：`[快]/[全]` 切换（Ctrl+Shift+G）仍工作、候选窗不崩。

## 5. 失败判据（出现任一即截图反馈）

- `/status` 词库显示 MISSING / MISMATCH；
- 装完输入 `nihao` 只有单字「你」「好」、无「你好」词组；
- 重启后 IME 完全不产候选（词库硬失败路径，trace 在 `C:\rospinyin-trace.log`
  若用 trace 版）；
- 安装器报错、蓝屏、或任何异常。

## 6. 负向验证（可选，验证硬失败）

在 6080 上（仅开发机）重命名 `C:\reactos\system32\rospinyin-lexicon.dat` 后重启，
期望：IME 能加载但不产任何候选（不崩溃、不退回单字）。截图后把文件改回。

## 7. Enter 原文上屏验收（alpha0.1.2 新增，6080 开发机）

> 前置：装 §1 的 0.1.2 GUI（`dbd4de8f…`），重启后用 `/status` 确认 ime 为 `995029` 字节。
> Windows-only 的 `VK_RETURN → KeyKind::Enter` 映射宿主测不到，须实机确认。

Alt+Shift 切到「中文(简体) - RosPinyin」，打开记事本，逐项操作并截图存
`m0/vm/evidence/enter-6080-<序号>.png`：

| # | 操作 | 期望判据 |
|---|---|---|
| 1 | 输入 `nihao` + Enter | 上屏原始字母 `nihao`（不是「你好」） |
| 2 | 输入 `Nihao` + Enter | 上屏 `Nihao`，首字母大写原样 |
| 3 | 输入 `xi'an` + Enter | 上屏 `xi'an`，撇号原样 |
| 4 | 输入 `nih` + Enter | 即使候选为空也上屏 `nih` |
| 5 | 上屏后接着打字 | 组合已清空，无残留字母/候选窗 |
| 6 | 空组合直接按 Enter | 透传换行，不上屏任何字母 |
| 7 | Shift 切到 EN 后按 Enter | 透传换行 |
| 8 | 上屏后再按一次 Enter | 透传换行 |

失败判据：上屏成中文候选（`你好`）、丢大小写/撇号、组合串残留、空组合或英文态被拦截
（本该换行却没换行）。出现任一即截图反馈，不必继续往下走。

## 8. 安装器四项 UI 验收（alpha0.1.2 新 GUI `dbd4de8f…`）

> 前置：从 `http://10.0.2.2:8000/` 下载新 GUI，核对 SHA-256 = `dbd4de8f…` /
> 3,649,174 B（旧 `6cb328e5…` 是不含新 UI 的前一版，别用）。建议在 6081 nightly 验；
> 我不注入键鼠，以下由 owner 操作并截图存 `m0/vm/evidence/installer-ui-<序号>.png`。

| # | 操作 | 期望判据 |
|---|---|---|
| 1 | 双击打开 GUI，看标题栏与主界面 | 标题栏含 `alpha0.1.2`；主界面顶行「版本：alpha0.1.2」；两者与 version.h 一致 |
| 2 | 打开后不做任何勾选，看「安装 RosPinyin」按钮 | 按钮为灰色/不可点击；状态栏提示「请先勾选同意许可协议后再安装」 |
| 3 | 点「查看协议」 | 弹出独立「RosPinyin 许可协议」窗口，有可滚动只读文本区与「关闭」按钮 |
| 4 | 在协议窗口滚到最底 | 能看到 NOTICE 全文末尾（NOTICE.txt 结尾），不是只显示 LICENSE |
| 5 | 关闭协议窗口，勾选「我已阅读并同意许可协议」 | 安装按钮变为可点击；状态栏提示「已同意协议，可以安装」 |
| 6 | 看主界面中段叙述区 | 有「本版更新：」段落，列出相对上一版本更新点（含 Enter 原文上屏、安装器四项 UI） |
| 7 | 点安装 → 完成弹窗点「否」 | 系统**不重启**，回到桌面（验证 No 分支） |
| 8 | 再装一次 → 完成弹窗点「是」 | 出现「即将重启」倒计时窗口，显示 10 秒倒计时与「取消重启」按钮 |
| 9 | 倒计时期间点「取消重启」 | 倒计时窗口关闭，系统**不重启**（验证取消分支） |
| 10 | 再装一次 → 完成弹窗「是」→ 不取消，等 10 秒 | 倒计时归零后系统自动重启一次（验证归零分支；会中断 guest） |

失败判据：版本不一致、未勾选安装按钮可点、协议窗口无法滚动到 NOTICE 末尾、叙述区缺失、
选否/取消后仍重启、归零后不重启。出现任一即截图反馈。

> **重启 API 注意**：本版用 `ExitWindowsEx(EWX_REBOOT|EWX_FORCE)` + 提权。按 S0 裁决，
> 若 6081/6082 实测不成功（第 10 项失败），我会改成 `shutdown /r` 单一方案并重新打包，
> 届时再复验。失败弹窗分支（AC8）在 API 失败时会显示「请手动执行 shutdown /r」。
## 9. 已知坑（2026-12-13 6082 对照实测补充）

> 本轮按判据从零走了一遍正链，踩到四条；报告见
> `m0/vm/evidence/k0-6082/REPORT.md`。装前先看本节，能省一轮重装。

### 9.1 `ImmInstallIMEW` 在 IME 已加载时必失败（错误码 3）

覆盖安装时弹「输入法注册失败，请确认以管理员权限运行…错误码：3」。
定位：`tools/install-rospinyin/install.cpp:358` 的 `ImmInstallIMEW()` 要
`LoadLibrary` 目标 `.ime` 读 IME 信息，而该文件正被运行中的输入法映射。

**注意：文件层面其实已经成功**（旧件改名 `.old`、新件已写入），只有注册失败；
**单纯重启无效**，因为登录后 IME 立刻重新加载。

有效流程（6082 实测通过）：

1. 控制台切**英文态**，把 `HKCU\Keyboard Layout\Preload` 全部改成 `00000409`：
   `reg add "HKCU\Keyboard Layout\Preload" /v 1 /t REG_SZ /d 00000409 /f`（2、3 同）
2. 重启 —— 托盘只剩 `EN`，IME 不加载、文件不被映射
3. 再跑 GUI → 勾选 → 安装 → 覆盖「是」→ 成功
4. 安装器会把 `E0210804` 写回 Preload 末尾；把该项设为**第 1 项**（另加一条
   `00000409` 作英文）后重启 → 玫瑰标工具条出现，IME 生效

### 9.2 装前查 `Preload` 有无重复项

2026-12-13 实测该盘为 `1=E0210804 / 2=E0210804 / 3=E0200804`（同值重复）。
是否直接导致 9.1 未隔离验证，但清成单一项后一次通过。**建议安装器对 Preload 去重。**

### 9.3 别手动跑 CLI 的 `/step1`

在只有 `install-rospinyin.exe` 的目录里跑 `/step1`，CLI 会报
`rospinyin.dat is missing next to this exe`，**但仍写 IME**，结果是
`system32\rospinyin.ime` 变成 **917,979 B**（非发布件的 1,183,205 B）。
清理残留走 GUI，或先把 IME/dat/lexicon 下到 CLI 同目录再跑。
补救：`wget .../ROSPINYIN.IME` → `copy /y` 回 system32 → 复跑 `/status` 确认字节数。

### 9.4 中文态下控制台吞 `\`

IME 在中文态时 `cd c:\test` 实际只到 `cd c:TEST`（报 `Bad command or filename - TEST`），
`c:\reactos\system32\...` 同样失败。**在控制台敲带路径的命令前先切英文态**（工具条第 1 个图标）。

## 10. P10 文津字体包集成（2026-12-13 新增，6081 nightly）

> 目的：验 `/fontinstall <目录>` 三件套全有或全无、`/status` 两行三态、`/u` 按平面清理。
> 全部键鼠操作由 owner 执行；助手只备文件、写步骤、抓只读帧。
> 文件已在 HTTP 共享里：`http://10.0.2.2:8000/fonts/wenjin-v2.100/`（P0/P2/P3 + LICENSE.md + SHA256SUMS.txt）。

### 10.1 备料（宿主侧，助手已做）

- `./start-vm.sh share start` → `:8000` 指向 `m0/share/`
- `m0/share/fonts/wenjin-v2.100/` 下三个 ttf 齐备
- `m0/share/install-rospinyin.exe` == 本轮新构建（765,671 B）

### 10.2 guest 步骤（owner 手工）

1. **先切英文态**（工具条第 1 个图标）—— 否则 §9.4 的吞反斜杠会让下面每条路径都失败。
2. 建目录并取件（一行一条，敲完按 Enter，别让上一行残留拼接）：

   ```
   md c:\wj
   cd c:\wj
   wget http://10.0.2.2:8000/fonts/wenjin-v2.100/WenJinMinchoP0-Regular.ttf
   wget http://10.0.2.2:8000/fonts/wenjin-v2.100/WenJinMinchoP2-Regular.ttf
   wget http://10.0.2.2:8000/fonts/wenjin-v2.100/WenJinMinchoP3-Regular.ttf
   wget http://10.0.2.2:8000/install-rospinyin.exe
   ```

3. **装前基线**（判据 4 的对照）：

   ```
   install-rospinyin.exe /status
   ```

   期望：`wenjin font   : MISSING (扩展区字形可能显示 ? 方框)`、
   `wenjin font reg: 0/3 (missing P0, P2, P3)`，并有一行提示 `/fontinstall`。
   顺手记下 `droid font` 两行原值（判据「不误删」的对照）。

4. **装包**：

   ```
   install-rospinyin.exe /fontinstall c:\wj
   ```

   期望：三条 `[fontinstall] WenJin P0/P2/P3 copied (… B)`、一条
   `installed WenJin font pack 3/3; reboot …`，退出码 0。

5. **重启**，再 `/status`：`wenjin font   : present 3/3 (P0, P2, P3) — RosPinyin 字体包`、
   `wenjin font reg: 3/3`，无提示行。

6. **渲染判据**：记事本切 `[全]` 模式，打一个扩展区字，与装包前同字截图对照（装前应为方框）。**两张都留**。

7. **卸载**：

   ```
   install-rospinyin.exe /u
   ```

   期望：`[uninstall] WenJin P0/P2/P3 removed` 三条；`droid font` 行不变（不误删）。
   再重启 → `/status` 回 `MISSING`，三件不复活。

### 10.3 只验半件（可选，验「全有或全无」）

把 `c:\wj` 里删掉一个 ttf（例如 P3）后重跑第 4 步：

期望：`[error] WenJin P3 not found: c:\wj\WenJinMinchoP3-Regular.ttf`、退出码 4，
且 `%SystemRoot%\Fonts` 里 **P0/P2 也没写进去**（`/status` 仍 `MISSING`）。
这一条是本轮唯一的「不可逆污染」防线，值得单独跑一次。

### 10.4 已知坑补充

- `%SystemRoot%\Fonts` 里字体很多时 `dir` 会滚屏，用 `dir c:\reactos\fonts\WenJin*` 精确查。
- 装完不重启，`[全]` 模式仍可能方框 —— GDI 在启动时枚举族，**重启是判据的一部分**。
- 若 `/status` 显示 `present 3/3` 但 `reg` 缺项，说明文件落了值没落（权限/键不存在），
  重跑 `/fontinstall` 即可，不需要手动改注册表。

### 10.5 2026-12-13 实跑补记（6081，助手注入键鼠，10/10 通过）

- **本盘没有 `wget`**。`tools.iso` 挂在 D:（卷标 `ROSPINYIN_TOOLS`），先
  `copy d:\wget.exe c:\wj\` 再下载；`c:\wj` 在 PATH 之外，但当前目录可直接执行 `wget`。
- ⚠️ **D: 里的 `INSTALL-ROSPINYIN.EXE` 是 751,816 B 旧件**（2026-12-12 刻盘），
  不要拿它验收；被测 CLI 一律从 `http://10.0.2.2:8000/install-rospinyin.exe` 取（765,671 B）。
- 判据 6/7 的取证路径不必走 IME `[全]`：`notepad glyph.txt` → `Alt+O` → `Font…`，
  选 `WenJin Mincho Plane 0/2/3` 即可。族名在列表**末尾**，列表不响应 `End`/字母跳转，
  只能点右侧滚动条下箭头（约 22 格）；点中条目后列表会轻微滚动，**二次定位要按新截图**。
  选中后 `Script` 会从 `Vietnamese/Arabic` 自动变 `CHINESE_GB2312`，这是族被识别为中文的旁证。
- 退出码判定用 `if errorlevel N`（`>=`语义），要钉死 4 就同时跑 `if errorlevel 5`（应不打印）与
  `if errorlevel 4`（应打印）；`echo %errorlevel%` 取到的是**上一条**命令的码，别用在同一行。
- ⚠️ **`/u` 是整机卸载**：会连 `rospinyin.ime/dat/lexicon` 一起删（`/status` 变 `MISSING`、
  `recorded HKL (none)`）。若还要保留 IME，`/u` 之后必须
  `/step1`→重启→`/step2`→重启→`/step3`→`/step4` 重装（`ImmInstallIMEW` 需文件未被映射）。
- 半件负向（§10.3）实测：改名而不是删除（`ren ...P3... P3.bak`）更安全，验完可原样改回。

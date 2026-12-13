# 第 19 轮 DEF-012 · 6081 nightly 实机取证（S5b）

- 日期：2026-12-13 23:20 – 00:0x
- 环境：6081 nightly，`ReactOS 0.4.17-dev-1420-g60a3898`（Build 20261128），800×600，QMP `127.0.0.1:6620`
- owner 授权：本轮由助手注入键鼠（2026-12-13「授权你通过模拟键鼠操作测试和验收」）
- 判据（S1 §4.3）：`q` / 反引号 / `1` 各取按下 / 抬起两帧，键面槽位框内逐像素可测差异；再验英文态按 `q` 也亮
- **结论：判据未通过。但不是「高亮没画」，是「软键盘开着时，物理按键根本进不到 IME」。** 内核调试日志里有跨线程 `SendMessage` 卡死超时，宿主窗口线程被挂住（只画一半 + 键全不响应，关掉键盘也不恢复）
- 暂停点（2026-12-14 00:05）：owner 要求先保存进度并推送远端，**§7 的 A/B 归属判定尚未执行**。续做入口见 `.devloop/rounds/第19轮-DEF012软键盘按下态/S2-实现.md` §8.3；续做第一步必须先重启 guest（宿主线程仍挂死）

## 1. 部署（成功，有证据）

| 项 | 值 |
|---|---|
| 装前 | `ime present (1183205)` / `HKL=E0220804` / `wenjin font 3/3`、`reg 3/3` |
| release 新件 | `rospinyin.ime` **1,186,507 B** / `3827671a…`（首次打包那一版） |
| 插桩件 | `rospinyin-trace.ime` **1,222,978 B**（`win32-trace` 预设，含 `softkeypress` trace 行） |
| 落盘 | `c:\wj` → `wget http://10.0.2.2:8000/…` → `install-rospinyin.exe /step1` → `copied` 三条 + 尺寸校验 → `shutdown /r /t 0` |
| 重启后 | 桌面起、托盘玫瑰图标、工具条 7 图标在右下 `x=645..790, y≈548` |

`/step1` 的旧件处理（本轮实测）：`old file kept as C:\ReactOS\system32\rospinyin.ime.old; the running IME still uses it until reboot` —— 文件被映射时改名让位，重启后新件生效。

## 2. 取证关键帧

目录 `steps/`，下列是判据相关帧（其余为过程帧）：

| 帧 | 内容 |
|---|---|
| `41-base.png` / `42-q-down.png` / `43-q-up.png` | 记事本聚焦 + 软键盘打开，`q` 基准/按下/抬起 |
| `57/58/59-*` | 控制台聚焦 + 软键盘打开，同样的三帧（第二组重复） |
| `91-base` / `92-q-down` / `93-q-up` | 第三组重复 |
| `94–96` | **关掉软键盘后**再按 `q` 的对照 |
| `45-trace-log` / `54-trace-tail` / `65-trace2` | guest 内读 `C:\rospinyin-trace.log` |

逐像素结果（差分阈值 ΣRGB > 8）：

| 组 | 键面区域 `(14,256)-(634,541)` | 全屏 |
|---|---|---|
| 41 → 42（q 按下） | **0 px** | 19 px（只有记事本光标，x=211） |
| 41 → 43（q 抬起） | **0 px** | 19 px（同上，光标闪） |
| 57 → 58 | **0 px** | **0 px** |
| 91 → 92 | **0 px** | **0 px** |
| 95/96（键盘已关） | — | **0 px**（键仍然没到应用） |

`gray192` 统计（`GRAY_BRUSH` 填充的特征色）：六帧全部恒为 20,939 px，即**没有任何键被涂灰**。

## 3. 插桩结论（正面证据）

`C:\rospinyin-trace.log`（trace 版 IME）在按 Enter 打开 Read Me 那一下留下：

```
[07:46:58.175 +137520ms] p=496 t=508  processkey vk=0x10 shift-up lone=0 open=1 -> 0
[07:46:58.400 +137745ms] p=496 t=508  softkeypress vk=0x0d down=1 hidden -> ignore
[07:46:58.400 +137745ms] p=496 t=508  processkey vk=0x0d state=1 open=1 pf=0x1c -> 1
[07:46:58.400 +137745ms] p=496 t=508  toascii vk=0x0d
[07:46:58.415 +137760ms] p=496 t=508  softkeypress vk=0x0d down=0 hidden -> ignore
[07:46:58.415 +137760ms] p=496 t=508  processkey vk=0x0d up -> 0
```

四条事实由此钉死：

1. **转发在二进制里、且在跑**（`softkeypress` 行存在）；
2. **同线程**（同一 `p=496 t=508`）；
3. **顺序正确**：`softkeypress` 排在 `processkey` **之前**，也就是 S1 要求的「在 Shift / key-up 早返回之前」在实机上成立；`shift-up` 也进了 `ImeProcessKey`（第一行）；
4. **它看到的软键盘是 hidden**：`hidden -> ignore`。即处理这一下按键的 HIMC，与「屏幕上那个已经打开的软键盘」不是同一个会话上下文 —— 这正是我一直在换工具条、换窗口试图对齐的东西。

而 `del c:\rospinyin-trace.log` 之后，我在「软键盘打开」状态下按的每一个键都**没有产生任何一行 trace**：`processkey` 都不再出现。

## 4. 断点：宿主线程被挂住（内核日志）

`m0/vm/logs/rosdbg-6081.log`（串口，内核调试输出）在同期刷出成片：

```
err:(win32ss/user/imm32/keymsg.c:349) pIC was NULL
err:(win32ss/user/imm32/imm.c:895) No default IME window
err:(win32ss/user/ntuser/ime.c:870) err: Invalid HWND 00000000
err:(win32ss/user/ntuser/msgqueue.c:1213) err: MsqSendMessage (blocked) timed out 1 Status 102
err:(win32ss/user/ntuser/msgqueue.c:1213) err: MsqSendMessage (blocked) timed out 1 Status 102
```

对应到屏幕：**软键盘一打开，宿主窗口（记事本）就不再收键、也不再重绘**（`97-start-check.png` 里正文被开始菜单擦掉一半且不回补），关掉软键盘也不恢复；shell 本身还活着（开始菜单能点、`Esc` 能关）。这不是「高亮算错」，是宿主 UI 线程卡在跨线程 `SendMessage` 上。

`pIC was NULL` / `No default IME window` 是 imm32 在拿不到输入上下文 / 找不到 IME 默认窗口时的报错（本 IME 从不创建 IME 窗口，`NotifyIME` 恒 FALSE），看量级属于「每个键都试一遍」。

## 5. 本轮顺带坐实的三个环境事实

1. **控制台不跑我们的 IME**：`del` 之后在 cmd 里敲 `echo D`、`echo E`、`type …`，trace 一行没有 —— 所以控制台既不能当被测应用，也不能当「按键是否到达」的探针。
2. **工具条整条拖拽 + 合成鼠标 = 工具条被拖走**：P18 脚本「截图前把指针归位 (760,40)」会把点完图标的工具条拖到 (760,40)。本轮已改为截图不移动指针（`p19_step.py` 头注释写明原因）。
3. **设置对话框关掉后工具条不再回来**：点齿轮 → 取消 → 工具条消失，之后按键也不重建（`85-settled.png` / `86-after-c.png`）。独立于本轮缺陷，记一笔。

## 6. 尚未排除 / 待下轮定位

- 挂住的直接触发者：`show()` 里的 `UpdateWindow()`（同步首绘）？软键盘首绘的 GDI 路径？还是 imm32 在 `WM_IME_*` 通知上的同步等待？内核日志指向「跨线程 SendMessage 超时」，但**发送方**还没定位。
- 是否 nightly 专有：6082 stable 未测（本盘 v0.2.1 旧 IME，要重新部署 + 重启）。候选窗不画候选字（第 18 轮发现）也是 nightly 专有，两者可能是同一族渲染/IMM 回归。
- 与本轮改动的关系：本轮新增的是 `UiSoftKeyPress()` —— **纯函数调用，不发任何消息**；挂死发生在「一个键都还没按」的开键盘时刻。但这条只能算「证据不指向本轮代码」，不能算排除，需要一次 A/B（旧 IME + 同样的开键盘动作）来定。

## 7. 建议下一步

1. **先做 A/B**：把 `rospinyin-183205.ime`（旧件仍在 `c:\wj`）装回去，重复「开软键盘 → 按 q」——若同样挂死，则与本轮无关，立独立缺陷（DEF-013 候选：nightly 上软键盘挂住宿主 UI 线程）。
2. 若确认是本轮引入，插桩点前移到 `show()` 前后，二分到具体 GDI / imm32 调用。
3. 判据（三键逐像素）等挂死解决后重跑；`p19_step.py` 的 `down/up` 与「截图不移动指针」已就绪。

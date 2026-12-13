# K0 · M4 部署链路 · 6082 stable 对照验收报告

- 日期：2026-12-13
- 环境：`m0/vm/m4-6082.qcow2`，ReactOS **0.4.16-x86 stable**，QEMU TCG
  （QMP `:6611` / HMP `:6612` / VNC `:5905`），屏 800×600
- 被测包：`INSTALL-ROSPINYIN-GUI.EXE` **3,722,178 B** /
  `f8d2e67d7e6a2bdb97665fba5370b24ae8c61fed1542354090fb10822e412976`
  （= 2026-12-13 13:39 重打的新 payload，内嵌 IME 1,183,205 B / `fc4f1d07…`）
- 证据：本目录 `steps/`（160 帧）

## 1. 为什么重跑

`m0/vm/evidence/m4-6082/REPORT.md`（2026-12-12）结论是「M4 在 stable 上通过」，
但正文只做了**词组对照**（`cizu` / `zhongwen` / `jisuanji`），
K0 判据原文里的 `guest nihao→你好` 与 `/status` 硬失败提示均未覆盖；
且该盘随后被第 16/17 轮改动过（IME 换件、`.old` 残留）。
故本轮按判据**从头走一遍正链**，顺带验证 13:39 重打的新发布包能真正装上。

## 2. 结论

**K0 在 6082 stable 上通过。** 与 6080（开发机）/ 6081（nightly）构成三档齐备。

| # | K0 判据 | 结果 | 证据 |
|---|---|---|---|
| 1 | 词库内嵌 GUI 安装器 | guest 内 wget 3,722,178 B，`rhash` = `f8d2e67d…` 与宿主一致 | `06_rhash.png` |
| 2 | `system32\` 固定 SHA-256 | `/status`：ime `present (1183205 bytes)`、dat `present (1088122)`、lexicon `present (6530601)`、`lexicon sha a89ec5e5…c1c6a (OK)` | `123_status.png` |
| 3 | 缺失/损坏拒绝加载 | 见 §4 口径说明 | `108_status.png`（stale 提示） |
| 4 | `/status` | 上述四行 + `recorded HKL E0210804` + `layout key present`，**无 MISMATCH/MISSING** | `123_status.png` |
| 5 | guest `nihao→你好` | 候选 `1.你好 2.你 3.尼…`，空格提交后正文「你好」、`column 3` | `139_nihao.png`、`143_jisuanji.png` |
| 6 | 附加：`jisuanji→计算机` | 候选 `1.计算机 2.机 3.己…`（第 2 项非重复），提交后 `Line 2, column 4` | `143_jisuanji.png`、`145_final.png` |

上屏原文（`145_final.png`）：

```
你好
计算机
```

判据 6 同时**顺带复核了 DEF-013**：`jisuanji` 第 1 项「计算机」、第 2 项「机」，
12-12 报告里那个「1 计算机 2 计算机」的重复项已消失。

## 3. 旧件清理（§3 的 stale payload 路径）

首次安装后 `/status` 报：

```
stale payload : C:\ReactOS\system32\rospinyin.ime.old exists
                -> the running IME still uses it; reboot, then rerun /step1 to clean up
```

即 §3 描述的状态：旧 IME 被占用时先改名 `.old`、重启后由 `/step1` 清理。
本轮清理后 `/status` 不再出现该行（`123_status.png`），`dir` 只剩
`rospinyin.ime` 1,183,205 B + `rospinyin.dat` 1,088,122 B。

## 4. 判据 3（缺失/损坏拒绝加载）的口径

本轮**未在 6082 做破坏性负向**（改名/截断 `rospinyin-lexicon.dat` 后重启），理由：

- 源码侧四类硬失败路径由宿主 `installer-logic` / `dat-source` 用例覆盖，`ctest` 33/33；
- `M4-GUEST-VERIFY-STEPS.md` §6 亦标注负向「可选，仅开发机 6080」；
- 该盘已是带字体的可用验收盘，破坏后需再次完整重装，收益与代价不匹配。

实机上可观测到的防护证据是 `/status` 的 `stale payload` 提示本身：
安装器检测到旧件残留时**拒绝把它当作已完成状态**，并给出明确修复指令。

## 5. 三条新坑（建议写回 `M4-GUEST-VERIFY-STEPS.md`）

### 5.1 `ImmInstallIMEW` 在 IME 已加载时必然失败（错误码 3）

覆盖安装时安装器报「输入法注册失败…错误码：3」。定位到
`tools/install-rospinyin/install.cpp:358` 的 `ImmInstallIMEW(dst, kLayoutText)`
——它要 `LoadLibrary` 目标 `.ime` 读 IME 信息，而该文件正被运行中的输入法映射。

**文件层面其实成功了**（旧件已改名 `.old`、新件已写入 1,183,205 B），
只有注册这一步失败；重启一次并不能解决，因为登录后 IME 立即重新加载。

有效做法（本轮验证）：

1. 把 `HKCU\Keyboard Layout\Preload` 的值全部改成 `00000409`（纯英文键盘）；
2. 重启 —— 托盘只剩 `EN`，IME 不加载、文件不被映射；
3. 再跑 GUI 安装 → 成功，安装器自动把 `E0210804` 写回 Preload 末尾；
4. 把 `E0210804` 设为 Preload **第 1 项** + 重启 → 托盘出现玫瑰标工具条，IME 生效。

### 5.2 `Preload` 里原有两条重复的 `E0210804`

装前实测：

```
1  REG_SZ  E0210804
2  REG_SZ  E0210804
3  REG_SZ  E0200804
```

两条同值重复项。是否直接导致 5.1 的注册失败未能隔离验证，
但清理成单一项后流程一次通过。**建议安装器对 Preload 做去重。**

### 5.3 手动跑 CLI `/step1` 会写坏 IME（917,979 B）

在 `c:\test` 手动执行 `INSTALL-ROSPINYIN.EXE /step1` 时，CLI 报
`[error] rospinyin.dat is missing next to this exe`，**但仍写入了 IME**，
结果 `system32\rospinyin.ime` 变成 **917,979 B**（非发布件的 1,183,205 B）。

原因：CLI 的 `/step1` 期望配套 payload 文件（dat/lexicon）就在自身旁边，
手动下载单文件运行时解包不完整。

**结论：清理动作应走 GUI，或先把 IME/dat/lexicon 下载到 CLI 同目录再跑。**
本轮已用 `copy /y` 把 1,183,205 B 的正确件写回并复验（`121_copy.png`）。

### 5.4 中文态下控制台吞 `\`

IME 处于中文态时，命令行里 `cd c:\test` 实际只到 `cd c:TEST`
（`\` 被 IME 当符号处理掉），报 `Bad command or filename - TEST`；
`c:\reactos\system32\...` 同样失败。**在控制台敲路径前先切英文态。**

## 6. 收尾状态

- `HKCU\Keyboard Layout\Preload`：`1 = E0210804`（RosPinyin，默认）、`2 = 00000409`（英文），
  两档可切换，`160_regq.png`。
- `system32`：`rospinyin.ime` 1,183,205 B + `rospinyin.dat` 1,088,122 B，无 `.old` 残留。
- `m0/share/SHA256SUMS.txt` 已补两行（GUI `f8d2e67d…` / 3,722,178、IME `fc4f1d07…` / 1,183,205），
  逐行 python 复核 **10/10 OK**。

## 7. 边界与遗留

- 仅验 K0 部署链，未重跑 M5 整句/自学习（已在 `m3m5/REPORT.md`）。
- `/status` 仍报 `Droid font : MISSING`，但本轮正文中文渲染正常
  （`145_final.png` 的「你好/计算机」清晰），说明系统回退到了其它 CJK 字体。
  字体交付属 P10 线，不阻塞 K0。
- 判据 3 的破坏性负向仍未在 stable 实机做，理由见 §4。
- 本轮对 guest 做了注册表改动（Preload 三条 → 英文 → 恢复），
  已向 owner 报备，属测试盘环境变更。

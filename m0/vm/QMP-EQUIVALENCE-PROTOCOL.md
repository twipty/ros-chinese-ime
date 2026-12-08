# QMP 注入 vs owner 手操：等效性验证协议 v0.1

> **现行口径（owner 2026-12-08 确认）**：模拟键鼠（`guestctl.py` / QMP 注入）与 owner 手打**等效**，注入结果可直接作为实机验收证据；A/B 手操基线与 L2 字节级对照不再是验收前置。6080/6081/6082 三台适用，6084 需 owner 单独授权。
>
> 以下为 2026-12-06 原始协议与实测记录，按历史保留；其「注入≠手操、A/B 未闭环」的目标已被上述等效裁定取代，本协议不再作为验收门禁。

---

## 阶段一实测结论（2026-12-06，6080 开发机，QMP :6611）

owner 授权范围：**仅 6080 开发机可注入**；6081/6082 验收机不碰。
以下均为实机结果，非推测。

### 已确认可注入（修复后）

| 项目 | 结果 | 证据 |
|---|---|---|
| 坐标映射 | ✅ 精确 | 注入 (40,400)→光标落点 x[39,58] y[400,...]；**屏幕实际 800×600，不是文档写的 640×480** |
| 双击打开窗口 | ✅ 成功 | 双击 (34,485) 打开 Command Prompt（图标中心经图像分析定位） |
| 普通字符 a-z 0-9 | ✅ | `abc`、`echo ...123` 全部正确 |
| 带 Shift 符号全套 | ✅ | `!/@#$%^&*()`、`_ + \| ~ : " < > ?`、`[ ] { } ; ' , . / \` 三行全部正确 |
| 斜杠 `/`、`?`、反斜杠 `\` | ✅ | 单独探针 + 全符号串均正确 |
| 反斜杠专项（二次确认） | ✅ | 清屏后实测：`C:\Windows\System32\drivers`、`\`、Windows 路径 echo 写文件（含 5 个连续反斜杠）全部正确，无报错。`\|`(shift+backslash) 被 cmd 正确识别为管道符 |

### 实测踩到并已修复的两个坑

1. **qcode 名字错误**：`grave` 不被 QEMU 11.1.3 接受，正确名字是 `grave_accent`。
   错误时 `type_text('~')` 抛 `Parameter 'data' does not accept value 'grave'`。
2. **Shift 提前量不足**：0ms / 12ms 时 `shift+minus`（即 `_`）被 guest 吞掉；
   **150ms 稳定输出 `_`**。`qmp.py` 的 `key()` 已改为错峰发送 `stagger_ms=150`。

> 这两个坑正是 owner 所说「斜杠、带 shift 的符号输入有问题」的实机复现与解法。
> 结论：**问题在注入工具的实现（qcode 名字 + 时序），不是 ReactOS 不能接收正确输入。**
> 用修正后的 `qmp.py`，带 Shift 符号与斜杠均可正确注入。

### 尚未完成（需 owner 参与）

- **A 组手操基线**：owner 通过 noVNC 手操同一检查点序列，助手只读抓图。
- **L2 字节级对照**：guest 内 `C:\sym-out.txt` 需经 FTP 取回后与注入侧逐字节比对。
- **等效性最终判定**：A/B 两组都就位后才能下结论。

> **2026-12-08 更新**：上述三项不再作为验收前置——owner 已确认模拟键鼠与手打等效，A/B 对照不再是门禁；本节保留为当时的实验计划记录。

---

## 1. 为什么不能假设"注入 = 手操"

项目里已经有一个真实的反例。`vnc_key.py` 第 38–42 行记录：

> ReactOS 0.4.16 的 QEMU keysym→PS/2 扫描码表不能可靠地为标点施加 Shift；
> 发送 keysym `0x3A`（`:`）到 guest 变成 `/`，`0x5F`（`_`）直接丢失。

也就是说，**同一段文字，不同的注入通道，guest 里可能打出不同的字符**。
这类差异正是本协议要抓的东西。

风险清单（逐项验证，不可跳过）：

| 编号 | 风险 | 来源 | 验证方式 |
|---|---|---|---|
| R1 | 键位映射错误（Shift+标点丢失/错字） | `vnc_key.py` 实测记录 | 输入固定字符串，逐字节比对 guest 输出 |
| R2 | 坐标映射错误（绝对坐标 vs 屏幕像素） | QMP abs 用 0–32767，屏幕 640×480 | 注入移动到已知点，截图测光标落点 |
| R3 | 设备接管时序（PS/2 → HID Tablet 有窗口期） | 本次探测实测 | 加入"tablet current=true"前置条件 |
| R4 | 组合键释放顺序（先松修饰键会改变字符） | QEMU qcode 语义 | 检查 `qmp.py` 逆序释放，并用组合键实测 |
| R5 | 注入过快导致 guest 轮询漏采 | TCG + ReactOS 低速 | 加 delay，重复 N 次看是否有丢字 |

---

## 2. 本次只读探测的实机证据（已完成）

在 6080 开发机、独立 QMP 端口 6611 上实测，**未注入任何键鼠**：

| 项目 | 结果 |
|---|---|
| QEMU 版本 | 11.1.3 |
| QMP 握手 | 成功，`qmp_capabilities` 返回 `oob` |
| `query-mice`（启动早期） | PS/2 Mouse `current=true`；HID Tablet `absolute=true` 但未接管 |
| `query-mice`（桌面就绪后） | **HID Tablet `current=true, absolute=true`** ← 自动切换 |
| `screendump format=png` | 成功，640×480 RGB，26 KB（启动屏）→ 434 KB（桌面） |
| 桌面状态 | ReactOS 0.4.16 x86，命令行图标位于 (40, 400) 附近 |

**结论 R3**：验证脚本必须等 `query-mice` 中 HID Tablet 成为 `current`，再做坐标注入；
否则事件打到 PS/2 相对鼠标上，坐标全是错的。

---

## 3. "没有区别"的分层判据

| 层 | 判据 | 客观度 |
|---|---|---|
| L0 线级 | QEMU 输入层对所有来源（VNC RFB / QMP / USB）统一走 `qemu_input_event_send()`，guest 收到的是同一种 HID 事件 | 代码事实，非实验 |
| L1 结果级 | 同一初始状态、同一动作序列 → 截图逐像素比对（屏蔽时钟/光标易变区）差异 < 0.5% | 高 |
| L2 内容级 | guest 输出文件字节完全一致（记事本另存为 C:\equiv-out.txt，经 FTP 取回） | **最高，首选** |
| L3 内部状态级 | `C:\rospinyin-trace.log` 去掉时间戳/pid/tid 后逐行一致（需 ROSPINYIN_TRACE 构建） | 高 |
| L4 稳定性 | 同一动作重复 5 次，L2 判据每次都通过 | 高 |

**通过标准**：L2 + L4 必须过；L1 作为辅助证据；L3 仅在 trace 构建可用时启用。
只靠肉眼看截图"差不多"不算通过。

---

## 4. 对照实验设计

### 4.1 装置

- 用 6080 **开发机**（不动 6081/6082 验收机）。
- 实验前把当前已就绪的 qcow2 复制成基线：
  `cp reactos.qcow2 equiv-baseline.qcow2`（需先关机以保证一致性）。
- 每一轮从基线复制出独立 qcow2，用**完全相同的 QEMU 参数**启动，仅 QMP 端口不同。
  这样两轮初始状态逐字节一致，排除状态漂移。

### 4.2 检查点脚本（A 组 owner 手操 / B 组 QMP 注入，动作完全一致）

| 检查点 | 动作 | 抓取 |
|---|---|---|
| C0 | 桌面基线，不做任何操作 | 截图 |
| C1 | 双击左下角 Command Prompt 图标 ≈ (40, 400) | 截图 |
| C2 | 输入 `echo ROS-EQUIV-TEST` + Enter | 截图 |
| C3 | 输入 `notepad` + Enter | 截图 |
| C4 | 记事本中输入固定串 `The quick brown fox : _ ! 123` | 截图 |
| C5 | 另存为 `C:\equiv-out.txt`，经 FTP 取回 | 文件 |

C4 故意包含 `:`、`_`、`!` —— 正是 `vnc_key.py` 记录过会出错的字符。

### 4.3 对比

```bash
# 像素级
python -c "
from PIL import Image, ImageChops
a=Image.open('run-A/C4.png').convert('RGB')
b=Image.open('run-B/C4.png').convert('RGB')
d=ImageChops.difference(a,b)
print('diff bbox:', d.getbbox())
"
# 内容级（金标准）
cmp run-A/equiv-out.txt run-B/equiv-out.txt && echo 'L2 PASS: byte-identical'
```

截图需屏蔽任务栏时钟（右下角约 x≥540,y≥460）与鼠标光标周围区域。

---

## 5. 审批闸门（项目纪律）

**现行规则（owner 2026-12-08 确认）**：6080/6081/6082 三台的 guest 内键鼠可由助手用 `guestctl.py` / QMP 注入，结果与 owner 手打等效，可直接计入验收证据，不再要求 A/B 手操基线或 L2 字节级对照作为前置。注入方式（fast/human）与 profile 须留痕，截图/抓帧照常归档。6084 LiberNT 仍需 owner 单独授权。

历史规则（2026-12-06，已失效，原文保留）：

> 项目规则：guest 内所有键鼠由 owner 手工执行，助手不做注入。
> 因此本协议分两段，**任一段都需 owner 明确授权**：
>
> - **A 组（手操基线）**：由 owner 通过 noVNC 执行，助手仅用 QMP 只读 `screendump` 抓图。
> - **B 组（注入侧）**：需 owner 单独批准后才可在 6080 开发机执行；
>   工具已强制 `--inject` 显式开关，未加开关的注入会被拒绝。
> - 6081 / 6082 验收机**不做任何注入**。

---

## 6. 工具

`m0/vm/qmp.py`（新增，默认只读）：

```bash
python qmp.py --port 6611 greeting          # QMP 版本
python qmp.py --port 6611 mice              # 确认 HID Tablet current=true
python qmp.py --port 6611 status            # VM 状态
python qmp.py --port 6611 shot out.png      # PNG 截图（PPM 兜底）
python qmp.py --port 6611 raw query-vnc     # 任意只读 QMP 命令

# 以下需 --inject + owner 批准
python qmp.py --port 6611 --inject type "nihao"
python qmp.py --port 6611 --inject click 40 400 640 480
```

注意：`qmp.py` 当前不在 `.gitignore` 内，会显示为未跟踪文件；是否入库由 owner 决定。

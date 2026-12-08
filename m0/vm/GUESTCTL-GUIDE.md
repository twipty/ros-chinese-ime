# guestctl.py — guest 键鼠注入与自动化测试指南

> 本文是 `m0/vm/guestctl.py` 的使用说明，并登记「键鼠注入纪律」的方向性变更。
> 变更授权：owner 2026-12-07 明确「三台全放开」——6080/6081/6082 均允许 agent 注入键鼠，
> 注入操作可作为验收证据；优先解决注入可靠性（Shift 丢字 / 坐标不准 / 只支持 6080）。
> **2026-12-08 再更新**：owner 确认模拟键鼠与手打**等效**，注入结果直接计入实机验收，不再要求手操 A/B 对照；6084 仍不在授权内。

## 1. 为什么有这个工具

历史上 agent **不注入键鼠**，guest 内一切操作由 owner 手工执行，agent 只写步骤、只读抓帧。
原因是「注入路径 ≠ 真人路径」：早期注入曾丢 Shift、连 `/` 合并，且 `screendump` 抓帧不能替代操作过程截图。
owner 2026-12-07 决定放开三台注入以加快测试，并把三个可靠性根因一次性修掉：

| 历史坑 | 旧脚本表现 | guestctl 修复 |
|---|---|---|
| 只支持 6080 | `vnc_key.py` 硬编码 5901；`vm-doubleclick.py` 硬编码 `monitor.sock` | `--profile 6080/6081/6082` 自动选 VNC 端口 + HMP socket |
| Shift 丢字 | 发标点 keysym 被 QEMU 错误映射（`:`→`/`、`_` 丢弃） | 所有上档字符显式「按住 Shift + 敲基键」，含大写字母 |
| 坐标不准 | `vm-doubleclick.py` 写死 800×600 | 屏幕尺寸从 VNC ServerInit 的 width/height 读取，按比例换算到 usb-tablet 绝对坐标 |

`vnc_key.py` / `vm-doubleclick.py` 已改为兼容 shim，内部转发到 guestctl，旧 CLI 仍可用，
并新增 `--profile`；两套逻辑不再分叉。

## 2. 三台 profile（不可互换）

| profile | 磁盘 | VNC | HMP socket | 角色 |
|---|---|---|---|---|
| `6080` | `reactos.qcow2` | 5901 | `monitor.sock` | 开发期探索与失败复现 |
| `6081` | `reactos-nightly.qcow2` | 5902 | `monitor-6081.sock` | 里程碑验收（nightly） |
| `6082` | `reactos-stable.qcow2` | 5903 | `monitor-6082.sock` | 里程碑验收（stable） |

里程碑结论仍只认 **6081 + 6082 成对**，不一致时分别记录，不取平均、不挑一个。

## 3. 前置条件

VM 必须先起来（脚本用 `run_in_background` 或 `systemd-run --user` 代跑，否则会被沙箱收割）：

```bash
bash m0/vm/start-vm.sh 6080 start          # 6081/6082 换号
python3 m0/vm/guestctl.py --profile 6080 status   # 应显示 VNC: OK  HMP: OK
```

键盘走 VNC RFB KeyEvent（只发事件，不读 framebuffer，绕开 ServerInit bpp=0 老坑）；
鼠标与抓帧走 HMP unix socket。两者都必通。

## 4. CLI 用法

统一入口：`python3 m0/vm/guestctl.py --profile <号> <op> ...`

| 操作 | 示例 | 说明 |
|---|---|---|
| 状态 | `guestctl.py --profile 6081 status` | 查 VNC/HMP 是否就绪 |
| 组合键 | `guestctl.py --profile 6080 key ctrl+c` | 修饰键按下→敲主键→逆序松开 |
| 文本 | `guestctl.py --profile 6080 text "nihao"` | 输入后回车；加 `--no-enter` 只输入 |
| 鼠标移动 | `guestctl.py --profile 6080 move 100 200` | 坐标为 VNC 屏幕像素 |
| 单击/双击/右键 | `guestctl.py ... click 100 200` / `dblclick` / `rclick` | 坐标自适应屏幕尺寸 |
| 拖动 | `guestctl.py --profile 6080 drag 100 200 300 400` | 10 个中间步，首尾按键成对 |
| 抓帧 | `guestctl.py --profile 6080 shot /tmp/a.ppm` | HMP screendump；ppm 可 `ffmpeg -i a.ppm a.png` 转 PNG |
| 脚本 | `guestctl.py --profile 6080 script steps.json` | 多步骤按序执行，见 §5 |
| 自测 | `guestctl.py selftest` | mock 协议层 21 项，不依赖真机 |

全局选项：`--human`（按键用真人节奏，适合输入法节奏相关复现）、
`--verify-shot PATH`（每步后自动抓帧到同一路径，便于前后对比；`script` 为每步各抓一次）。

> 中文输入：text 只接受 ASCII；中文通过输入拼音字母让 guest 内输入法转换，
> 例如 `guestctl.py --profile 6080 text "nihao"` 后看候选窗、再敲空格上屏。

## 5. 步骤脚本格式（JSON）

```json
{
  "steps": [
    {"op": "text",  "value": "nihao", "enter": false},
    {"op": "key",   "value": "space"},
    {"op": "shot",  "path": "/tmp/candidate.ppm"},
    {"op": "click", "x": 100, "y": 200},
    {"op": "dblclick", "x": 300, "y": 400},
    {"op": "rclick",   "x": 500, "y": 600},
    {"op": "drag",  "x1": 10, "y1": 20, "x2": 300, "y2": 400, "steps": 10},
    {"op": "sleep", "seconds": 1.5}
  ]
}
```

支持的 `op`：`text` / `key` / `move` / `click` / `dblclick` / `rclick` / `drag` / `shot` / `sleep`。
未知 `op` 会中止并报步骤号。

## 6. 验证与回归

两套测试都不依赖真机，改动注入逻辑后必须重跑：

```bash
cd m0/vm
python3 guestctl.py selftest          # 21/21：profile 映射、Shift 映射、坐标、报文格式
python3 guestctl_e2e_test.py          # 9/9：mock VNC+HMP 服务端，端到端闭环
```

`selftest` 覆盖历史坑的回归断言：`A` = Shift+a、`':'` = Shift+`;`、`'_'` = Shift+`-`、
组合键 `ctrl+c`、1024×768 中点坐标换算、握手报文格式。
`guestctl_e2e_test.py` 真实起临时 RFB/HMP 服务端走完整 CLI，验证 text/key/click/dblclick/drag/shot/script 全链路。

真机验证：起 VM 后用 `guestctl.py --profile <号> --verify-shot /tmp/verify.ppm text "nihao"`，
对比抓帧与预期；里程碑按 COMPATIBILITY-TEST-PLAN 的矩阵在 6081/6082 成对做。

## 7. 纪律变更记录（与旧文档的关系）

- **旧纪律**：`COMPATIBILITY-TEST-PLAN.md` §2.2、`PRELOAD-PROBE.md`、`probe-n.sh`、`start-vm.sh`、HANDOVER 多处写「禁止注入、真人手打」。
- **新纪律（2026-12-07）**：三台全放开，注入可作验收证据；本文件与 `COMPATIBILITY-TEST-PLAN.md` §2.2 为准。
- **等效口径（2026-12-08）**：模拟键鼠与 owner 手打等效，注入结果直接计入实机验收，不再要求手操 A/B 对照；`QMP-EQUIVALENCE-PROTOCOL.md` 保留为历史实验记录，其 §5 已按本口径标注。6084 仍不在授权内。
- 历史文档中「注入路径≠真人路径」的**技术理由仍然成立**，只是现在由 guestctl 的可靠性修复来消解，
  而非靠禁止注入规避；涉及输入法按键节奏的用例，用 `--human` 复现。
- 注入必须留痕：注入操作记入测试矩阵时标注入方式（fast/human）与 profile；截图/抓帧照常归档。

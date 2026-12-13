# P17 · 6082 实机取证（第 16/17 轮判据 9 + P2 实机）

- 日期：2026-12-13 13:14–13:24
- 环境：`m0/vm/m4-6082.qcow2`，ReactOS 0.4.16 stable，QMP `:6611`（owner 2026-12-13 授权注入）
- 部署方式（**不经安装器**，只换 IME 二进制）：
  ```
  wget http://10.0.2.2:8000/ROSPINYIN-P17.IME -O C:\P17.IME   -> done: 1183205 bytes
  cd c:\reactos\system32
  ren rospinyin.ime rospinyin.old          -> 1 file renamed
  copy c:\p17.ime rospinyin.ime            -> 1 file(s) copied
  dir rospinyin.ime                        -> 1,183,205 bytes
  ```
  随后 `system_reset`。旧件留 `rospinyin.old`（回滚：改名回来再重启）。
- 输入法状态：Preload 中文置首（第 16 轮已设），开机即「拼·开」。工具条按钮：点击第 1 枚切中/英、
  第 2 枚切全/半角（QMP 单击即可，不依赖 Shift 注入）。

## 判据逐条

| 判据 | 证据 | 结果 |
|---|---|---|
| DEF-014：`women` 候选 1 = 我们 | `12_women2.png`（候选 1.我们 2.我 3.握…9.挝，共 99 条） | ✅ |
| DEF-014：`yige` 候选 1 = 一个 | `13_yige.png` + `13_cand_zoom.png`（1.一个 2.一哥 3.一…） | ✅ |
| DEF-014：`shenme` 候选 1 = 什么 | `14_shenme.png` + `14_zoom.png`（1.什么 2.什 3.身…） | ✅ |
| DEF-013：`jisuanji` 不再重复 | `15_jisuanji.png` + `15_zoom.png`（1.计算机 2.机 3.己…共 29 条；旧版为 1/2 双「计算机」） | ✅ |
| 上屏：三个轻声词都提交成功 | 正文第 2/3/4 行各 2 个字符（`13/14` 状态栏 `Line 3, column 3`；候选提交后列号 +2） | ✅ |
| P2：中文态 + 全角，`123` 三键 | `19_digits_only.png`（三个等宽方框 + 状态栏 `column 4`） | ✅（全角码点；见下「字体」注） |
| P2：再按空格 `/` `.` | `20_digits_space_syms.png` + `20_zoom.png`（六个等宽方框） | ✅ |
| P2 对照：同一三键在半角态 | `27_halfwidth_ab.png` + `27_zoom.png`（同一行：6 个方框后接**清晰可读的 ASCII `123`**） | ✅ |
| 工具条状态与开关一致 | `16_width_on.png` + `16_tray_zoom.png`（第 2 枚由月牙变满圆） | ✅ |

## 注：本盘记事本无 CJK 字形（与代码无关）

`我们/一个/什么/计算机` 在记事本里显示为方框，而候选窗（自绘、自带字体）完整可读。
同一文档里 ASCII 正常渲染 —— 因此「方框」恰是「非 ASCII 码点已上屏」的旁证；方框与
`27` 中可读的 `123` 并排，就是全角/半角两种码点的 A/B 对照。字体缺失对本盘是既有状态
（DEF-011 清理后未重装 RoseSymbol/Droid），属字体打包线（F 里程碑）范围，不计入本轮判据。

## 复现命令（QMP）

```bash
python qmp.py --port 6611 --inject click 657 552 800 600 left   # 中/英
python qmp.py --port 6611 --inject click 680 552 800 600 left   # 全/半角
python qmp.py --port 6611 --inject type "women"
python qmp.py --port 6611 --inject key spc
```

## 未取到的证据（如实记录）

- 逐字节校验（计划把正文存盘后 FTP 回传）：另存为对话框里按键注入持续掉字（`p17` 只剩 `17`），
  两轮均未稳定存成文件，故放弃该路径，未得到字节级 dump。判据 9 以候选窗 + 列号 + A/B 对照为准。
- `DEF-012`（软键盘按下态）本轮未修，未复验。

# P3 应用轴（6082 stable 0.4.16，2026-12-16）

## B2 写字板 RichEdit — C1（能输入，候选窗跟随未取证）

- 干净重启后开 wordpad（`Document - wordpad`，RichEdit 控件可见），alt+shift 激活 IME，
  `zhongwen`+空格：正文区像素变化 + OCR 碎片出现 CJK 字形（`B2-6082-zhongwen.png`）。
- RichEdit 接受了组合串并提交中文——**上屏链路通**。
- 候选窗是否跟随插入点未逐帧取证（本轮以提交成功为主证据）→ 按 C1 记，
  不夸大成 C0。写字板 IME 消息路径（`WM_IME_COMPOSITION` 等）在 ReactOS 为机制性缺口
  （组合串自绘），应用内联预编辑不可用属已知平台行为。

## B5 cmd 控制台 — C0（能输入）

- 干净重启后开 cmd，alt+shift 激活 IME，`nihao`+空格+Enter：
  - 打字前后控制台像素变化 6,188（组合串 + 提交 + 回显行）；
  - 控制台区 OCR 碎片出现真实 CJK 字形（「快」「井」等），非 ASCII 回显；
  - 证据 `B5-6082-console-nihao.png`。
- 结论：**conime.exe 通路在本构建可用**，cmd 内中文输入成立（CORE-18923 相关的
  「Console IME 框架」在本 0.4.16 构建已具备实测通路）。

## B3 文件对话框 / B4 组合框 — 待 6081 轮次补（本轮 6082 窗口时间不足）

## B6 三方应用（旧版 Firefox）— 进行中（owner 12-16 拍板允许下载）

## 交互坑登记（续）

- wordpad/记事本打开后，cmd 窗口若已开则抢焦点；受控顺序＝重启 → 开目标应用 →
  立即打字 → 再开 cmd 做保存/上传。
- console OCR：白字黑底需 invert + 3x；碎片化 CJK 亦算字形存在的佐证。

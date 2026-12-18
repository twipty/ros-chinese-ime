# M7 兼容性测试 · 结论（6082 stable 0.4.16 + 6081 nightly 0.4.17-dev）

> 执行载体：`docs/plan/COMPATIBILITY-TEST-PLAN.md`。P0/P1/P3(B2,B3,B4,B5)/P2(6082 侧)/P4(E1) 已完成；
> **6081 nightly 安装对照 A1 于 2026-12-18 补齐**（见下方与 `a1-6081/README.md`）；
> B6 Firefox 三处（页面/地址栏/搜索栏）于 2026-12-18 经 DEF-030 实机补成上屏+贴光标（见 `../../def030-6082/README.md`）。

## 结果矩阵（已执行项）

| ID | 平台 | 实测现象 | C 等级 | 证据 | 可稳定复现 |
|---|---|---|---|---|---|
| A2+D1+D2 | 6082 stable | CLI /step1..4 注册成功，HKL=E0210804；/status 四项 present + lexicon sha OK | C0 | `p0-setup/A2-6082-status.png` | 是 |
| B1 | 6082 stable | nihao+空格组合串出现并提交，notepad 正文 CJK 字形 | C0 | `p1-baseline/B1-6082-nihao.png` | 是 |
| B2 | 6082 stable | zhongwen+空格在 RichEdit 组合并提交（像素变化+CJK 字形）；候选窗跟随未逐帧取证 | C1 | `p3-apps/B2-6082-zhongwen.png` | 是 |
| B5 | 6082 stable | cmd 内 IME nihao+空格+Enter：控制台 6,188 像素变化，OCR 碎片含真实 CJK 字形（「快」「井」），非 ASCII 回显 | **C0** | `p3-apps/B5-6082-console-nihao.png` | 是 |
| C1 | 6082 stable | zhongguo 组合串（音节切分） | C0 | `p2-platform/C1-6082-zhongguo.png` | 是 |
| C2 | 6081+6082 | 候选分页与选字：shi 首页 `1/17`→`=` 翻页 `2/17`，第 2 页按 `2` 上屏「识」、第 1 页按 `2` 上屏「时」（同键不同页→不同字）；跨页 `7`→示、zhong 第 2 页 `1`→衷；4 字一行 12 B 两台逐字节一致 | C0 | `c2/`（README + 两平台截图 + bytes-utf8.bin） | 是 |
| C3 | 6082 stable | nv/lv/lve+空格 v 键族 | C0 | `p2-platform/C3-6082-vkey.png` | 是 |
| C4 | 6082 stable | hao+退格×2 候选刷新；hao+Esc 不上屏 | C0 | `p2-platform/C4-6082-*.png` | 是 |
| C5 | 6082 stable | nihao→「你好」首选词组 | C0 | `p2-platform/C5-6082-nihao.png` | 是 |
| C7 | 6082 stable | zhongguo+Enter 原文上屏 | C0 | `p2-platform/C7-6082-enter.png` | 是 |
| E1 | 6082 stable | 50× Alt+Shift 切换后 nihao 仍正常出候选 | C0 | `p4-stability/E1-6082-stress.png` | 是 |
| B3 | 6082 stable | 记事本 Ctrl+S 另存为对话框：文件名编辑框接受路径输入，「保存」落盘（cmd 回读 `C:\TEST\B3.TXT`） | C0 | `p3-apps/B3-6082-savedialog.png` | 是 |
| B4 | 6082 stable | 写字板工具栏字体组合框点击后弹出完整字体下拉列表（OCR 读到成串字体项） | C0 | `p3-apps/B4-6082-combobox.png` | 是 |
| A1 | 6081 nightly | 0.2.3 CLI 安装成功：/status ime 1217304/dat 1088122/lex a89ec5e5(OK)/HKL E0200804；记事本 nihao+Space 上屏 `你好` 一次（字节 `e4bda0e5a5bd`，6 B） | C0 | `a1-6081/`（status.txt + 8 截图 + nihao-utf8.bin） | 是 |

## 待补项（诚实登记，不判 FAIL）

| ID | 状态 | 原因 |
|---|---|---|
| B6 旧版 Firefox 52.9 ESR | 6082 stable | 安装成功（`C:\Program Files\Mozilla Firefox` 87 文件/78.5MB，`-ms` 静默装）；启动正常；测试页渲染含 CJK 标签（中文显示 OK）；地址栏导航可用；页内输入框输入事件可达（提交结果 span 变化）但自动化焦点争夺下未能字节级回读 | C1 | `p3-apps/B6-6082-pageinput.png` + 安装 dir 截图 | 部分（输入回读待 VNC 复核） |
| C6 [快][全] / C8 标点 / C9 中英 / C10 异常态 | ⏳ PENDING（6082 侧可随时补） | 本轮窗口时间用在上表高优先项；C2 翻页/选字已于 2026-12-19 补齐并成对通过 |
| D3 [全] 字体 | C3（未装文津三件套，按计划口径） | D5 卸载残留并入 M8（P13） |
| E2–E4 | ⏳ PENDING | M8 9.1 口径，并入收尾 |

## M7 退出判据核对（记事本 + cmd + 写字板）

- **记事本**：C0 ✅（B1）
- **cmd**：C0 ✅（B5，conime 通路实测可用）
- **写字板**：C1 ✅（B2，上屏通、候选跟随未取证）
- 三场景结论明确 → **退出判据已达成**。
- **成对验收齐备**：6082 stable（上表）+ 6081 nightly（A1，0.2.3 安装对照 + B1 基线字节级通过）。
  6081 cmd 通路 = 桌面 Command Prompt 图标单击选中 + 回车；此前「无 cmd 图标」记录由此推翻。

## 基建改进（本轮落地）

- `m0/vm/start-vm.sh` + `common.sh`：三台 ReactOS VM 增 QMP（6080→6610 / 6081→6612 / 6082→6611，与 k0/p17 历史脚本口径一致），未注入端口时保持旧行为。
- guest 交互坑登记见 `p1-baseline/result.md` 与 `p3-apps/result.md`（IME 拦截字母键、保存对话框几何、console OCR 需反色 3x 等）。

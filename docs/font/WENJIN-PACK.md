# F-T4 可选字体包：文津宋体 v2.100 三件套

> 本页是 P10 的交付依据：**包体怎么来、里面是什么、凭什么可信、授权允许什么、不允许什么**。
> 包体本身不入库（57 MB 二进制），一切从固定输入重建。

## 1. 它解决什么

引擎能给出 dat 里 44,683 个码点的候选，但**能不能画出来是另一件事**：

- ReactOS 0.4.16 自带的 Droid Sans Fallback 只到 BMP，扩展 B 以后全是方框；
- 候选过滤器（`show_rare` 分级）在渲染不了时**直接丢弃**，用户看到的是"打不出来"；
- 连**基本区常用字**在记事本里都会显示成方框 —— P4/P12 取证时实测（`m0/vm/evidence/p4p12/steps/340-notepad-cjk-tofu.png`）。
  这说明"候选能显示"与"正文能显示"是两条独立的链，字体覆盖验收要分开做。

文津三件套按平面拆分，合起来覆盖整个 Unicode 汉字集。

## 2. 固定输入（可复现的唯一真相）

| 项 | 值 |
|---|---|
| 上游 | `https://github.com/takushun-wu/WenJinMincho`，tag `v2.100` |
| 资产 | `WenJinMincho-TTF.7z`，**23,646,320 B** |
| 资产 sha256 | `22ab30a4d175f9aa0da3cc4303fedb666081c9f6bdbce267b8d9572f94231f49` |
| 授权文本 | 仓库根 `LICENSE.md`，**5,356 B**，sha256 `3f47d592920dbb67d90e2b248b26295703b3892cfeec465f1814fd71b2e902ef` |

> 哈希与文档早先记录的 `22ab30a4…` 前缀一致（`docs/font/MINIMAL-FONT-SET-PLAN.md:56`），
> 本次是**完整 64 位**首次落盘。

**传输注意**：本机可通 `api.github.com`，但 `github.com` 与 `raw.githubusercontent.com`
均被重置（网页 000 / 连接 10054）。所以脚本走 REST API：资产按 id 取、授权文本按 base64 取。
传输通道不影响可信度 —— **钉死的是 sha256，镜像给错字节会直接失败**。

## 3. 包内三个文件（实测，非推算）

| 文件 | 字节 | sha256（前 16 位） | GDI 族名 |
|---|---:|---|---|
| `WenJinMinchoP0-Regular.ttf` | 21,796,408 | `2128e910bb0b3350…` | `WenJin Mincho Plane 0` |
| `WenJinMinchoP2-Regular.ttf` | 29,163,328 | `62d6cde53928e610…` | `WenJin Mincho Plane 2` |
| `WenJinMinchoP3-Regular.ttf` | 6,050,252 | `1a782d99ba924eb5…` | `WenJin Mincho Plane 3` |
| **合计** | **57,009,988**（≈57.1 MB） | — | — |

cmap 与覆盖（`fontTools` 读 `cmap` 表 + `tools/coverage_report.read_dat` 读本仓 `rospinyin.dat`）：

| 文件 | cmap 码点 | 覆盖 dat |
|---|---:|---:|
| P0 | 31,529 | 26,920 |
| P2 | 61,650 | 16,617 |
| P3 | 13,558 | 1,379 |
| **并集** | **105,831** | **44,683 / 44,683 = 100%** |

族名与 `docs/font/GLYPH-PROBE-GUEST-STEPS.md` 记录逐字一致，说明 guest 侧选面逻辑
（`pick_plane_for_codepoint` / `plane_face_name`）不需要改。

## 4. 重建与打包

```bash
python3 tools/fonts/fetch_wenjin.py              # 取包 → 校验 → 解压 → 取授权 → 打 zip
python3 tools/fonts/fetch_wenjin.py --check-only # 只校验磁盘上现有文件
```

产出：

- `m0/share/fonts/wenjin-v2.100/*.ttf`（**扁平**，去掉压缩包里的 `ttf/` 前缀，guest 与安装器只面对一层目录）
- `m0/share/fonts/wenjin-v2.100/LICENSE.md`（上游原文，未做任何改写）
- `m0/downloads/wenjin-font-pack-v2.100.zip`，**32,436,111 B**（压缩后），内含
  `README.txt`（安装/卸载/授权说明）+ `LICENSE.md` + `SHA256SUMS.txt`

`SHA256SUMS.txt` 由脚本按钉死值生成，包内四个条目全部可 `sha256sum -c` 通过（已实测）。

## 5. 授权：允许什么、不允许什么

SIL OFL 1.1，含 **Reserved Font Name**：`WenJin Mincho` / 文津宋体 / 文津宋體 / 文津明朝 / 문진(文津) 명조，
以及上游继承的 Adobe `Source`。

| 动作 | 允许？ | 说明 |
|---|---|---|
| 原样随包分发（本包做的） | ✅ | 附 OFL 全文 + 版权行即可，不单独售卖 |
| 子集化（像 RoseSymbol 那样只留 1168 个键面） | ⚠️ 需改名 | 子集 = Modified Version，**必须去掉保留字体名**，也就是变成另一个字体名，不能叫文津 |
| 改名后分发 | ✅ | 与上一条同义，但要自己承担字形/度量差异 |
| 并入本项目 MIT 授权单元 | ❌ | 字体始终独立授权，代码的 MIT 不因包含字体字节而改变 |

因此本包是**未修改再分发**（unmodified redistribution），与 RoseSymbol（自建子集 + 改名）走的是两条不同的合规路径。
不要为了省 57 MB 去子集化 —— 那会让"文津"这个名字失去授权基础。

## 6. 安装与卸载（2026-12-13 已集成）

**方式一：安装器一次装齐（推荐，P10 第 18 轮落地）**

```
install-rospinyin.exe /fontinstall <解包目录>
```

- 目录里必须同时有 `WenJinMinchoP0-Regular.ttf`、`P2`、`P3` 三个文件；
- **全有或全无**：三个都过「可读 + 精确尺寸 + 全量 SHA-256」才开始写；缺一件或哈希不符，
  退出码 4，**一个文件都不落盘**，并指名缺的是哪个平面；
- 装完 `/status` 报 `wenjin font : present 3/3 (P0, P2, P3) — RosPinyin 字体包` 与 `wenjin font reg: 3/3`；
- 卸载 `/u` 时按平面位图逐件清理（`WenJinFontOwned` 低 3 位），**只删安装器自己装的那几件**；
  用户自装的平面保留文件与注册值，并打印 `left untouched`。

**方式二：手工（无安装器时的退路，见包内 `README.txt`）**
1. 三个 `.ttf` 复制进 `%SystemRoot%\Fonts`（或逐个右键 → 安装）；
2. **重启**（GDI 在启动时枚举字体族）；
3. 卸载：删掉这三个文件后重启，**只删自己装的那三个**。

> 判定口径：`/status` 的 `wenjin font` 行看**文件在不在**，`wenjin font reg` 行看**HKLM Fonts 值在不在**。
> 两行分开是因为「文件在但值缺」是 ReactOS 上的真实故障态（字体只对本次会话生效），
> 合并成一行会把这个 case 藏起来。手工装法若没写注册值，会看到 `present 3/3` 但 `reg` 少项 —— 重跑
> `/fontinstall` 即可，不需要手动改注册表。

**为什么不做 `DROID.TTF` 那样的单文件通道**：Droid 补的是 ReactOS UI 替换用的那个族（0.4.17-dev 删掉了它），
规则是「绝不覆盖系统已有字体」；文津补的是扩展区字形覆盖，规则是「永远装自己这三件」。
两条通道两种纪律，所以是两张表（`droid_font.hpp` / `wenjin_font.hpp`），不是一个枚举。

> **实机结论（2026-12-13，6081 nightly 0.4.17-dev build 20261128，10/10 判据通过）**：
> 装前三态 `MISSING / 0‥3`，装后 `present 3/3` + `reg: 3/3`，重启后不变；三件落在
> `%SystemRoot%\Fonts` 合计 57,009,988 B；GDI 列表出现三个族名，`Font:` 读全名时 `Script` 自动切
> `CHINESE_GB2312`；选 Plane 0 时 `你好世界`/`㐀㐁` 出字形而 Plane2/3 仍方框，选 Plane 2 时
> `𠀀𠀁` 出字形而 Plane3 仍方框（逐平面分工成立）；`/u` 后 `File not found` + `reg: 0/3`，
> `RoseSymbol` 与 `Droid font` 均 `left untouched`，重启后族名从列表消失；缺 P3 时
> `[error] WenJin P3 not found`、退出码 **恰为 4**、`Fonts` 目录零落盘。
> 取证：`m0/vm/evidence/p18-6081/REPORT.md`。
> 注意：`/u` 是**整机卸载**，会把 RosPinyin 本体（IME/dat/lexicon）一并卸掉。

## 7. 与主发行包的关系

**不随主发行包分发**（`NOTICE.txt` §6.1、`PLAN.md` 12.4.2 的既定纪律）：
57 MB 会让安装器从 3.7 MB 涨到 60 MB，而多数用户并不需要扩展区字形。
主包只保留提示：全字形模式需要额外字体。

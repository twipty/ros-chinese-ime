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

## 6. 安装与卸载（当前状态）

用户侧（手工，见包内 `README.txt`）：

1. 三个 `.ttf` 复制进 `%SystemRoot%\Fonts`（或逐个右键 → 安装）；
2. **重启**（GDI 在启动时枚举字体族）；
3. 卸载：删掉这三个文件后重启，**只删自己装的那三个**。

**安装器侧尚未集成**（P10 未完的那一半）：现有 `/fontinstall` 只认单个 `DROID.TTF`
（`tools/install-rospinyin/droid_font.hpp` 的 `kDroidFontExpectedSize` 一文件一校验）。
要让 `/status` 报三态（Missing / System / Owned）、`/u` 对称清理，需要把那张单文件表
扩成"字体族 → 文件列表"，并新增 `WenJinFontState`。这是代码改动，需 guest 复验，
不在"包体制作"范围内。

## 7. 与主发行包的关系

**不随主发行包分发**（`NOTICE.txt` §6.1、`PLAN.md` 12.4.2 的既定纪律）：
57 MB 会让安装器从 3.7 MB 涨到 60 MB，而多数用户并不需要扩展区字形。
主包只保留提示：全字形模式需要额外字体。

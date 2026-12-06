# rose-im 双输入法 UI 图标规格（工具条 / 软键盘 · 2026-12-01 调整版）

> 依据：`ros-pinyin/docs/plan/UI-ICON-REQUIREMENTS.md` + owner 本轮调整。
> 品牌：`rose-im-brand/COLOR-SPEC.md` 主色 + `ros-pinyin/ico/*-512.png` 原始徽章。
> 本轮**覆盖**需求 §1.1 基线：`Open` 开态用反色 SVG 重绘位图、`Glyph` 用文字、
> `Settings` 与 `Keyboard` 用预栅格化位图；其余仍按 GDI 图元绘制。

## 1. 产品色变量

| 产品 | 激活色 | RGB | 空闲/英文态 | 主图标源 |
| --- | --- | --- | --- | --- |
| RosePinyin | `#B80259` | 184, 2, 89 | `#989898` | `ico/pinyin-512.png` 白色负形 → `svg/pinyin-inverted.svg` |
| RoseXingma | `#7C17DF` | 124, 23, 223 | `#989898` | `ico/xingma-512.png` 白色负形 → `svg/xingma-inverted.svg` |

两款共用几何，只替换激活色变量；辅助色：墨色 `#383838`（大写 A）、`#464646`
（软键盘标题栏常态）、白 `#FFFFFF`、条底 `LTGRAY #C0C0C0`、标题栏中性灰 `#E8E8E8`。

## 2. 工具条七枚图标（18×18，步距 20，条宽 148）

| 序 | 枚举 | 默认/主态 | 另一态 | 语义 |
| --- | --- | --- | --- | --- |
| 1 | `Open` | **512 反色 SVG 重绘主图标**：主体主题色，周边留白 | 大写 `A`（墨色） | 中文开 / 英文关 |
| 2 | `Width` | **新月（半角，主题色，默认）** | 满月（全角，主题色） | 字符宽度，只改 ASCII |
| 3 | `Punctuation` **新增** | 中文「。」空心圈 +「，」水滴（主题色） | 英文「,」水滴 +「.」实心点（灰） | 标点字形，与全半角独立 |
| 4 | `Glyph` | 「快」**预栅格位图**（主题色，16×16 墨迹） | 「全」**预栅格位图**（主题色，16×16 墨迹） | 字形可见性，靠文字区分 |
| 5 | `Sentence` | 三行线主题色，第三行短 | 三行线灰，**第三行同长** | 整句开关，只靠颜色区分 |
| 6 | `Settings` | `⚙` **预栅格位图**（主题色） | 同左 | 纯动作，不表示状态 |
| 7 | `Keyboard` | `⌨` **预栅格位图**：常态主题色 | **按下＝反色**（主题色底 + 白色键盘） | 软键盘显示 / 隐藏 |

默认状态据此修正：`fullwidth = false`（半角），`english_punctuation = false`（中文标点）。

几何（相对 18×18 盒左上角）：

| 图标 | 图元 |
| --- | --- |
| Open | 从 `ico/*-512.png` 按白色度阈值 128 提取负形，用 `potrace -a 1.0 -O 0.2` 追踪为 SVG，viewBox 收紧到图形边界、填充改主题色；`rsvg-convert` 栅格化为 16×16 后居中落入 18×18 白底图标盒。关态居中大写 `A`，14 pt Bold，`#383838` |
| Width | 满月 `Ellipse(3,2,15,16)`；新月再叠白色 `Ellipse(6,1,18,13)` 挖出月牙 |
| Punctuation | 中文圈 `Ellipse(2,8,8,14)` 白填充 + 主题色 2 px 描边；水滴 `Ellipse(11,2,15,6)` + 三角 `(13,5)(10,11)(15,9)`；英文态水滴缩至 0.8 倍置左、实心点 `Ellipse(10,10,14,14)` 置右 |
| Glyph | 2026-12-06 起由 **photocraft 文字工具**重新渲染：`快` 16 pt、`全` 17 pt（Noto Sans CJK SC，主题色），在 18×18 盒内居中为 16×16 墨迹、四边各留 1 px，与其余图标视觉大小统一；运行时直接取位图，不再查字体 |
| Sentence | 线 `(4,4)-(14,4)`、`(4,8)-(14,8)`、第三行 `(4,12)-(10,12)`；两态几何相同，仅颜色主题色 / 灰 |
| Settings | `⚙`（U+2699）17 pt 居中，设计期一次性栅格化为 18×18 PNG（Noto Sans Symbols）；常态主题色，运行时直接取位图，不再用几何齿轮 |
| Keyboard | 17 pt `⌨`（U+2328）**设计期一次性栅格化**为 18×18 PNG；常态主题色图形，按下态主题色底 + 白色图形，均从位图取用，运行时无字体依赖 |

## 3. 软键盘标题栏图标（形态未调整）

标题栏 26 px 高，左端产品色 R 徽章 + 名称，右端页菜单 20×18、关闭 16×18；
页菜单键盘轮廓与当前页打勾用产品色，常态 `#464646`，关闭恒灰。

## 4. 落地影响（2026-12-01 已在 ros-pinyin 落地）

| # | 位置 | 需要做的事 |
| --- | --- | --- |
| 1 | `imfw::ToolbarIcon` / `ToolbarState` | 新增 `Punctuation` + `english_punctuation`；枚举 6→7、`kToolbarIconCount=7`；默认 `fullwidth=false` |
| 2 | `toolbar_window.cpp` | 条宽 128→148；`kRose` 改产品注入；Open 开态用反色 SVG 预生成位图、关态绘 A；Width 改满月/新月；Glyph 两态文字均主题色；Settings 直接绘制 `⚙` 位图；键盘直接绘制 `⌨` 位图；Punctuation 新增绘制与分发 |
| 3 | `UI-ICON-REQUIREMENTS.md` | §1.2 六图标表同步为七图标；§1.4 补「反色 SVG 位图 / 文字 / ⚙、⌨ 位图」例外；软键盘与设置条款不变 |
| 4 | `soft_keyboard.cpp` | 标题栏中性灰底、页菜单激活/打勾改产品色（本轮未调整形态） |
| 5 | 资源链 | 主图标从 `ico/*-512.png` 追踪反色 SVG 后栅格化为 16 px，`⚙` 与两态 `⌨` 各预生成 18×18 PNG；运行时不做反色、不查字体。进 IME/framework 需过 `check_icons.py` 与 ICO 一致性闸门 |
| 6 | 设置界面 | 「中/英标点」控件已随 R4 去重删除，Punctuation 按钮为唯一入口 |

落地位置：`ros-pinyin/tools/mk_ui_icon_raster.py` 把本节 8 张 PNG 编成
`framework/platform/win32/ui/ui_icon_raster.hpp`；`toolbar_window.cpp` 直接取游程位图，
Glyph 用 `CreateUiFont(13, true)` 绘主题色文字，`Scheme::accent_rgb()` 注入产品色；
`check_icons.py` 用本节 PNG 的 SHA-256 钉住生成快照，防止品牌稿与工具条分叉。

## 5. 交付物

- `ui-icon-sheet.png`：双产品七图标状态矩阵、软键盘标题栏、148 px 条带落位。
- `pinyin/`、`xingma/`：各 16 枚设计对照 PNG（六组双态 + 设置单态 + 三枚标题栏图标）。
- `svg/`：两产品反色 SVG（`pinyin-inverted.svg` / `xingma-inverted.svg`），由 512 原图白色负形追踪、主题色填充。
- `_build/inverted-bitmaps/`：两份 16×16 透明位图，由 SVG 栅格化，落入 18 px 图标盒。
- `_build/gear-bitmaps/`：两产品 18×18 `⚙` 位图；`_build/keyboard-bitmaps/`：两产品 × 两态 18×18 `⌨` 位图。
- `_build/draw_ui_icons.py`：参数化生成脚本；`_build/validate.py`：尺寸、色值、SVG 与位图资产校验。
  追踪用的中间 PGM 写在 `~/.workbuddy/tmp/ui-icons-trace/`，不入库。

验收沿用需求 §4，另加：反色 SVG 主图标在 18 px 比直接缩放清晰且形状可辨、快/全两态同色且 16×16 墨迹与其他图标一致、
设置与键盘均为预栅格位图（键盘按下反色）、整句第三行两态同长。

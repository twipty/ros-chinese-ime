# rose-im 双输入法 UI 图标规格（工具条 / 软键盘 · 2026-12-15 ArtCraft 矢量重绘版）

> 依据：`ros-pinyin/docs/plan/UI-ICON-REQUIREMENTS.md` + 品牌色
> `rose-im-brand/COLOR-SPEC.md` + `ros-pinyin/ico/*-512.png` 原始徽章。
> 2026-12-15 起工具条图标改为 **ArtCraft VectorCraft 矢量重绘**：先建
> `.vectorcraft` 矢量母版（13 画板 × 18×18），再由矢量直接导出 SVG 与
> 18/36/54/72/144/288 px 六档透明位图；任何档位都不从低清位图缩放放大。

## 1. 产品色变量

| 产品 | 激活色 | RGB | 空闲/英文态 | 母版 | 主图标源 |
| --- | --- | --- | --- | --- | --- |
| RosePinyin | `#B80259` | 184, 2, 89 | `#989898` | `artcraft/rosepinyin-toolbar.vectorcraft` | `ico/pinyin-512.png` 白色负形追踪 → `toolbar-open-on` 矢量路径 |
| RoseXingma | `#7C17DF` | 124, 23, 223 | `#989898` | `artcraft/rosexingma-toolbar.vectorcraft` | `ico/xingma-512.png` 白色负形追踪 → `toolbar-open-on` 矢量路径 |

两款共用几何，只替换激活色变量；辅助色：墨色 `#383838`（大写 A）、`#464646`
（软键盘标题栏常态）、白 `#FFFFFF`、条底 `LTGRAY #C0C0C0`、标题栏中性灰 `#E8E8E8`。

## 2. 工具条七枚图标（18×18 盒，步距 20，条宽 148）

| 序 | 枚举 | 默认/主态 | 另一态 | 语义 |
| --- | --- | --- | --- | --- |
| 1 | `Open` | 产品徽章负形（主题色），居中 | 大写 `A`（墨色）字形轮廓 | 中文开 / 英文关 |
| 2 | `Width` | 新月（半角，主题色，默认） | 满月（全角，主题色） | 字符宽度，只改 ASCII |
| 3 | `Punctuation` | 中文「。」圆环 +「，」弯尾逗号（主题色） | 英文「,」弯尾逗号 +「.」圆点（灰） | 标点字形，与全半角独立 |
| 4 | `Glyph` | 「快」字形轮廓（主题色） | 「全」字形轮廓（主题色） | 字形可见性，靠文字区分 |
| 5 | `Sentence` | 三条圆头横线主题色，第三条略短 | 三行线灰，**第三条同长** | 整句开关，只靠颜色区分 |
| 6 | `Settings` | 齿轮 + 中心圆孔（主题色） | 同左 | 纯动作，不表示状态 |
| 7 | `Keyboard` | 三列键位 + 空格键，主题色外框/按键 | 按下＝主题色圆角底 + 白板 + 主题色键 | 软键盘显示 / 隐藏 |

默认状态：`fullwidth = false`（半角），`english_punctuation = false`（中文标点），
`full_glyph = false`（快），`sentence_enabled = true`，`keyboard_visible = false`。
状态到主/副态的映射在 `framework/platform/win32/ui/toolbar_state.hpp`。

矢量几何（18×18 画板坐标，y 向下；全部由 `build_artcraft_toolbar.py` 生成）：

| 图标 | 构造 |
| --- | --- |
| Open 开态 | 从 `ico/*-512.png` 取白色负形掩膜，4× 超采样后 `potrace -a 1.0 -O 1.2 -t 10` 追踪平滑曲线，收入 18 盒（内容盒 15.3 pt）填主题色；单条多子路径矢量轮廓 |
| Open 关态 | Noto Sans Bold `A` 字形经 fontTools 轮廓转路径，内容盒 11.4 pt，填 `#383838` |
| Width | 满月 = 圆 (9,9) r 6.75；新月 = 同圆减去右上切圆 (11.97,6.03) r 6.36，外轮廓与满月同圆 |
| Punctuation | 中：圆环 (6.0,11.9) 外 r 3.45 / 内 r 1.5（双轮廓）+ 弯尾逗号 (13.0,5.0) r 2.55，主题色；英：弯尾逗号 (5.55,4.95) r 2.05 + 圆点 (12.15,12.75) r 2.35，均 `#989898` |
| Glyph | Noto Sans CJK SC Medium（ttc idx 2）的「快」/「全」字形轮廓，内容盒 15.7 pt，填主题色 |
| Sentence | 三条胶囊线（高 1.9，圆头）：y=4.5 与 y=9.0 两条 x 3.5→14.5，第三条 y=13.5 且 x 3.5→10.4；两态几何相同，仅主题色 / `#989898` |
| Settings | 根盘圆 (9,9) r 5.4 与 8 个圆角齿（中心半径 6.15、2.35×2.4、r 0.55，每 45° 一齿）经 `pathfinder.unite` 合并，再 `minusFront` 减去中心圆 (9,9) r 2.3 得圆孔 |
| Keyboard | 常态：圆角外框 (1.5,3.4,15.0,11.2,r2.2) 减内孔 (3.0,4.9,12.0,8.2,r0.7) 得镂空框 + 3 列键（列心 x 5.7/9.0/12.3，行心 y 5.55/8.15/10.75，键 2.4×1.7 r0.55）+ 底行空格键（x 5.6，宽 6.8）；按下态：圆角底砖 (1.1,1.1,15.8,15.8,r3.0) 主题色 + 白底板 (2.7,4.5,12.6,9.0,r1.8) + 主题色键（列心 x 5.6/9.0/12.4，行心 y 5.3/8.05/10.8，键 2.4×1.9 r0.6，空格键同宽 6.8） |

## 3. 软键盘标题栏图标（未在本轮重绘范围）

标题栏 26 px 高，左端产品色 R 徽章 + 名称，右端页菜单 20×18、关闭 16×18；
页菜单键盘轮廓与当前页打勾用产品色，常态 `#464646`，关闭恒灰。
三枚 PNG（`softkey-menu-on/off`、`softkey-close`）沿用 2026-12-01 静态资产，
仍存于 `pinyin/`、`xingma/`，不在 ArtCraft 13 画板之内。

## 4. ArtCraft 矢量资产与多分辨率位图

### 4.1 生成流程

`docs/icos/ui-icons/_build/build_artcraft_toolbar.py` 是可复现的唯一出图入口：

1. 每个产品建一份 VectorCraft 原生文档，13 个 18×18 画板按 `toolbar-<key>-<state>`
   命名（水平步距 28 pt），每个图标一个同名分组；齿轮/键盘外框/圆孔用
   `object.pathfinder.unite` / `minusFront` 完成布尔造型；
2. 通过 `flatpak run --command=vectorcraft-cli ai.storyteller.vectorcraft run --commands -`
   无头批处理：stdin 下发命令 JSON，stdout 收结果（base64 回传），宿主机落盘；
3. 同一份矢量文档按画板导出 `document.export`：SVG 1 份 + 透明底 PNG 六档
   （scale = size/18），`document.save` 保留 `.vectorcraft` 母版；
4. 18 px 档原样复制到 `pinyin/`、`xingma/`（沿用历史文件名），供运行时栅格头使用；
5. 按原尺寸 PNG 拼出 `ui-icon-sheet.png` 总览图（不缩放）。

### 4.2 资产清单

| 路径 | 内容 |
| --- | --- |
| `artcraft/rosepinyin-toolbar.vectorcraft`、`artcraft/rosexingma-toolbar.vectorcraft` | 矢量母版，各 13 画板（18×18 pt）、同名分组、可继续在 VectorCraft 编辑 |
| `artcraft/svg/<product>/toolbar-<key>-<state>.svg` | 26 份符号 SVG，`viewBox="0 0 18 18"`，`<title>` 为画板名 |
| `artcraft/png/<size>/<product>/toolbar-<key>-<state>.png` | 156 份 RGBA 透明底位图；size ∈ {18,36,54,72,144,288} |
| `pinyin/`、`xingma/` | 各 13 枚 18 px 工具条图标（与 `artcraft/png/18/` 逐字节一致）+ 3 枚软键盘标题栏图标 |
| `ui-icon-sheet.png` | 1800×1340 总览图：两产品 13 状态（72 px 档）、148×26 条带落位（54 px 档）、open-on 分辨率阶梯（1:1） |
| `_build/build_artcraft_toolbar.py` | 矢量绘制 + 导出 + 总览图生成脚本 |
| `_build/validate.py` | 矢量/SVG/PNG 各档尺寸、18 px 副本一致、品牌色存在性校验 |

分辨率档与用途：18 px＝运行时图标盒（编进 `ui_icon_raster.hpp`）；36/54/72 px＝
1.5×/2×/3× 显示与文档插图；144/288 px＝4×/8× 高分屏、关于框或印刷展示。
所有档位都由 VectorCraft 直接渲染，**不存在由 18 px 放大或由 512 px 缩小而来的位图**。

### 4.3 运行时落地

- `tools/mk_ui_icon_raster.py` 读 `artcraft/png/18/{pinyin,xingma}/toolbar-*.png`
  共 26 枚，alpha 合成到白底后编码为 18×18 调色板 + 逐行游程，生成
  `framework/platform/win32/ui/ui_icon_raster.hpp`（26 个 `Image`）；
- `toolbar_window.cpp` 的 7 个按钮全部走 `draw_raster(dc, raster_for(...))`，
  13 个状态槽由 `RasterSlot` 枚举索引；不再有 `CreateUiFont` 文字、`Ellipse`/
  `LineTo` 图元绘制；`Scheme::accent_rgb()` 注入的产品色选择 pinyin/xingma 图集；
- `tools/check_icons.py`（52 项）除原有的 ICO/PNG 契约外，钉住头文件里 26 枚
  源 PNG 的 SHA-256，并核对母版、26 份 SVG、156 份 PNG 各档尺寸与 18 px 副本一致；
- `tools/check_m1.py` R11/R12 断言已同步为「7 按钮全栅格、无 GDI 字体/几何绘制」；
- 未做：运行时按 DPI 切换 36/72/144 px 档（当前仍取 18 px 档，由系统 DPI 拉伸）。

## 5. 校验与复现

```bash
# 1) 重出矢量母版 + SVG + 6 档 PNG + 总览图（需要 vectorcraft flatpak、potrace、Pillow/numpy/fonttools）
/home/twipty/.workbuddy/binaries/python/envs/default/bin/python \
    docs/icos/ui-icons/_build/build_artcraft_toolbar.py

# 2) 重编运行时栅格头
/home/twipty/.workbuddy/binaries/python/envs/default/bin/python \
    tools/mk_ui_icon_raster.py

# 3) 校验资产与门禁
/home/twipty/.workbuddy/binaries/python/envs/default/bin/python \
    docs/icos/ui-icons/_build/validate.py
python3 tools/check_icons.py     # 期望 52/52 PASS
python3 tools/check_m1.py        # 期望 205/205 PASS
```

验收沿用需求 §4，另加：全部位图来自同一矢量母版、18 px 档在工具栏 18 px 盒内
形状清晰可辨、快/全两态同色且墨迹大小一致、设置与键盘无字体依赖（键盘按下反色）、
整句第三行两态同长。

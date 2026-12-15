# 输入法图标用法（ico/）

`ico/` 存放两款输入法的成品图标：`rospinyin.ico` / `rosxingma.ico` 供 IME 模块资源使用，
十个 PNG 供界面层按场景取用。**总项目图标（rose-im）暂不使用，未纳入本目录。**

> 2026-11-29 双图标切换：形码切到聚花果意象（俯视四叶成 X + 中心六圆聚花果），拼音切到枇杷意象
> （叶身作竖、果柄挂单果作弧，轮廓成 P）；两侧 PNG 与 ICO 均已同步，`rosxingma.ico` 的两处副本
> （`ico/` 与 `xingma/ime/`）同 SHA-256。拼音侧 ICO 已随 b64 真源重生成并重建进 `rospinyin.ime`
> 的 RT_ICON（payload 逐字节一致）。候选稿与 DIB 帧生成方式见 §5。

## 1. 文件清单

| 文件 | 尺寸 | 用途 |
| --- | --- | --- |
| `ico/rospinyin.ico` | 单帧 16×16 RGBA | RosePinyin 的 IME 模块图标资源（任务托盘 / 语言栏） |
| `ico/rosxingma.ico` | 单帧 16×16 RGBA | RoseXingma 的 IME 模块图标资源（任务托盘 / 语言栏） |
| `ico/pinyin-tray-16.png` | 16×16 RGBA | 任务托盘、指示器 |
| `ico/pinyin-toolbar-24.png` | 24×24 RGBA | 工具条 |
| `ico/pinyin-32.png` | 32×32 RGBA | 32px 场景（2026-11-29 新增，与 24px 并存） |
| `ico/pinyin-button-48.png` | 48×48 RGBA | 工具按钮 |
| `ico/pinyin-512.png` | 512×512 RGBA | 大尺寸展示：关于框、官网、文档插图 |
| `ico/xingma-tray-16.png` | 16×16 RGBA | 任务托盘、指示器 |
| `ico/xingma-toolbar-24.png` | 24×24 RGBA | 工具条 |
| `ico/xingma-32.png` | 32×32 RGBA | 32px 场景（2026-11-29 新增，与 24px 并存） |
| `ico/xingma-button-48.png` | 48×48 RGBA | 工具按钮 |
| `ico/xingma-512.png` | 512×512 RGBA | 大尺寸展示：关于框、官网、文档插图 |

16 / 24 / 32 / 48 四个尺寸由同一几何按 8 倍超采样后降采样导出，512 为同一几何的放大导出，
均非另画的大图。拼音侧五个 PNG 来自同一枇杷几何（`build_pinyin_icon.py`），形码侧五个 PNG
来自同一聚花果几何（`build_icon_candidates.py`），都不存在另画的小尺寸版本。两侧 32px 与 24px
均为独立尺寸槽位，按场景分别取用，不要互相缩放替代。

## 2. ICO 规格与兼容性

两枚 ICO **与原 `ime/rospinyin.ico` 规格完全一致**：仅含一个 16×16 帧、32 位 RGBA、
透明底。现有 `ime/rospinyin_res.rc` 通过 `IDI_ROSPINYIN ICON "rospinyin.ico"` 引用图标，
ReactOS `kbswitch` 从 IME 模块提取第一个 `RT_GROUP_ICON` 作为布局徽标；单帧 16×16 正是
这条链路原本假定的规格，不要改成多尺寸 ICO，否则托盘取到的帧顺序会变。

切换状态（2026-11-29，第二次切换）：**RosePinyin 已切到枇杷图标，RoseXingma 已切到聚花果图标**。
`ico/rospinyin.ico` 拷到 `ime/rospinyin.ico`，CI 真源 `ime/rospinyin.ico.b64` 已重生成
（单行 base64 + 末尾 LF，解码逐字节一致，SHA-256 `fe16fd5d0d5c2fd62e7451dafd711e493ad3955e1e2a9bbd973cbdc6ca47533d`）。
`rospinyin.ime` 已重建，RT_ICON payload 与新 ICO 逐字节一致；`ime/CMakeLists.txt` 把 `.ico`
列入 `.rc` 的 `OBJECT_DEPENDS`，换图标触发增量重编，无需手动 touch `.rc`。
`rosxingma.ico` 无 b64 真源，两处副本（`ico/`、`xingma/ime/`）直接同步，SHA-256
`23280b2711cc5d7573ac89eccea8f39d6e3f51a3a1e4893e8c00bda2cba2b333`。

上一段所列 SHA-256 `6f06c51f...` 为 11:38 旧版玫瑰图标的历史值，仅作变更留痕。
图形描述中的「侧视垂冠玫瑰 / 俯视四叶玫瑰」为切换前状态，以 §3 最新表为准。

**托盘兼容性修正（同日）**：首版交付的 ICO 用 PNG/Vista 压缩帧（812 B，16×16/32bpp）。
6082 实机反馈切换与打字正常、但 kbswitch 托盘徽标为空。PNG 图标虽然自 ReactOS 0.4.16
起受支持，但要经 `user32!LibPngExists()` 延迟加载 `libpng.dll` 才能解码；为消除这条
运行时依赖，把同一份 `pinyin-tray-16.png` 像素重新编码为 DIB/BMP 帧（1150 B，与旧图标
相同的 `BITMAPINFOHEADER` + BGRA + 全 0 AND 掩码结构），**逐像素零差异**。现
`ico/rospinyin.ico` = `ime/rospinyin.ico` = b64 解码结果，SHA-256
`6f06c51f37361e7e610f5cb4d4164a4b1c4d9bf4147d2f7400dcfd549d4666b0`。
生成方式：见 `docs/icos/README.md` 的 DIB 结构说明；以后换图仍走同一编码，勿退回 PNG 帧。

一般切换流程：把 `ico/rospinyin.ico` 拷到 `ime/` 同名文件，**并同步重生成
`ime/rospinyin.ico.b64`**（CI 从 b64 解码覆盖 `.ico`，只改 ico 会被冲掉），再重建 IME。
形码侧无 b64 真源：替换 `xingma/ime/rosxingma.ico` 后重建其 IME 即可；`ico/rosxingma.ico`
为展示副本，须与真源保持同 SHA。

## 3. 图形与色值

| 产品 | 主色 | 图形 |
| --- | --- | --- |
| RosePinyin（2026-11-29 起） | `#B80259` 玫红 | 枇杷简化负形：叶身作竖、叶尖垂果柄挂单果作弧，整体轮廓成 P；保留主脉勾线，去掉侧脉与种子点 |
| RoseXingma（2026-11-29 起） | `#7C17DF` 亮紫 | 俯视四叶（叶脉勾线）沿对角线成 X；中心六圆相交拼成聚花果，中心圆填白盖住紫缝，果团与四叶间留紫色间隙 |

白色负形铺在品牌色圆角容器上（圆角半径 20%）。参考图仅作结构与色值依据，原图水印已擦除。
拼音枇杷取「叶似琵琶」词源（《本草衍义》），P 既指 Pipa 也指 Pinyin；形码聚花果对应
「多码表聚于一引擎」（`xingma/XINGMA-PLAN.md` §1.1）：六枚果粒聚成一果。图标仍属 Rose
家族徽章 + 产品代号层，植物名的词源叙事另在文档中承载，不要求图标与植物名写实一致
（见命名提案 §3.6）。

## 4. 使用约束

- 按场景选对应尺寸，不要把 48px 或 512px 图标缩到托盘使用；小尺寸必须取自同一掩膜。
- 512 PNG 仅用于展示场景；仍需 16 / 24 / 48 的界面图标时，用对应尺寸文件，不要拿 512 缩放替代。
- 不改主色：RosePinyin 只用玫红，RoseXingma 只用亮紫；色互换会破坏产品辨识。
- 不加描边、渐变、投影、纹理，不在图标内写中文或完整单词。
- 不把参考图原文件当作图标交付。
- 新增或替换图标时同步更新本文件与 `docs/README.md` 索引，否则 `tools/check_docs.py` 失败。

## 5. 形码候选稿与 DIB 帧（2026-11-29）

命名提案配套的形码聚花果候选稿保存在 `.workbuddy/naming/sketches/`（工作区内部目录，
非交付资产）：`fupenzi-sketch.svg` 为概念稿 v7，`build_icon_candidates.py` 为出图脚本，
`icons/` 下有 base / rot30 两版 512/48/32/16 PNG 与 DIB 帧 ICO，以及小尺寸对比图。

- 正六边形分布的六圆旋转 60° 后与自身完全重合，故「旋转 60° 版」与 base 版字节一致；
  错开半格的 rot30 版仅供对照，本次落地选 **base（0°）**。
- ICO 编码沿用 §2 的 DIB/BMP 帧结构（`BITMAPINFOHEADER` + BGRA XOR + 全 0 AND 掩码，1150 B），
  不用 PNG/Vista 压缩帧，避免 6082 托盘徽标为空。
- 形码 ICO（base.ico）已落地到 `ico/rosxingma.ico` 与 `xingma/ime/rosxingma.ico`；
  拼音 ICO（pipa.ico）已落地到 `ico/rospinyin.ico` 与 `ime/rospinyin.ico`，并重生成 b64 真源、重建 IME。
- 拼音生成脚本 `build_pinyin_icon.py` 与形码 `build_icon_candidates.py` 同目录，均只写候选目录，
  落地需显式复制到 `ico/` / `ime/`。16px 下枇杷叶果仍连成可读的 P 轮廓，48/24px 清晰。

## 6. 图标一致性闸门（2026-11-29）

`tools/check_icons.py` 是图标资产的契约闸门（纯 Python，无第三方依赖），已接入 CI 的
engine-smoke job（`Icon assets consistency gate` 步骤，Linux 上无需工具链即可跑）。它校验：

1. `ime/rospinyin.ico.b64` 解码 == `ime/rospinyin.ico`（CI 真源与 IME 副本一致）；
2. `ime/rospinyin.ico` == `ico/rospinyin.ico`（展示副本不能漂移）；
3. `xingma/ime/rosxingma.ico` == `ico/rosxingma.ico`（形码无 b64，两处副本直连）；
4. 两枚 ICO 均为单帧 16×16 32bpp DIB/BMP 帧，不是 PNG 压缩帧（后者会让 6082 托盘徽标为空）；
5. 十个 PNG 齐全，且 IHDR 尺寸与文件名中的尺寸一致；
6. 两份 `.rc` 指向各自的 `.ico`，两份 CMake 的 `OBJECT_DEPENDS` 都列入了对应 `.ico`。

第 2 与第 6 条来自本轮实测：拼音 ICO 切换时 `ico/rospinyin.ico` 曾停在旧玫瑰版而
`ime/` + b64 已是枇杷版；形码 `rosxingma_res.rc` 的 `OBJECT_DEPENDS` 只有 `version.h`，
换图标不会触发增量重编。两者都已修复并由闸门防回归。本地验证：

```
python3 tools/check_icons.py     # 期望 52/52 PASS
```

CI 的 publish 阶段仍保留 `llvm-readobj` 校验构建产物带 ICON 资源（二进制层），与这里的
源码资产层互补：前者防「构建丢资源」，后者防「换图不同步」。

## 7. 工具条 / 软键盘 UI 图标（2026-12-15 ArtCraft 矢量重绘版）

七枚工具条图标（13 个状态 × 2 产品）与软键盘标题栏图标的设计对照在 [`ui-icons/`](ui-icons/)：
[规格说明](ui-icons/UI-ICON-SPEC.md) + [总览图](ui-icons/ui-icon-sheet.png)。

- **先矢量、再位图**：`ui-icons/_build/build_artcraft_toolbar.py` 通过 ArtCraft
  VectorCraft 无头 CLI 为每个产品建 13 画板 18×18 的 `.vectorcraft` 母版
  （`ui-icons/artcraft/`），再由同一矢量文档直出 26 份 SVG（`artcraft/svg/`）和
  18/36/54/72/144/288 px 六档 RGBA 透明 PNG（`artcraft/png/`，共 156 份）。
  所有档位都是矢量直出，没有由低清位图缩放放大或由 512 px 缩小的位图。
- `ui-icons/pinyin/`、`ui-icons/xingma/` 保存 18 px 运行时档（与 `artcraft/png/18/`
  逐字节一致）+ 3 枚软键盘标题栏静态图标（本轮未重绘）。
- 运行时：`tools/mk_ui_icon_raster.py` 取 18 px 档编成 `ui_icon_raster.hpp`（26 枚），
  `toolbar_window.cpp` 七个按钮全部按游程位图绘制，不再有 GDI 字体或几何图元；
  `check_icons.py` 钉住 26 枚源 PNG 的 SHA-256 并校验母版/SVG/各档 PNG。
- 几何要点：Open 开态是 512 徽章白色负形追踪的矢量轮廓、关态是 `A` 字形轮廓；
  全/半角＝满月/同圆新月；中英标点＝「。」圆环+「，」弯尾逗号 / 「,」+「.」；
  全/快＝「快」「全」字形轮廓；整句＝三条圆头线（第三行两态同长）；设置＝8 齿齿轮
  圆孔；软键盘＝三列键位+空格键（按下为主题色底+白板+主题色键）。详见规格 §2。

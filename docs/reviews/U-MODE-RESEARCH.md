# U 模式全面调研（部件拼音组字 / 笔画输入）

> 日期：2026-12-25；对应需求：**U1 + M6-F2**（[PLAN.md](../plan/PLAN.md) §14）。
> **落地状态（2027-01-01）**：本文是 S0 前置调研；需求已在第 21 轮 dev-loop 落地并收口（S0–S8 全过；第 22 轮 P1 小轮次完成安装器第 5 payload，`rospinyin-umode.dat` 随安装器与 CI 发布链分发；宿主 `ctest` 36/36 + `check_m1` 236/236 + 6081/6082 成对实机通过），过程文档见 `.devloop/rounds/U1-U模式部件拆字/` 与 `.devloop/rounds/P1-U模式安装器打包/`，产品变更记于 `docs/handover/CHANGELOG.md` 未发布节。调研正文保持原样（只读）。
> 性质：**S0 前置调研**，供 owner 裁决是否启动 U 模式轮次；本文不构成实现承诺，不修改任何产品代码。
> 口径：交互规则以各输入法**官方帮助文档**为准；开源数据以**源仓库 LICENSE / README** 为准；社区二手文章中的冲突说法单独标注，不采信。

---

## 1. 结论速览

1. **U 模式是拼音输入法的「不知读音」兜底通道**：`u` 引导后按笔顺输入**笔画码**（`h/s/p/n/z`）、按书写顺序输入**部件拼音**，或两者**混输**；候选上屏时标注所求字的读音（含声调），因此兼作查字器。
2. **交互骨架已成事实标准**（搜狗首创、微软/百度跟进），但入口键、双拼冲突解法、`uu` 符号子模式、助记音表各家差异明显。macOS 的「结构性拼音」**不走 `u`**，而是独立 `Shift+空格` 面板，最容易误述。
3. **开源侧没有现成「U 模式组件」，都是拼装体**：拆字数据 + 部件读音映射表 + 笔画笔顺数据 + 前缀冲突策略。真正费人工的是**不成字部件的助记音表**（氵=shui、扌=shou、讠=yan…），这是各家的经验资产。
4. **数据源选型有硬许可红线**：推荐 **MIT 的 `yi-bai/ids` + CC BY 3.0 的 `kfcd/chaizi`** 作为数据底座；**避开 CHISE/cjkvi-ids（GPLv2+ 传染）与天码/宇码（CC BY-NC-ND 不可商用、不可演绎）**；Unihan 只给笔画总数与部首号，**无法还原笔顺**。
5. **对 RosPinyin 的接入成本可控**：可做成独立数据文件 + `PinyinSession` 内的子状态机，不动 `DAT-FORMAT-V2` 冻结头；但需与 `u` 作为 `ü` (`v`) 的现有键位、Enter 原文上屏、Esc/退格、字形 tier 0 过滤、`DEF-033` 加载耗时逐条对齐。

---

## 2. 交互规则：U 模式到底规定了什么

### 2.1 笔画输入（五笔画 / 札字法）

| 笔画 | 按键 | 数字键 | 归并规则 |
|---|---|---|---|
| 横 / 提 | `h` | `1` | 提归横 |
| 竖 / 竖钩 | `s` | `2` | 竖钩归竖 |
| 撇 | `p` | `3` | — |
| 点 / 捺 | `d` 或 `n` | `4` | 点捺等价（搜狗/微软均接受两键） |
| 折 | `z` | `5` | 各种带拐弯笔形归折 |

- 按**书写笔顺**依次输入：搜狗官方示例「木」= `u` + `hspn`；微软社区示例「微」= `uppsszsh`、「区」= `uhzpd`；Apple 官方示例「字」= `unnzzsh`（并支持 `x` 通配符）。
- 归类依据即国家语委《现代汉语通用字笔顺规范》（1997）说明中的「笔画式 / 序号式」：五种基本笔形「横竖撇点折」，提归横、竖钩归竖、捺归点、折笔归折。后续《通用规范汉字笔顺规范》GF 0023—2020（2021-03-01 实施）规定 8105 字笔顺。
- 高频坑：搜狗官方特意强调「忄」笔顺是**点点竖（`dds`）**，不是竖点点、点竖点——用户的笔顺直觉与规范冲突时，候选会落空。

### 2.2 部件拼音（拆分输入）

- 规则：`u` + 按**书写顺序**（左→右、上→下、外→内）依次输入各部件读音。
- **成字部件**直接读本音：搜狗官方示例「林」= `u`+`mu`+`mu`；「犇」= `u`+`niu`+`niu`+`niu`；「淼」= `u`+`shui`+`shui`+`shui`。微软官方示例「软」= `ucheqian`（车+欠）。
- **不成字部件用助记音**，这是各家最不统一的部分。搜狗官方帮助页给出的常见部首表节选：

  | 部首 | 输入 | 部首 | 输入 | 部首 | 输入 |
  |---|---|---|---|---|---|
  | 阝 | `fu` | 卩 | `jie` | 讠 | `yan` |
  | 辶 | `chuo` | 氵 | `shui` | 宀 | `mian` |
  | 扌 | `shou` | 纟 | `si` | 灬 | `huo` |
  | 忄 | `xin` | 钅 | `jin` | 礻 | `shi` |
  | 罒 | `wang` | 犭 | `quan` | 幺 | `yao` |

- **多音部件取最常见读音**（rime-radical-pinyin 的注音规则：普通字读本音、笔画读笔画名、多音字一般保留最常用读音，都常用则同时保留；无音偏旁用学前教育助记法标音）。
- **混输**：搜狗官方明确支持「笔画+拆分混输」；微软社区示例「社」= `udzsdtu`（点折竖点 + 土）。注意微软官方帮助页只写「支持笔画或组件」，混输的实际覆盖依版本与字形而异，**不宜写成绝对保证**。

### 2.3 通用交互细节

- **候选标注读音/带调拼音**（搜狗、微软、百度均有），是 U 模式兼作查字器的核心价值。
- **不学进用户词库**：U 模式打出的字是「按形查字」，不应污染 M5 自学习词库（rime-radical-pinyin 明确 `enable_user_dict: false`）。
- **回退**：逐段退格删到只剩引导符即退出；回车通常上屏原始编码（与 RosPinyin 现有 Enter 原文上屏语义一致）。
- **字形显示边界**：GB 18030-2022（2023-08-01 强制，87,887 字）使「U 模式能上屏但字体显示为 tofu」成为真实问题——这与本项目 `[快]/[全]` 字形开关及可选文津字体包直接相关。

---

## 3. 主流实现对照

| 产品 | 入口键 | 笔画键 | 拆分 / 混输 | 独有设定 | 来源 |
|---|---|---|---|---|---|
| **搜狗拼音** | 全拼 `u`；双拼 `Shift+U` | `h/s/p/n(d)/z`、`1–5` | **支持笔画+拆分混输**、部首助记音表 | U 模式原始出处；另有 `Tab` 辅码（拆字/笔画辅助码）；候选标读音 | 搜狗官方帮助页、企业版说明书 |
| **微软拼音**（Win10/11） | `u`；双拼 `Shift+U`；高级设置可关 | `h/s/p/n/d/z`，大小写不敏感 | 支持拆分、笔画、混合（社区示例 `uppsszsh`/`ucheqian`/`udzsdtu`） | **`uu` + 类别首字母符号子模式**：`uudw` 单位、`uuxh` 序号、`uuts` 特殊、`uubd` 标点、`uusx` 数学、`uujh` 几何、`uuzm` 字母；另有 V 模式（数字/日期/公式/Unicode/GB18030 码位） | Microsoft 官方支持页、Microsoft Learn 社区 |
| **百度输入法** | `u`；`Esc` 退出 | `h/s/p/n(d)/z`，**提用 `t`** | 拆字 + 叠字（`huohuohuo`→焱，候选右上角标 `焱(yàn)`） | `Tab` 部首笔画筛选（`h/s/p/z/n/d`） | 百度输入法百科（引版本更新日志） |
| **macOS 简体拼音** | 笔画：`u` + 码；**拆字不用 `u`** | `h/s/p/n/z` + **`x` 通配符** | 两条独立路径 | 「结构性拼音」= 输入部件拼音后按 **`Shift+空格`** 打开拆字面板（官方示例 `jiji`→喆/兓/旣） | Apple 官方使用指南 |
| **Rime 系** | 默认 `` ` ``（rime-stroke）；rime-ice 用 **`uU`** | `h/s/p/n/z`，兼容 `d→n`、`t→h` | 需自挂 `reverse_lookup_translator` 或 `table_translator` + 拆字码表 | 无内建 U 模式；**单字母 `u` 前缀会被反查「吃掉」并干扰正常拼写**，rime-ice 因此改双字母 `uU`；rime-stroke 另支持「每字前几笔 + 空格分词」 | rime-radical-pinyin / rime-ice README |
| **Fcitx5 等 Linux 方案** | 无内建 U 模式 | 靠 table 码表 | — | 属「五笔画/形码输入法」而非拼音拆字 | — |
| **微信输入法** | 未证实 | — | — | 检索仅见「手写找字」路径，未见官方 `u` 前缀拆字条文；**按未证实处理** | — |

### 3.1 对 RosPinyin 最关键的四个差异点

1. **入口键冲突**：普通话几乎没有以 `u` 开头的音节，所以 `u` 是天然引导键；但**不是形式化保证**——`usb`、`Uber` 等拉丁词仍会撞，需要「`u` 后不是合法拆法就退回拼音」的判定。双拼下 `u` 被占用（自然码/小鹤 `u`=sh），搜狗/微软选 `Shift+U`，rime-ice 选 `uU`。本项目 M6-F1 双拼尚未实现，S0 可先定全拼 `u`，并预留 `Shift+U` 语义。
2. **前缀吞噬教训**：Rime 侧单字母 `u` 前缀会干扰其它拼写，这是自研引擎设计「引导符何时进入/退出子状态」的直接参照。
3. **混输覆盖度**：搜狗/微软都宣称支持，但实测体验依版本与字形而异，S0 应明确首版是否纳入混输。
4. **候选标注与不学词**：候选需带读音（含声调）注释，且 U 模式结果不进用户词库；这两条对 M5 自学习链路是硬约束。

---

## 4. 开源数据源与许可证矩阵

### 4.1 拆字 / IDS 数据

| 数据源 | 内容与规模 | 许可证 | 评价 |
|---|---|---|---|
| **`kfcd/chaizi` 漢語拆字字典** | 17,803 字，简繁两份 `chaizi-jt.txt` / `chaizi-ft.txt` + 繁简对照索引；每字最多 6 种拆法，「以容易打出来的字为先」；源自开放词典 | **CC BY 3.0（未本地化）** | **首选常用字底座**。注意：rime-radical-pinyin 的 Credit 写作「CC BY-SA 4.0」，与源仓库 LICENSE 不符，**以源仓库为准** |
| **`yi-bai/ids` 白易 IDS** | Unicode 17.0；`ids_lv0/lv1/lv2.txt` 三档变体归并；3 列格式（字 / 主 IDS / 备选 IDS） | **MIT** | **首选扩展区底座**，商用最省心；被 rime-radical-pinyin v2 采用 |
| `mirtlecn/chaizi-re` 修订补遗 | 合并简繁、补 200+ 常用字、加 `叠字.yaml`/`缺字.yaml`/`lint.py` | **GPL-3.0**（数据含 CC BY 3.0 + CHISE GPLv2+ + MIT） | 可作校对参考，**不可直接拷贝**（GPL 传染） |
| `CHISE IDS` | Unicode 17.0 | **GPL v2+** | 上游权威，但 GPL 传染，不进 MIT 主仓 |
| `cjkvi/cjkvi-ids` | 覆盖全部 CJK 统一汉字，`ids.txt` 等 | **`ids.txt` 跟随 CHISE 条款；其余 GPLv2** | 许可表述含糊，商用需法务确认 |
| `amake/cjk-decomp` | ≈75,000 字图形分解，含约 1 万个未编码中间部件 | 六选一：Apache-2.0 / LGPL-3.0 / CC BY-SA 3.0 / MIT / ODC-By 1.0 / EPL | 可选 MIT，但**项目已停止维护**，README 自荐改用 cjkvi-ids |
| 天码 / 宇码拆分 | Unicode 17.0 | **CC BY-NC-ND 4.0** | ❌ **不可商用、不可演绎，排除** |
| 山人拆分 ShanRenMa | Unicode 15.1 | GPL-3.0 | ❌ GPL 传染，排除 |
| `Unihan`（Unicode） | `kTotalStrokes`、`kRSUnicode`、`kCangjie`；`kIDS` 仍是 provisional 提案 | Unicode License v3 | ⚠️ **只给笔画总数与部首号，不给完整 IDS / 笔顺序列**，无法单独支撑 U 模式 |
| 国家语委规范 | GF 3001—1997 汉字部件规范（560 基础部件 / 393 组）、GF 0014—2009 | 国家标准（非开源授权） | ✅ 可作术语与拆字粒度的**事实标准引用**，❌ 不能直接当开源数据复制 |

### 4.2 笔顺 / 笔画数据

| 数据源 | 内容与规模 | 许可证 | 评价 |
|---|---|---|---|
| **`makemeahanzi`** | 9,000+ 常用简繁字；`dictionary.txt`（含 IDS `decomposition`、`radical`）、`graphics.txt`（笔顺 SVG、`medians`，约 30 MB） | **`dictionary.txt`：LGPL-3.0+**；**`graphics.txt` / svgs：Arphic Public License** | 笔顺事实源，但**不是 MIT**；两套文件分属不同许可，不可合并叙述 |
| `hanzi-writer-data` | 从 makemeahanzi 抽取的 CSS/JSON 笔顺数据 | Arphic Public License | 同上（Hanzi Writer 本体 MIT，数据不是） |
| `rime/rime-stroke` | 五笔画方案 + 笔顺码表，源自 CNS11643 | **LGPL-3.0** | 开源事实方案，但 LGPL 需动态链接/源码可得，静态链入 IME 有合规成本 |
| 汉典 zdic | 笔顺编号、IDS、笔顺图；主源 Unihan | 站点自述 **CC0 1.0** | 抓取前须核对站点条款与 Unihan 级联条款 |
| `GF 0023—2020`《通用规范汉字笔顺规范》 | 8105 字官方笔顺（跟随式/笔画式/序号式） | 国家标准（非开源授权） | ✅ 事实标准，❌ 不可直接复用数据 |

### 4.3 推荐组合与授权结论

> 本项目主仓库 MIT，GUI 安装器内嵌数据按 `NOTICE.txt` 分层声明。因此**数据许可决定了能不能进主仓**。

| 用途 | 推荐来源 | 许可 | 落地方式 |
|---|---|---|---|
| 部件拆字（常用字 + 扩展区） | `kfcd/chaizi`（CC BY 3.0）+ `yi-bai/ids`（MIT） | CC BY 3.0 + MIT | 构建期脚本生成独立 `rospinyin-umode.dat`，`NOTICE.txt` 逐项署名 |
| 部件→读音映射（含助记音） | 依据搜狗公开部首表 + 自维护助记音表 | 自研 | 人工校对为主，是 S0 估时的最大变量 |
| 有序笔顺（若支持笔画子模式） | 待裁决：仅覆盖常用字可用 LGPL 数据但需合规评估；或首版**只做部件拼音、不做笔画** | LGPL-3.0+ / Arphic PL | **建议 S0 先裁剪掉笔画子模式**，避开笔顺数据许可与体量（30 MB 源）双重成本 |

**许可证红线汇总**：混用 CC BY 3.0 + GPLv2+（CHISE）+ MIT 时，最终作品会被下游按最严格的 GPL 传染处理；CC BY-NC-ND 不可商用、不可演绎；Arphic PL 与 LGPL 3.0 是两套并存条款，必须分别声明。

---

## 5. 与 RosPinyin 现有架构的接入设计

### 5.1 不动的契约

- `framework/include/imfw/dat_format.hpp` + `docs/plan/DAT-FORMAT-V2.md`（`status: freeze`，80B 头 / 24B 条目 / 16B 编码项）——**U 模式用独立数据文件，不改冻结格式**，避免破坏已发布码表的 sha256 / lexicon_guard 与三端加载器。
- `framework/include/imfw/engine.hpp` 的 `Engine` 五方法（`feed` / `backspace` / `cancel` / `commit_text` / `commit_raw` / `set_sentence_enabled` / `on_select`）保持原签名，U 模式作为 `PinyinSession` 内部子状态机实现，可复用现有 `Result{composition, candidates, segments, commit_text}` 渲染组合串与候选窗。

### 5.2 状态机与现有行为的六个咬合点

| 咬合点 | 现状代码 | U 模式需处理 |
|---|---|---|
| 引导符进入 | `pinyin/src/pinyin_session.cpp:372` `feed()` 只接受 `is_typed_letter` 与 `'`；`can_extend()` 拒绝非法拼音前缀 | 空闲态收到 `u` 时进入「U 待判」；后续键若构成合法拆法/笔画码则转 U 模式，否则**整串退回普通拼音**（`usb` 仍按拼音/英文处理），不吞键 |
| 与 `v=ü` 的关系 | 现有 `v` 键承担 `ü` 输入（M2 决策 D2） | `u` 与 `v` 分工不冲突；但需防 `u`+`v...` 串被误判 |
| 退格 / Esc | `backspace()` 逐字符弹 `composition_` 与 `raw_composition_`；`cancel()` 清空 | 退格删到只剩 `u` 后，再退格退出 U 模式（回到空闲，不残留引导符）；Esc 清空并退出 |
| Enter 原文上屏 | `commit_raw()`（`pinyin_session.cpp:422`）按 `raw_composition_` 原样上屏 | U 模式下 Enter 应输出键入的 `u...` 原码，语义一致 |
| 候选与分段 | `Result.segments` 供组合窗画下划线 | U 模式可按部件拼音分段（`[u][ri][yue]`）；候选可带声调标注（需扩展 `Candidate` 或复用 `composition` 显示） |
| 字形过滤与词库 | 宿主按 `glyph_visible` 过滤 tier 1；M5 用户词库按上屏选择自学习 | U 模式候选同样遵守 tier 0 关闭态过滤；**U 模式提交不触发 M5 学习**，避免污染用户词库 |

### 5.3 宿主可测边界与性能

- **宿主可测**：`PinyinSession` 是纯 C++ 平台无关类，宿主 `ctest` 可直接喂键序断言拆字候选、回退、退格、Enter、不学词；`tools/check_m1.py` 可加文件/数据门禁。
- **实机盲区**：候选窗带调拼音标注的显示、ReactOS 字体对扩展区汉字的渲染（`[全]` 开关 + 文津包）、双拼下 `Shift+U` 的修饰键传递（ReactOS imm32 有 CORE-19455 热键前科）——均须 owner 在 6081/6082 guest 实机裁定。
- **性能关联 DEF-033**：U 模式数据应**按需加载**（首次进入 U 模式才读）或独立轻量索引，禁止在 `scheme_instance()` 启动路径叠加新的全量构造，否则会放大 Haiku 首次打字卡顿（当前 O2 下仍有 1.3–1.5 s，DEF-033 目标 < 300 ms）。

---

## 6. 对 PLAN.md §14 U1 五项待答问题的建议答案

| 待答问题 | 调研结论 / 建议 |
|---|---|
| ① 部件拆分数据从何而来（开源部件表、授权与体积） | **`kfcd/chaizi`（CC BY 3.0，17,803 字）+ `yi-bai/ids`（MIT，Unicode 17.0）** 组合；构建期生成精简二进制，运行时独立文件、按需加载。避开 GPL 与 CC BY-NC-ND |
| ② 与现有组合串 / Enter 原文上屏 / Esc / 退格的状态机交互 | 在 `PinyinSession::feed()` 加「U 待判 → U 模式」子状态；不合法即回落普通拼音不吞键；退格到只剩 `u` 再退格退出；Enter 走 `commit_raw()`；Esc 走 `cancel()` |
| ③ 码表格式是否需要新增段或独立数据文件 | **独立文件**（如 `rospinyin-umode.dat`），`DAT-FORMAT-V2` 保持 `status: freeze`；安装器新增第 5 个 RCDATA payload 与 size+SHA-256 双校验（沿用 M4 词库链路） |
| ④ 与 M5 整句、M4 词库的先后与优先级 | U 模式是「按形查字」，与整句/词组解码正交，**不参与 M5 打分、不进用户词库**；建议排在 DEF-033 之后、M8 之前，或由 owner 独立立轮次 |
| ⑤ 宿主可测边界与 Windows-only 实机盲区 | 宿主 `ctest` 可覆盖规则/回退/状态机全部逻辑；**双拼 `Shift+U`、带调候选显示、扩展区字形 tofu** 属 guest 实机盲区，需 owner 在 6081/6082 裁定 |

### 6.1 建议 S0 澄清时一并拍板的五个子决策

1. **首版范围**：只做「部件拼音拆字」还是同时做「五笔画」？建议**先只做部件拼音**，把笔顺数据许可与 30 MB 体量风险推到二期。
2. **是否支持混输**：首版建议不做，避免拆分段歧义膨胀。
3. **引导键**：全拼 `u` 是否足够？是否预留 `Shift+U`（为 M6-F1 双拼）？
4. **候选排序**：按部件数少优先 + 常用字优先，还是按现有 `rospinyin.dat` 的 rank？建议**复用 rank**，零新增排序模型。
5. **是否与 M6-F3（v 模式符号）合并立项**：两者共享 `u/v` 引导符语义，但 M6-F3 可直接复用 P9 软键盘符号表；建议分开评估、先后落地。

---

## 7. 风险与开放问题

| 风险 | 说明 | 缓解 |
|---|---|---|
| **助记音表主观性** | 无音部首（氵/扌/讠/辶…）的助记音各家不一，用户形成习惯后难改 | 首版直接对齐搜狗官方部首表，降低迁移成本 |
| **拆字歧义与错误** | chaizi 数据含简繁混拆、异体字；chaizi-re 作者自述「拆字错误仍多」 | 构建期用 `lint.py` 类校验 + 以常用字优先 + owner 抽样校对 |
| **同音部件前缀冲突** | `u`+`shui` 既可能是「氵」也可能是「水」 | 允许一条编码对应多个拆法，候选按 rank 排序 |
| **字形 tofu** | 扩展区字即使能上屏，关闭态 tier 0 可能过滤掉；打开态需文津字体包 | 与 F 里程碑 `[快]/[全]` 开关及 P10 字体包联动，验收单写明字体前置 |
| **激活延迟** | 新增数据表若随启动全量加载，会恶化 DEF-033 | 按需加载 + 独立 SHA-256，不进 `scheme_instance()` 启动路径 |
| **上游许可核实** | rime-radical-pinyin 的 Credit 与 chaizi 源仓库许可不一致；汉典 CC0 与 Unihan 级联条款需确认 | 一切以源仓库 LICENSE 为准；不引入任何 GPL / CC BY-NC-ND 数据 |

---

## 8. 参考来源

### 官方产品文档
- 搜狗输入法官方帮助「U 模式笔画输入」：https://pinyin.sogou.com/help.php?list=3&q=8
- 搜狗输入法企业版使用说明书（PDF）：https://market-isv-1258344699.file.myqcloud.com/20220104/document/9/f271a535f1f74110df46208b75638f6a.pdf
- Microsoft 支持「Microsoft 简体中文输入法」：https://support.microsoft.com/zh-cn/windows/hardware/input-devices/microsoft-simplified-chinese-ime
- Microsoft Learn 社区「输入法中的书写怎么进行?」：https://learn.microsoft.com/zh-cn/answers/a/6553673
- Apple 官方指南「在 Mac 上使用简体拼音键入中文」：https://support.apple.com/zh-hans/guide/chinese-input-method/cimpys11836/mac

### 开源数据与方案
- `kfcd/chaizi`（CC BY 3.0）：https://github.com/kfcd/chaizi
- `yi-bai/ids`（MIT）：https://github.com/yi-bai/ids
- `Dieken/IDS`（各 IDS 数据源许可汇总）：https://github.com/Dieken/IDS
- `cjkvi/cjkvi-ids`：https://github.com/cjkvi/cjkvi-ids
- `amake/cjk-decomp`：https://github.com/amake/cjk-decomp
- `mirtlecn/chaizi-re`（GPL-3.0）：https://github.com/mirtlecn/chaizi-re
- `mirtlecn/rime-radical-pinyin`（GPL-3.0，注音规则与前缀冲突）：https://github.com/mirtlecn/rime-radical-pinyin
- `rime-ice` `radical_pinyin.schema.yaml`（`uU` 前缀与 `enable_user_dict: false`）：https://gitee.com/shbfeng/rime-ice/blob/main/radical_pinyin.schema.yaml
- `skishore/makemeahanzi`（dictionary.txt LGPL-3.0+ / graphics.txt Arphic PL）：https://github.com/skishore/makemeahanzi

### 国家标准
- 国家语委《现代汉语通用字笔顺规范》（1997）：https://www.moe.gov.cn/ewebeditor/uploadfile/2015/01/12/20150112165252956.pdf
- 《通用规范汉字笔顺规范》GF 0023—2020（2021-03-01 实施）；《汉字部件规范》GF 3001—1997（术语与粒度参考）

> **采信纪律**：检索中遇到一篇「搜狗 U 模式」第三方长文含「组策略 `.admx` 放行」「`Ctrl+Shift+I` 字符信息」「78 ms 延迟」「12 笔上限」等无法与官方文档对上的细节，**本报告未采信其数据**；微信输入法是否存在 U 模式等价入口仅找到手写找字路径，按**未证实**处理。

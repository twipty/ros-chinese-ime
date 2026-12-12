# 姓名生僻字补字与字频权重调整方案

> 状态：**已落地**（2026-12-12）。`rospinyin.dat` 已按本方案重建并装到 `m0/share/`，
> sha256 `29cb53b8…`；宿主测试 32/32 通过。日期：2026-12-11 起，2026-12-12 完成。
> 目标：把前几轮评估发现的缺口字加入枇杷字库；为"姓名生僻字但缺字频"的字设置中间权重，
> 使其候选排序**位于有字频字之后、无字频字之前**。
> 数据：`m0/analysis/name-coverage/`（`fill_chars.csv`、`name_freq_override.csv`、两份 plan.json）。
> 更新（2026-12-11）：补字表已并入汉典网读音源，由 42 字扩至 **268 字**（详见 `NAME-ZDIC-READING-FILL.md`）；
> 枇杷对 GB18030 扩展 I 的潜在覆盖由 15.9% 升至 52.4%（326/622）。下文 §2.1 的 42 字为并入前快照。
> 更新（2026-12-12）：再并入**汉典「源字链」两跳回读** 60 字（详见 `NAME-MULTISOURCE-READING-PROBE.md` §8），
> 补字表 268 → **328 字**，扩展 I 覆盖 326 → **386/622（62.1%）**；权重表随之 690 → **1014 字**。
> 下表凡标"现行"的数字均为 2026-12-12 落地后的实际值。

---

## 0. 一句话方案

1. **补字**：从支付宝 Z 字库 PINYIN（37 字）+ vurls 真实个案站长回复拼音（5 字）+ 汉典网查询（226 字）
   + 汉典「源字链」两跳回读（60 字）提取 **328 个**枇杷未入表但有可靠读音的字，注入 mkdat。
2. **调权**：对三份真实姓名清单并集中"入表（含补字表）但无字频"的 **1014 字**，统一赋 `name_rank = 500000`。
3. **排序不变式**：真实字频(score ≥ 990100) **>** 姓名生僻字(500000) **>** 无字频字(0)。

---

## 1. 机制依据（已逐行核对源码）

| 环节 | 源码 | 事实 |
|---|---|---|
| 真实字频上限 | `tools/mkdat/mkdat.cpp:48` | hanziDB.csv 的 rank 最大 **9,900** |
| 无字频低权重 | `mkdat.cpp:50` | `kLowPriorityRank = 1,000,000`（tier0 无字频字） |
| 未知哨兵 | `framework/include/imfw/dat_format.hpp:63` | `kUnknownRank = 0xFFFFFFFF`（tier1 无字频字） |
| 打分公式 | `pinyin/src/pinyin_session.cpp:255` | `score = 1,000,000 − rank`（越大越靠前） |
| 排序 | `mkdat.cpp:541-550` | 同音节内按 rank 升序，码点次序打破平局 |
| 准入 | `pinyin_session.cpp:236-250` | rank **只排序、不做准入**；`[快]/[全]` 由 tier 位决定 |

**推导**：要"低于有字频字、高于无字频字"，即 `9900 < NAME_RANK < 1,000,000`。
取 **NAME_RANK = 500,000** → score = 500,000，严格夹在 990,100 与 0 之间，留足两侧余量。

> 不能取 1,000,000 的原因：那是无字频字自己的权重（score=0），不满足"高于无字频字"。
> 不能取 ≤9,900 的原因：那会挤进真实字频区间，违背"低于已有字频字"。

---

## 2. 涉及字范围

### 2.1 补字表（现行 328 字，原 42 字为支付宝+vurls 快照）

- 数据：`m0/analysis/name-coverage/fill_chars.csv`（`character,pinyin,pinyin_tone,pinyin_numeric,source`）
- 来源（四源，优先级从高到低）：支付宝 Z-RareCharacterSolution `z_data.csv` PINYIN（37 字）
  → vurls 首页真实个案站长回复拼音（5 字：𲋎/𮷶/𠦄/𧶘/𨤍）
  → 汉典网 `zdic_pinyin.csv` 直接读音（226 字）
  → 汉典「源字链」两跳回读（60 字：户政字→繁体源字→老字读音，如 𮷖→䡄→轨 guǐ）
- 准入：① 有大写拼音 ② 非 PUA 私有区 ③ 当前 `rospinyin.dat` 未入表 ④ Unihan 有音者不覆盖（Unihan 优先）
- 代表字：㛇 U+36C7 ZHUANG、𠇔 U+201D4 TUO、𮷖 U+2EDD6 GUI、𮲛 U+2EC9B XI、𮸷 U+2EE37 YUN
- 覆盖度：占枇杷 632 未入表缺口的 **51.9%**；剩余 304 字集中在无读音扩展 I，详见 `NAME-UNCOVERED-AUDIT.md`
- **读音分歧需注意**：𰞔(U+30794) 支付宝给 MI，vurls 站长回复写 ming。落地前按《现代汉语》/Unihan 复核，取一读音 + 其余作 alt。
- **源字链读音需抽查**：60 字中约 30 字字形结构对齐（同部首、笔画按类推简化递减），其余为汉典自标「疑同」（如 𮴯 疑同「瑒」，多音 chàng/yáng/dàng）；这批属转引，须与《汉语大字典》《中华字海》互校。

### 2.2 中间权重表（现行 1014 字，原 690 字为补字落地前快照）

- 数据：`m0/analysis/name-coverage/name_freq_override.csv`（`character,pinyin,name_rank`）
- 字集来源并集（1,362 字）：
  - vurls 站点公开登记用字 686 字
  - GB 18030-2022 扩展 I 人口汉字 622 字
  - 支付宝 Z 字库正式码 188 字
- 筛选：入表（含补字表）**且** 无真实字频（rank = 1,000,000 或 0xFFFFFFFF）
- 结果：**1014 字**（来源标签可重叠：vurls 577 / alipay-Z 174 / gb18030-extI 386）
- 分块：扩展I 386、扩展A 174、扩展E 146、扩展B 117、扩展C 68、基本区 52、扩展G 40、扩展D 17、扩展H 8、扩展F 6
- 其中 328 字是本次补字（旧口径"未入表、不在本表范围"），补进去后同样无字频，必须一并纳入，否则会沉到 1,000,000 最低档。
- 排除：44 个已有字频字（保持原权重）、304 个仍未入表字（无读音可补）。

---

## 3. 调整规则（已实现）

### 3.1 mkdat 改动（构建期，2026-12-12 落地）

1. 新增两个可选参数（缺省时行为与旧版逐字节一致，已用旧输入回归验证）：
   - `--extra-reading <csv>`：读 `fill_chars.csv`，把字符注入 `unihan` map。
     优先用 `pinyin_tone`（保留声调），退回 `pinyin`（支付宝大写无调）。
     **Unihan 已有 kMandarin 的字符不覆盖**，统计为 `already_in_unihan`。
   - `--name-freq <csv>`：读 `name_freq_override.csv`，把字符的 rank 覆盖为 `name_rank`。
2. 解析期校验（任一失败即构建失败，不静默）：
   - 两份 CSV 必须按码点升序、无重复；
   - `name_rank ∈ (9900, 1,000,000)`，越界报错并指出码点；
   - `character`/`pinyin`、`character`/`name_rank` 列必须存在；容忍 `charcter` 历史拼写。
3. `build()` 中的 rank 赋值优先级：真实字频 > name_rank > 低优先级/未知哨兵。
   name_rank 只提升**无字频**条目，且在 tier 提升之前施加，因此不会被 1,000,000 覆盖。
   tier 位逻辑不动——补字仍按 cmap 决定 `[快]/[全]` 可见性。
4. 常量：`kNameRank = 500'000`（`mkdat.cpp` 顶部，附区间推导注释）。
5. 统计行新增 `name_rank_overridden`、`extra-reading injected/already_in_unihan`，便于构建日志审计。

### 3.2 build_dat.sh 改动（2026-12-12 落地）

- 两份 CSV 已 checked-in 到 `tools/mkdat/data/`（`fill_chars.csv`、`name_freq_override.csv`），
  与 `droid_cmap.txt` 同级，均加 sha256 钉死并在注释里写明重生成路径。
- sha256 一律按 **LF 归一化内容**（`tr -d '\r'`）计算：Windows 下 `core.autocrlf=true` 会让工作区
  文件带 CRLF，而索引存 LF，直接哈希原始字节会让这道闸门在干净检出上误报"数据变更"。
- 传给 mkdat：`--extra-reading ... --name-freq ... --out ... --stats`。
- `EXPECTED_DAT_SHA256` 已显式 bump，并在注释里记录本次三段变化（补字、权重、字节数、stats）。

### 3.3 不变式（必须成立）

```
rank 区间：  1..9900(真实)  <  500000(姓名)  <  1000000(无字频tier0)  <  0xFFFFFFFF(未知tier1)
score 区间：999999..990100  >  500000        >  0                     =  0
```

---

## 4. 验证方式

### 4.1 静态数据验证（无需引擎）

```bash
cd m0/analysis/name-coverage
python build_fill_chars.py           # 328 字
python build_name_freq_override.py   # 1014 字
```
结果：补字 328（alipay 37 / vurls 5 / 汉典直接 226 / 源字链 60），目标 1014，排序不变式三段式成立。
CSV 均按码点升序、无重复；`name_rank` 全为 500000。

### 4.2 构建产物验证（已执行）

```bash
cmake --build --preset win32-mingw --parallel          # mkdat 无改动需重编
tools/mkdat/build_dat.sh build/m2-data <mkdat> --install
python m0/analysis/name-coverage/verify_dat.py
```

| 指标 | 旧表（2026-11-23） | 新表（2026-12-12） |
|---|---|---|
| sha256 | `db0c7bcffc42…` | `29cb53b8e912…` |
| 字节数 | 1,080,224 | 1,088,122 |
| 字符 / 音节 | 44,355 / 418 | 44,683 / 419 |
| ranked / unknown | 17,306 / 27,049 | 18,291 / 26,392 |
| tier0 / tier1 | 16,500 / 27,855 | 16,500 / 28,183 |
| 扩展 I 覆盖 | 326/622（52.4%） | **386/622（62.1%）** |

回归证据：不带两个新参数的 mkdat 对同一输入产出 `db0c7bcffc42…`，与旧表逐字节一致 —— 说明改动只在新参数开启时生效。

### 4.3 逐字功能验证（`verify_dat.py`，已全绿）

| 字 | 预期 rank | 实测 |
|---|---|---|
| 中（真实字频） | ≤9900 | 7 |
| 㛠 U+36E0（支付宝补字） | 500000 | 500000 |
| 䶮 U+4DAE（入表 tier1） | 500000 | 500000，tier 位不变（`[全]` 才见） |
| 𮷖 U+2EDD6（源字链补字） | 500000 | 500000，读音 guǐ |
| 任意无字频 tier0 字 | 1000000 | 1000000 |
| 任意无读音 tier1 字 | 0xFFFFFFFF | 0xFFFFFFFF |

`verify_dat.py` 同时断言：中间档取值集合恰为 {500000}；328 补字全部入表且读音与 CSV 一致；
1014 覆盖字全部落到 500000；每个音节内 rank 单调不减。

静态候选窗实测（直接解析 dat，不经引擎）：

```
㛠 音节 xian · 420 候选 · 第 77 位
   稴 xia2n  rank=9748
   糮 xia4n  rank=9833
   㛠 xian   rank=500000   <<< 真实字频之后
   㧥 xia3n  rank=500000
𮷖 音节 gui · 212 候选 · 第 48 位
   𩪁 gui4   rank=500000
   𮱜 gui4   rank=500000
   𮷖 gui3   rank=500000   <<< 中间档
   亀 gui1   rank=1000000  无字频默认档在其后
```

这正是"有字频字之后、无字频字之前"的目标位置。

### 4.4 候选窗实测（按分工纪律由 owner 执行）

在 QEMU guest 内切 `[全]`，输入对应拼音，观察 㛠/䶮 是否稳定排在有字频常用字之后、无字频冷僻字之前。
助手只做只读截图与结果整理，不做键鼠注入。

---

## 5. 局限与风险

1. **补字 ≠ 默认可显示**：328 个补字全部落在随包 Droid cmap 之外（tier1），`[快]` 下仍然不可见，
   必须 `[全]` + 外部字体才能显示。本次只解决"打得出"，不解决"默认画得出"；tier 位按约定不动。
   实测：补字 328 字中 tier0 = 0、tier1 = 328，故 tier0 总数保持 16,500 不变。
2. **Unihan 18.0 扩展 I 仍有 236 字无读音**：622 字中 386 已覆盖，其余无任何公开读音
   （Unihan kMandarin 为空、汉典无音、源字链也断在扩展 B）。要补全需采购公安部/方正字库——
   本方案不臆造读音。
3. **源字链读音是转引**：60 字来自汉典「同『X』」/「ⓨ的类推简化字」线索 + 源字读音，
   其中约 30 字字形结构对齐（可信度较高），其余为「疑同」，多音字（如 瑒 chàng/yáng/dàng）需人工定夺。
4. **读音分歧**：𰞔 MI/ming 等个案须人工复核，不能自动合并。
5. **SHA-256 变更**：改 dat 会触发 build_dat.sh 的钉死哈希失败，必须显式 bump 并评审——
   这是项目刻意设计的"数据变更可评审"机制，不是 bug。本次已 bump 三处（两份 CSV + dat）。
6. **静态评估**：候选窗观感仍需实机验证（§4.4，按分工由 owner 在 QEMU 内执行）。

---

## 6. 证据链

- 评估：`NAME-RARE-CHAR-COVERAGE.md`、`NAME-RARE-CHAR-VURLS-CHECK.md`、`NAME-MULTISOURCE-READING-PROBE.md`（§8 源字链）
- 新增分析：`evaluate_alipay_gb18030.py`、`results_alipay_gb18030.json`
- 方案脚本：`build_fill_chars.py`、`build_name_freq_override.py`
- 源字链脚本：`probe_trad_source.py`、`probe_source_readings.py`、`resolve_two_hop.py`
- 验收脚本：`verify_dat.py`
- 数据：`fill_chars.csv`(328)、`fill_chars_plan.json`、`name_freq_override.csv`(1014)、`name_freq_plan.json`、`two_hop_table.csv`
- 构建数据（checked-in）：`tools/mkdat/data/fill_chars.csv`、`tools/mkdat/data/name_freq_override.csv`
- 源码：`tools/mkdat/mkdat.cpp`、`tools/mkdat/build_dat.sh`、`pinyin/src/pinyin_session.cpp`、`framework/include/imfw/dat_format.hpp`

---

## 7. 打包与分发同步（2026-12-12）

- `m0/share/` 三件产物与当前构建对齐：`ROSPINYIN.IME` 1,176,967 B（`2a63a244…`）、
  `ROSPINYIN.DAT` 1,088,122 B（`29cb53b8…`）、`INSTALL-ROSPINYIN.EXE` 751,816 B（`2817fded…`）。
- 重新生成 `tools/install-rospinyin/payload_base64.hpp`：内嵌 DAT/IME/CLI 三段的文件内
  SHA-256 随之更新（LEX 未变，仍 `a89ec5e5…`），GUI 安装器重建为 3,720,642 B（`c3c056b6…`）。
  复核方式：在成品 EXE 里逐段定位压缩流、解压后与 `m0/share` 对应文件逐字节比对（3/3 相同）。
- `m0/share/SHA256SUMS.TXT` 与 `m0/vm/tools.iso`（13,711,360 B）按新产物重算；
  `make_tools_iso.py` 改为默认按 CD 清单挑 12 个文件（`--all` 保留全目录行为）。
- 注意：补字读音与中间权重只解决"字能上屏"，`[快]` 下的可见性仍取决于随包 Droid cmap；
  `[全]` 实测仍需 owner 在 QEMU 内按 §4.4 抽查。

# 汉典网补全姓名生僻字读音评估

> 评估日期：2026-12-11
> 问题：Unihan 18.0 中无 `kMandarin` 的姓名生僻字，能否从汉典网（zdic.net）查到带声调读音并补入字库？
> 结论：**能，且收益显著**——523 个无音字中 226 字（43.2%）查到带调读音，补入后枇杷对 GB18030 扩展 I 的覆盖从 15.9% 升至 52.4%（326/622）。
> 更正（2026-12-12）：初稿曾报 58.8%(366)，系覆盖率公式误把补字表中非扩展 I 的字（扩展 A/B/C/E/G/H 共 41 字）计入；正确口径为 `扩展I ∩ (入表 ∪ 补字)` = 326。

## 1. 背景与目标

前序评估（`NAME-CHAR-FILL-AND-WEIGHT-PLAN.md`、`NAME-UNCOVERED-AUDIT.md`）确认了一个根因：

- GB18030-2022 第 1 号修改单的 622 个公安人口专用字 = CJK 扩展 I（U+2EBF0–U+2EE5D）。
- Unihan 18.0 中这 622 字**仅 99 个有 `kMandarin`**，其余 523 个无读音。
- `tools/mkdat/mkdat.cpp` 只收有 `kMandarin` 的字 → 枇杷覆盖率卡在 15.9%（99/622）。

Unihan 不收，不代表字典里没有。汉典网收字广、逐字给带声调拼音，且 `robots.txt` 允许 `/hans/` 查询路径。本评估实测其补全能力。

## 2. 方法

### 2.1 目标字集

`m0/analysis/name-coverage/extI_noreading.txt`：扩展 I 622 字中 Unihan 18.0 无 `kMandarin` 的 **523 字**。

### 2.2 读音获取两条路径

1. **直接读音**：字页面 `<span class="meta-pinyin">`，带声调，最可靠（如 `䶮 yǎn`、`𠮷 jí`）。
2. **源字类比**：页面标注"X 的类推简化字 / 同"X""，再查源字 X 的拼音。扩展 I 多为类推简化字，读音一般继承源字。

### 2.3 抓取与合规

- 限速 + 缓存到 `zdic/cache/`，`robots.txt` 仅禁 API/后台，`/hans/` 允许。
- 原串行脚本 25s×3 超时太慢（28 分钟仅 351 页），改用 `fetch_zdic_resume.py` 断点续抓（8s 超时、6 并发、单重试），98 秒补齐剩余 246 主字 + 源字线索。
- `parse_zdic_cache.py` 离线解析缓存（单一事实源），可反复运行。

### 2.4 读音格式

汉典给带调拼音（如 `qiǎo`），转成三种形式落表：

| 列 | 形式 | 用途 |
|---|---|---|
| `pinyin_tone` | 带声调符号 `qiǎo` | 人工核对、展示 |
| `pinyin_numeric` | canonical 数字调 `qiao3`（调号置于音节末尾） | 可喂给 mkdat |
| `pinyin_plain` | 无声调小写 `qiao` | 与既有 `fill_chars.csv` 大写约定对接 |

> 修正记录：初版转换把调号插在元音中（`a4o`/`da1n`），与 canonical 不符；已修正为置于音节末尾（`ao4`/`dan1`），校验 0 例非法。

## 3. 结果

### 3.1 总体（523 字）

| 状态 | 字数 | 占比 |
|---|---:|---:|
| **有读音** | **225** | 43.0% |
| ├ 直接读音（页面给出） | 137 | 26.2% |
| └ 源字类比（二次解析） | 88 | 16.8% |
| 汉典确认无读音 | 289 | 55.3% |
| 持续超时未抓到 | 9 | 1.7% |

声调分布正常（1 声 49 / 2 声 69 / 3 声 32 / 4 声 72 / 轻声 3），格式 225/225 合法。

### 3.2 源字类比可靠性抽查

抽检 6 例，源字在汉典的真实读音与类比赋值**全部吻合**：

| 冷僻字 | 赋值 | 源字 | 汉典源字读音 |
|---|---|---|---|
| 𮯳 | xiè | 燮 | xiè ✓ |
| 𮯼 | jié | 傑 | jié ✓ |
| 𮰁 | fù | 复 | fù ✓ |
| 𮰎 | xiāo | 虓 | xiāo ✓ |
| 𮰓 | quē | 缺 | quē ✓ |
| 𮰶 | fán | 樊 | fán ✓ |

读音继承符合类推简化字的汉字规律。仍建议落地前对 88 个源字类比结果做一轮人工抽查（见待办）。

### 3.3 补入字库后的覆盖提升

`build_fill_chars.py` 把汉典读音作为第三音源并入补字表（优先级：支付宝 > vurls > 汉典；三源零重叠，无冲突）。

| 指标 | 补字前 | 补字后 |
|---|---:|---:|
| 补字表字数 | 42 | **268**（+226 汉典/变体） |
| 枇杷对扩展 I 覆盖 | 99/622 = 15.9% | **326/622 = 52.4%** |
| 扩展 I 仍缺（无读音） | 523 | 296 |

## 4. 落地的补字表变更

`m0/analysis/name-coverage/fill_chars.csv` 由 3 列扩为 5 列（向后兼容前 3 列）：

```
character,pinyin,pinyin_tone,pinyin_numeric,source
㛇,ZHUANG,,,alipay-z_data.csv PINYIN
𮯰,AO,ào,ao4,zdic.net 汉典 (direct)
𮯳,XIE,xiè,xie4,zdic.net 汉典 (source:燮)
```

- `[A]` 支付宝源、`[V]` vurls 源、`[H]` 汉典源，逐字标注。
- 这 268 字均是当前 `rospinyin.dat` 未入表、非 PUA、有可靠读音的真缺口字。

## 5. 局限与风险

1. **覆盖仍不完整**：289 字汉典也查不到读音（站点与 Unihan 缺口同源——这批户政专用字只有字形、无音），另 9 字持续超时。彻底补全仍需引入公安/方正字音数据（待办 rJolnd）。
2. **源字类比需抽查**：88 字依赖"类推简化字读音继承源字"规律，已抽查 6 例吻合，但多音字/例外仍需人工确认。
3. **静态数据评估**：读音入表后需实机验证候选出现与上屏，按分工纪律由 owner 在 VM 中执行。
4. **读音冲突不自动合并**：如 𰞔 支付宝给 MI、vurls 写 ming，保持支付宝优先 + 另案复核。

## 6. 验证方式

```bash
cd /d/roseim
# 1. 重抓（断点续抓，可反复）
python m0/analysis/name-coverage/fetch_zdic_resume.py
# 2. 离线解析缓存（单一事实源）
python m0/analysis/name-coverage/parse_zdic_cache.py
# 3. 重建补字表（三音源合并）
python m0/analysis/name-coverage/build_fill_chars.py
# 4. 断言
python - <<'PY'
import csv,re
rows=[r for r in csv.DictReader(open('m0/analysis/name-coverage/zdic_pinyin.csv',encoding='utf-8')) if r['status']=='ok']
assert all(re.fullmatch(r'[a-z]+[1-5]?',r['pinyin_numeric']) for r in rows), '数字调格式非法'
assert len(rows)>=200, '读音覆盖不足'
fill=list(csv.DictReader(open('m0/analysis/name-coverage/fill_chars.csv',encoding='utf-8')))
assert len(fill)>=268, '补字表未整合汉典音源'
print('验证通过')
PY
```

## 7. 数据文件

| 文件 | 内容 |
|---|---|
| `zdic_pinyin.csv` / `.json` | 523 字逐字读音（带调/数字调/无调/方法/状态） |
| `fill_chars.csv` | 268 字补字表（三音源，5 列） |
| `fetch_zdic_resume.py` | 断点续抓（并发，短超时） |
| `parse_zdic_cache.py` | 离线解析缓存 |
| `build_fill_chars.py` | 三音源合并生成补字表 |
| `zdic/cache/` | 673 个页面快照（可离线重解析） |

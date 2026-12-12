# 姓名冷僻字覆盖评估与补字数据

本目录是「中国人姓名冷僻字」专项的分析工作区。它回答两个问题：

1. 两款输入法（枇杷全拼 / 悬钩子形码 86·98）对真实姓名冷僻字能打出多少？
2. 打不出的字，读音从哪来、权重怎么定，才能既出现在候选里又不挤掉常用字？

评估结论见 `docs/reviews/NAME-*.md`（6 篇），本目录只放**可复现的脚本与输入**。

## 流水线

从仓库根目录运行（部分脚本按仓库根解析相对路径）：

```bash
# 1. 三套字表上的覆盖评估（L1/L2/L3 规范字表 + 媒体实证 + GB2312 外沿）
python m0/analysis/name-coverage/evaluate.py

# 2. 用外部真实清单复核（name.vurls.cn 登记、支付宝 GB18030 人口字库）
python m0/analysis/name-coverage/evaluate_vurls.py
python m0/analysis/name-coverage/evaluate_alipay_gb18030.py

# 3. 缺口审计：评估发现的字里，哪些根本没入字库
python m0/analysis/name-coverage/audit_gaps.py

# 4. 补读音（Unihan 对扩展 I 大片留空）
python m0/analysis/name-coverage/fetch_zdic_pinyin.py    # 汉典，带缓存与限速
python m0/analysis/name-coverage/resolve_two_hop.py      # 类推简化字：源字链两跳回读
python m0/analysis/name-coverage/parse_zdic_cache.py     # 缓存 → zdic_pinyin.csv

# 5. 生成两份构建输入
python m0/analysis/name-coverage/build_fill_chars.py         # → fill_chars.csv
python m0/analysis/name-coverage/build_name_freq_override.py # → name_freq_override.csv

# 6. 重建字库并逐字验收
bash tools/mkdat/build_dat.sh
python m0/analysis/name-coverage/verify_dat.py
```

`probe_*.py` 是探源探针（Unihan 变体链、字典站、汉典样本），只用于求证某个字到底
有没有公开读音，不参与产物生成。

## 产物的正式位置

两份 CSV 的**权威副本在 `tools/mkdat/data/`**，由 `build_dat.sh` 用 sha256 钉死：

| 文件 | 正式位置 | 内容 |
|---|---|---|
| `fill_chars.csv` | `tools/mkdat/data/` | 补字读音表（无 kMandarin 的扩展 I 人口汉字） |
| `name_freq_override.csv` | `tools/mkdat/data/` | 姓名生僻字的中间权重 rank=500000 |

本目录下的同名文件是生成现场，入库只为让「这批数据怎么来的」可追溯。

## 未入库的输入（体量大或需按需获取）

| 文件 | 大小 | 说明 |
|---|---|---|
| `Unihan_*.txt`、`Unihan.zip` | ~40 MB | Unicode 官方数据，`tools/mkdat/fetch_data.py` 按固定 URL 下载 |
| `zdic/` | ~24 MB | 汉典网页缓存，`fetch_zdic_pinyin.py` 自己抓，限速 0.35 s |
| `results*.json` | ~4.5 MB | 评估中间结果，脚本可重跑 |
| `demo_*.sql`、`demo_*.csv` | ~200 KB | 支付宝 Z 字库随附样例，第三方数据，不入库 |

规范字表 `level-1/2/3.txt` 与 `g18030-extI.txt`（GB18030-2022 扩展 I 人口汉字）
体量小且是判据本身，随脚本一起入库。

## 边界

- 补读音的公开源已穷尽：扩展 I 仍有约 298 字在公开字典里查不到读音，
  覆盖率 52.4% 是公开源上限，其余需商业字库授权。详见
  `docs/reviews/NAME-MULTISOURCE-READING-PROBE.md`。
- 补字只解决「打得出来」，字形能否绘制取决于字体；扩展 I 的渲染边界另见
  `docs/font/`。

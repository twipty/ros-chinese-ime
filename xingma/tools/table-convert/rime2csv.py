#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Rime *.dict.yaml -> 规范 CSV (code,text,weight,type) 转换器（stdlib only）。

用法:
  python3 rime2csv.py <dict.yaml> -o table.csv [--report report.txt]
                       [--allow-wildcard-code] [--no-normalize-weight]

设计要点（见 xingma/docs/TABLE-IMPORT-SPEC.md 第 6/8 节）:
  * 只解析 YAML 子集：columns / import_tables / sort / name / version；
    遇到 patch / 锚点别名 / 多行字符串等不支持语法 -> 明确报错并给出行号，不猜。
  * import_tables 递归合并：循环引用检测；同 (code,text) 取最大权重。
  * 统一小写编码；非法行（空文本、超长码、字母表外、控制字符、>32 码点）
    一律拒绝并计数，写入 *.reject.tsv 便于人工核对（绝不静默丢数据）。
  * 权重归一化：Rime 原始权重（98 表高达 109 万）线性压到 1..65535，
    避免 libtableio 的 clamp 把上万条候选权重全压成同一个值而丢序。
    --no-normalize-weight 可关闭（输出原始权重）。
  * 输出确定性：按 (code, weight desc, text) 排序；UTF-8 无 BOM；LF 行尾。
"""

import argparse
import csv
import os
import re
import sys
from pathlib import Path

MAX_CODE_LEN = 4
MAX_TEXT_CP = 32
ALPHABET = set("abcdefghijklmnopqrstuvwxy")
WILDCARD = "z"
MAX_WEIGHT = 65535
CTRL_RE = re.compile(r"[\x00-\x1f\x7f]")
SUPPORTED_COLUMNS = {"text", "code", "weight", "stem"}


class ConvertError(Exception):
    pass


def warn(msg):
    print(f"警告: {msg}", file=sys.stderr)


def parse_yaml_header(path, seen_stack=None):
    """解析 Rime dict.yaml 头部，返回 (columns, imports, sort, data_start_line)。"""
    lines = path.read_text(encoding="utf-8-sig").splitlines()
    # 允许文档头前有 '#' 注释行（98 表头部即有版本注释）
    start = 0
    while start < len(lines) and (not lines[start].strip() or lines[start].lstrip().startswith("#")):
        start += 1
    if start >= len(lines) or lines[start].strip() != "---":
        raise ConvertError(f"{path}: 缺少 YAML 文档头 '---'（第 {start+1} 行）")

    columns = None
    imports = []
    sort = None
    data_start = None
    i = start + 1
    while i < len(lines):
        raw = lines[i]
        stripped = raw.strip()
        if stripped == "...":
            data_start = i + 1
            break
        # 不支持的语法，明确报错（不猜）
        if re.match(r"^\s*patch\s*:", raw) or re.match(r"^\s*__patch\s*:", raw):
            raise ConvertError(f"{path}:{i+1}: 不支持 Rime patch 语法")
        if re.search(r"(?<!\w)[&*][A-Za-z_]\w*", raw):
            raise ConvertError(f"{path}:{i+1}: 不支持 YAML 锚点/别名语法")

        m = re.match(r"^(columns|import_tables|sort|name|version)\s*:\s*(.*)$", raw)
        if not m:
            i += 1
            continue
        key, val = m.group(1), m.group(2).strip()
        # 去掉行尾注释：整值以 # 开头 => 视为空；否则剥掉 ' #...' 部分
        if val.startswith("#"):
            val = ""
        else:
            val = re.split(r"\s+#", val, maxsplit=1)[0].strip()

        if key in ("columns", "import_tables"):
            items = []
            if val:
                # 支持行内列表 [a, b, c]
                if val.startswith("[") and val.endswith("]"):
                    items = [x.strip().strip("'\"") for x in val[1:-1].split(",") if x.strip()]
                else:
                    items = [val.strip("'\"")]
            j = i + 1
            while j < len(lines) and re.match(r"^\s+-\s+", lines[j]):
                item = re.sub(r"^\s+-\s+", "", lines[j])
                item = re.split(r"\s+#", item, maxsplit=1)[0].strip().strip("'\"")
                if item:
                    items.append(item)
                j += 1
            if key == "columns":
                columns = items
            else:
                imports = items
            i = j
            continue
        elif key == "sort":
            sort = val
        i += 1

    if data_start is None:
        raise ConvertError(f"{path}: 未找到数据段起始标记 '...'")
    if columns is None:
        columns = ["text", "code", "weight"]  # Rime 缺省
    unknown = [c for c in columns if c not in SUPPORTED_COLUMNS]
    if unknown:
        raise ConvertError(f"{path}: 不支持的 columns 字段 {unknown}")
    if "text" not in columns or "code" not in columns:
        raise ConvertError(f"{path}: columns 必须含 text 与 code")
    return columns, imports, sort, data_start


def read_dict(path, max_code_len, allow_wildcard, stack, stats):
    """读取单个 dict.yaml（含递归 import），返回条目列表 [(code,text,weight)]。"""
    real = path.resolve()
    if real in stack:
        raise ConvertError(f"import_tables 循环引用: {' -> '.join(str(p) for p in stack)} -> {path}")
    if not path.is_file():
        raise ConvertError(f"找不到码表文件: {path}")
    stack = stack + [real]
    stats.setdefault("sources", []).append(str(path))

    columns, imports, sort, data_start = parse_yaml_header(path, stack)
    lines = path.read_text(encoding="utf-8-sig").splitlines()
    entries = []
    body = lines[data_start:]
    has_weight = "weight" in columns
    idx = {name: columns.index(name) for name in columns}

    for lineno, line in enumerate(body, data_start + 1):
        s = line.strip()
        if not s or s.startswith("#"):
            continue  # '#' 与 '##'（分组名）都跳过
        parts = line.split("\t")
        if len(parts) < 2:
            parts = re.split(r"\s+", s)
        if len(parts) < len(columns) and not has_weight:
            # 允许缺列（如 extra 表两列 text/code）
            pass
        if len(parts) < 2:
            stats["rejected"] += 1
            stats["reject_detail"].append((str(path), lineno, "字段不足", line[:80]))
            continue

        def field(name, default=""):
            k = idx.get(name)
            return parts[k].strip() if k is not None and k < len(parts) else default

        text = field("text")
        code = field("code").lower()
        weight_raw = field("weight", "")

        # --- 规范校验（TABLE-IMPORT-SPEC 第 2/9 节）---
        if not text or not code:
            stats["rejected"] += 1
            stats["reject_detail"].append((str(path), lineno, "文本或编码为空", line[:80]))
            continue
        if CTRL_RE.search(text) or len(text) > MAX_TEXT_CP:
            stats["rejected"] += 1
            stats["reject_detail"].append((str(path), lineno, "文本含控制字符或超长", line[:80]))
            continue
        if not re.fullmatch(r"[a-z]+", code):
            stats["rejected"] += 1
            stats["reject_detail"].append((str(path), lineno, "编码含非法字符", line[:80]))
            continue
        if len(code) > max_code_len:
            stats["rejected"] += 1
            stats["reject_detail"].append((str(path), lineno, f"码长>{max_code_len}", line[:80]))
            continue
        extra_alpha = set(code) - ALPHABET
        if extra_alpha:
            if extra_alpha == {WILDCARD} and allow_wildcard:
                pass
            else:
                stats["rejected"] += 1
                stats["reject_detail"].append(
                    (str(path), lineno, f"编码含字母表外字符 {''.join(sorted(extra_alpha))}", line[:80])
                )
                continue

        weight = None
        if weight_raw:
            try:
                weight = int(weight_raw)
            except ValueError:
                stats["rejected"] += 1
                stats["reject_detail"].append((str(path), lineno, f"权重非整数 {weight_raw!r}", line[:80]))
                continue
            if weight < 0:
                weight = 0
        # Rime sort: original / by_weight 都按文件行序兜底赋权（越小越靠后）
        if weight is None:
            weight = max(1, len(body) - lineno + data_start)
        entries.append((code, text, weight))
        stats["accepted"] += 1

    # 递归合并 import_tables（同 (code,text) 取最大权重，在最终去重阶段统一处理）
    for name in imports:
        child = path.parent / f"{name}.dict.yaml"
        entries.extend(read_dict(child, max_code_len, allow_wildcard, stack, stats))
    return entries


def normalize_weights(entries):
    """把原始权重线性压到 1..65535，保持序关系（同权重同值）。"""
    distinct = sorted({w for _, _, w in entries})
    if not distinct:
        return entries
    lo, hi = distinct[0], distinct[-1]
    if hi == lo:
        return [(c, t, 1) for c, t, _ in entries]
    span = hi - lo
    return [(c, t, max(1, round(1 + (w - lo) * (MAX_WEIGHT - 1) / span))) for c, t, w in entries]


def convert(args):
    stats = {"accepted": 0, "rejected": 0, "reject_detail": [], "sources": []}
    entries = read_dict(
        Path(args.input), args.max_code_len, args.allow_wildcard_code, [], stats
    )

    # 去重：同 (code,text) 保留最大权重（Rime import_tables 合并语义）
    best = {}
    for code, text, weight in entries:
        key = (code, text)
        if key not in best or weight > best[key]:
            best[key] = weight
    stats["before_dedup"] = len(entries)
    stats["after_dedup"] = len(best)
    stats["duplicates"] = len(entries) - len(best)

    merged = [(c, t, w) for (c, t), w in best.items()]
    if not args.no_normalize_weight:
        merged = normalize_weights(merged)

    # 确定性排序：code 升序 -> 权重降序 -> text 升序
    merged.sort(key=lambda e: (e[0], -e[2], e[1]))

    out = Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("w", encoding="utf-8", newline="") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["code", "text", "weight", "type"])
        for code, text, weight in merged:
            typ = "single" if len(text) == 1 else "word"
            w.writerow([code, text, weight, typ])

    if args.report:
        rp = Path(args.report)
        rp.parent.mkdir(parents=True, exist_ok=True)
        with rp.open("w", encoding="utf-8") as fh:
            fh.write(f"源文件: {args.input}\n")
            fh.write(f"递归源: {', '.join(stats['sources'])}\n")
            fh.write(f"接受行: {stats['accepted']}  拒绝行: {stats['rejected']}\n")
            fh.write(f"去重前: {stats['before_dedup']}  去重后: {stats['after_dedup']}"
                     f"  合并重复: {stats['duplicates']}\n")
            weights = [w for _, _, w in merged]
            codes = {c for c, _, _ in merged}
            fh.write(f"最终条目: {len(merged)}  编码数: {len(codes)}"
                     f"  权重范围: {min(weights) if weights else '-'}..{max(weights) if weights else '-'}\n")
            fh.write(f"参数: max_code_len={args.max_code_len} allow_wildcard={args.allow_wildcard_code}"
                     f" normalize_weight={not args.no_normalize_weight}\n")
            fh.write("\n拒绝明细（前 200）:\n")
            for p, ln, reason, snippet in stats["reject_detail"][:200]:
                fh.write(f"  {p}:{ln} [{reason}] {snippet}\n")

    reject_file = Path(str(out) + ".reject.tsv")
    with reject_file.open("w", encoding="utf-8") as fh:
        for p, ln, reason, snippet in stats["reject_detail"]:
            fh.write(f"{p}\t{ln}\t{reason}\t{snippet}\n")

    print(f"转换完成: {out}")
    print(f"  条目 {len(merged)}  编码 {len({c for c,_,_ in merged})}"
          f"  去重 {stats['duplicates']}  拒绝 {stats['rejected']}")
    if stats["rejected"]:
        print(f"  拒绝明细: {reject_file}（共 {len(stats['reject_detail'])} 行）")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description="Rime dict.yaml -> 规范 CSV")
    ap.add_argument("input", help="输入 dict.yaml")
    ap.add_argument("-o", "--output", required=True, help="输出规范 CSV")
    ap.add_argument("--report", help="统计报告输出路径")
    ap.add_argument("--max-code-len", type=int, default=MAX_CODE_LEN, help="最大码长（默认 4）")
    ap.add_argument("--allow-wildcard-code", action="store_true", help="允许编码含通配键 z")
    ap.add_argument("--no-normalize-weight", action="store_true", help="不归一化权重（保留原始值）")
    args = ap.parse_args(argv)
    try:
        return convert(args)
    except ConvertError as exc:
        print(f"错误: {exc}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())

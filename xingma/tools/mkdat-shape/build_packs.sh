#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# RosXingMa 可选数据包一键构建：fetch -> convert -> make_pack -> verify
# 用法（Git Bash / Linux 均可）:
#   bash xingma/tools/mkdat-shape/build_packs.sh [--version 1.0.0] [--only shape86]
#                                                 [--offline] [--no-zip]
#
# 产物: xingma/dist/RosXingMa-Pack-<Name>-v<Version>.{zip,zip.sha256}
# 所有写入（含上游缓存）均限制在 xingma/ 内
# 规范见 xingma/docs/DATA-PACK-SPEC.md 第 5 节。
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
XINGMA="$ROOT/xingma"
PYTHON="${PYTHON:-python3}"
VERSION="1.0.0"
ONLY=""
OFFLINE=""
ZIP="--zip"

die() { printf '错误: %s\n' "$*" >&2; exit 2; }

while [[ $# -gt 0 ]]; do
    case "$1" in
        --version) VERSION="$2"; shift 2 ;;
        --only) ONLY="$2"; shift 2 ;;
        --offline) OFFLINE="--offline"; shift ;;
        --no-zip) ZIP=""; shift ;;
        -h|--help) sed -n '2,9p' "$0"; exit 0 ;;
        *) die "未知参数: $1" ;;
    esac
done

# 校验 Python 与工具文件
command -v "$PYTHON" >/dev/null 2>&1 || die "找不到 Python: $PYTHON"
FETCH="$SCRIPT_DIR/fetch_tables.py"
MAKEPACK="$SCRIPT_DIR/make_pack.py"
RIME2CSV="$SCRIPT_DIR/../table-convert/rime2csv.py"
[[ -f "$FETCH" && -f "$MAKEPACK" && -f "$RIME2CSV" ]] || die "工具脚本缺失"

FETCH_ARGS=(--root "$XINGMA")
[[ -n "$ONLY" ]] && FETCH_ARGS+=(--only "$ONLY")
[[ -n "$OFFLINE" ]] && FETCH_ARGS+=("$OFFLINE")

echo "== [1/3] 拉取并校验上游码表 =="
"$PYTHON" "$FETCH" "${FETCH_ARGS[@]}"

echo "== [2/3] 转换为规范 CSV =="
UPSTREAM="$XINGMA/build/upstream"
BUILD="$XINGMA/build"
DIST="$XINGMA/dist"
declare -A PACK_NAME=( [shape86]=Shape86 [shape98]=Shape98 )
declare -A MAIN_DICT=( [shape86]=wubi86_jidian.dict.yaml [shape98]=wubi98_U.dict.yaml )

for id in shape86 shape98; do
    [[ -n "$ONLY" && "$ONLY" != "$id" ]] && continue
    src="$UPSTREAM/$id/${MAIN_DICT[$id]}"
    [[ -f "$src" ]] || die "缺少上游表: $src"
    "$PYTHON" "$RIME2CSV" "$src" -o "$BUILD/$id.csv" --report "$BUILD/$id.convert-report.txt"
done

echo "== [3/3] 生成数据包并校验 =="
for id in shape86 shape98; do
    [[ -n "$ONLY" && "$ONLY" != "$id" ]] && continue
    pack_dir="$XINGMA/packs/$id"
    out_dir="$DIST/RosXingMa-Pack-${PACK_NAME[$id]}-v$VERSION"
    MAKE_ARGS=()
    [[ -n "$ZIP" ]] && MAKE_ARGS+=("$ZIP")
    "$PYTHON" "$MAKEPACK" build --pack "$pack_dir" --csv "$BUILD/$id.csv" \
        --out "$out_dir" --version "$VERSION" "${MAKE_ARGS[@]}"
    "$PYTHON" "$MAKEPACK" verify --dir "$out_dir"
done

echo "完成。所有数据包已生成并通过校验。"

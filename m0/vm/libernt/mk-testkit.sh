#!/usr/bin/env bash
# 刷新 guest 侧测试工具链（m0/share/testbat + m0/share/pkg）并生成 MANIFEST.TXT。
# 脚本本体手工维护；本脚本只负责把「当前构建产物」铺进分发目录并出清单。
set -euo pipefail

REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
# DEF-020 M5: the clone profile has its own HTTP root (m0/share-clone, port
# 8001). 6084 is the owner's machine; agent runs must pass SHARE=.../share-clone
# and never touch the default share. Default stays the historical one.
SHARE="${SHARE:-$REPO/m0/share}"
PKG="$SHARE/pkg"
KIT="$SHARE/testbat"
KIT_SRC="$REPO/m0/vm/libernt/testbat"
ISO_DIR="${ISO_DIR:-/home/twipty/.workbuddy/tmp/iso}"

mkdir -p "$PKG" "$KIT"
# 脚本源在 m0/vm/libernt/testbat（改动只改那里），分发目录是 HTTP 根下的 testbat。
cp -f "$KIT_SRC"/*.bat "$KIT_SRC"/README.md "$KIT"/

copy() { # copy <src> <dst-name>
    if [ ! -f "$1" ]; then
        echo "[kit] MISSING $1" >&2
        return 1
    fi
    if [ "$(readlink -f "$1")" = "$(readlink -f "$PKG/$2")" ]; then
        return 0  # already the staged copy (clone keeps dat under pkg/)
    fi
    cp -f "$1" "$PKG/$2"
    printf '[kit] %-24s %12s B\n' "$2" "$(stat -c%s "$1")"
}

copy_data() { # copy_data <name>: 6084 keeps data at share root, clone at pkg/
    local src="$SHARE/$1"
    [ -f "$src" ] || src="$PKG/$1"
    copy "$src" "$1"
}

copy "$REPO/build-cross/tools/install-rospinyin/install-rospinyin.exe" INST32.EXE
copy "$REPO/build-cross64/tools/install-rospinyin/install-rospinyin.exe" INST64.EXE
copy "$REPO/build-cross/ime/rospinyin.ime" rospinyin.ime
copy "$REPO/build-cross64/tip/rospinyin-tip.dll" rospinyin-tip.dll
copy_data rospinyin.dat
copy_data rospinyin-lexicon.dat

# 字体：优先用已缓存的，其次从 tools.iso 解出的目录取。
if [ ! -f "$PKG/DROID.TTF" ]; then
    copy "$ISO_DIR/DROID.TTF" DROID.TTF
fi

# 清单：pkg/ 与 testbat/ 的每个文件一行（不含清单自身）。
# 原子写：先落到临时名再 mv，避免 guest 恰好在刷新时下到 0 字节清单。
{
    echo "# RosPinyin LiberNT test kit manifest"
    echo "# name<TAB>size<TAB>sha256"
    echo "# generated $(date -u +%FT%TZ) from $(git -C "$REPO" rev-parse --short HEAD 2>/dev/null || echo unknown) ($(basename "$SHARE"))"
    for f in "$PKG"/* "$KIT"/*; do
        base=$(basename "$f")
        case "$base" in
            MANIFEST.TXT|*.tmp) continue ;;
        esac
        printf '%s\t%s\t%s\n' "$base" "$(stat -c%s "$f")" "$(sha256sum "$f" | cut -d' ' -f1)"
    done
} > "$KIT/MANIFEST.TXT.tmp"
mv -f "$KIT/MANIFEST.TXT.tmp" "$KIT/MANIFEST.TXT"

echo "[kit] manifest: $(grep -vc '^#' "$KIT/MANIFEST.TXT") entries"
HTTP_PORT=8000
[ "$(basename "$SHARE")" = share-clone ] && HTTP_PORT=8001
echo "[kit] guest bootstrap (http $HTTP_PORT):"
echo "      md C:\\TEST & wget http://10.0.2.2:$HTTP_PORT/testbat/get.bat -O C:\\TEST\\GET.BAT & C:\\TEST\\GET.BAT"

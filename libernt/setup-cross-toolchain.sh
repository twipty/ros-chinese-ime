#!/usr/bin/env bash
# LiberNT 双轨 - x86_64 MinGW-w64 交叉编译环境（Arch Linux，无需 root）
#
# 用途：在本机准备 win64-cross preset 所需的交叉工具链，产物放在
#   $HOME/.workbuddy/binaries/mingw-w64-x86_64/sysroot
# 脚本幂等：已下载的包/已补的导入库会跳过。
#
# 已知差异：Arch 的 mingw-w64-crt x64 包缺少 libmsctf.a（i686 包里有），
# 因此这里从 i686 导入库提取导出符号，用 dlltool 重建 x64 版。Arch 工具链
# 默认链接 UCRT（api-ms-win-crt-*.dll），CI 的 MSYS2 MINGW64 用 msvcrt.dll；
# 两者都是 Windows x64 合法产物，但本地 A7 检查需把 UCRT API-set 视为允许项。
#
# 用法：
#   bash libernt/setup-cross-toolchain.sh
#   export PATH="$HOME/.workbuddy/binaries/mingw-w64-x86_64/sysroot/usr/bin:$PATH"
#   export ROSPINYIN_MINGW64_TOOLCHAIN=<repo>/presets/x86_64-w64-mingw32.cmake
#   cmake --preset win64-cross && cmake --build --preset win64-cross --parallel
set -euo pipefail

ROOT="${ROSPINYIN_MINGW64_ROOT:-$HOME/.workbuddy/binaries/mingw-w64-x86_64}"
SYSROOT="$ROOT/sysroot"
PKGDIR="$ROOT/packages"
BASE="${ROSPINYIN_ARCH_MIRROR:-https://mirrors.tuna.tsinghua.edu.cn/archlinux/extra/os/x86_64}"
PACKAGES=(
  mingw-w64-binutils-2.47-1-x86_64.pkg.tar.zst
  mingw-w64-crt-14.0.0-1-any.pkg.tar.zst
  mingw-w64-gcc-16.2.0-2-x86_64.pkg.tar.zst
  mingw-w64-headers-14.0.0-1-any.pkg.tar.zst
  mingw-w64-winpthreads-14.0.0-1-any.pkg.tar.zst
)

for tool in curl bsdtar zstd file; do
  command -v "$tool" >/dev/null || { echo "[setup] 缺少工具: $tool" >&2; exit 1; }
done
mkdir -p "$PKGDIR" "$SYSROOT"
export TMPDIR="${TMPDIR:-$HOME/.workbuddy/tmp}"
mkdir -p "$TMPDIR"

for pkg in "${PACKAGES[@]}"; do
  if [ ! -s "$PKGDIR/$pkg" ]; then
    echo "[setup] 下载 $pkg"
    curl -fsSL --retry 2 --max-time 600 -o "$PKGDIR/$pkg" "$BASE/$pkg"
  fi
done
for pkg in "$PKGDIR"/*.pkg.tar.zst; do
  bsdtar -xf "$pkg" -C "$SYSROOT"
done

BIN="$SYSROOT/usr/bin"
DLLDIR="$SYSROOT/usr/x86_64-w64-mingw32/lib"
if [ ! -f "$DLLDIR/libmsctf.a" ]; then
  I686="$SYSROOT/usr/i686-w64-mingw32/lib/libmsctf.a"
  [ -f "$I686" ] || { echo "[setup] i686 libmsctf.a 缺失，无法重建 x64 导入库" >&2; exit 1; }
  TMP="$(mktemp -d)"
  trap 'rm -rf "$TMP"' EXIT
  "$BIN/x86_64-w64-mingw32-nm" -g --defined-only "$I686" 2>/dev/null \
    | awk '$2=="T" {print $3}' | sed -E 's/^_//; s/@[0-9]+$//' | sort -u > "$TMP/syms.txt"
  { echo "LIBRARY msctf.dll"; echo "EXPORTS"; cat "$TMP/syms.txt"; } > "$TMP/msctf.def"
  "$BIN/x86_64-w64-mingw32-dlltool" --dllname msctf.dll \
    --def "$TMP/msctf.def" --output-lib "$DLLDIR/libmsctf.a"
  echo "[setup] 已用 dlltool 重建 $DLLDIR/libmsctf.a ($(wc -l < "$TMP/syms.txt") exports)"
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
printf '#include <cstdio>\nint main(){ std::printf("ok\\n"); return 0; }\n' > "$TMP/hello.cpp"
PATH="$BIN:$PATH" "$BIN/x86_64-w64-mingw32-g++" -o "$TMP/hello.exe" "$TMP/hello.cpp"
file "$TMP/hello.exe" | grep -q 'PE32+' || { echo "[setup] PE32+ 验证失败" >&2; exit 1; }

echo "[setup] 就绪：$ROOT"
echo "  export PATH=\"$BIN:\$PATH\""
echo "  export ROSPINYIN_MINGW64_TOOLCHAIN=<repo>/presets/x86_64-w64-mingw32.cmake"
